// Public Space Occupancy Counter (CPC357)
// Board: NodeMCU-ESP32S (Arduino IDE board: "NodeMCU-32S")
// Libraries: Adafruit SSD1306, Adafruit GFX Library
//
// Two IR sensors sit one behind the other at a doorway.
//   A then B = someone walked IN     B then A = someone walked OUT
// Every crossing is shown on the OLED and sent to the cloud database.
//
// Core 1 (loop)       reads the sensors, so a slow network never causes a missed person.
// Core 0 (uploadTask) sends the data, and keeps it in a queue while Wi-Fi is down.

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "secrets.h"

// ---------- Settings ----------
const char* ROOM_ID = "main";        // must match the room id in database/setup.sql

const int SENSOR_A     = 26;         // outside the door
const int SENSOR_B     = 27;         // inside the door
const int BUZZER       = 32;
const int BUZZER_OFF   = LOW;        // if the buzzer never goes quiet, change to HIGH
const int RESET_BUTTON = 0;          // the BOOT button: hold 2 seconds to set the count to 0
const int OLED_SDA     = 21;
const int OLED_SCL     = 22;
const int OLED_ADDR    = 0x3C;       // try 0x3D if the screen is not found

const int BUSY_PERCENT = 60;         // BUSY from this % full
const unsigned long CROSSING_TIMEOUT_MS = 1500;   // give up if the person turns back
const unsigned long HEARTBEAT_MS        = 30000;  // tell the cloud the device is on

// ---------- Shared between the two cores ----------
struct Crossing {
  char direction[6];                 // "IN", "OUT" or "RESET"
  int countAfter;
  unsigned long atMs;
  uint32_t number;
};
QueueHandle_t uploads;               // holds up to 200 crossings while offline
volatile int count = 0;
volatile int capacity = 20;          // replaced by the value stored in the cloud
volatile bool cloudOk = false;

Adafruit_SSD1306 display(128, 64, &Wire, -1);
bool hasOled = false;
uint32_t bootId;
uint32_t crossingNumber = 0;

// ---------- Screen and buzzer ----------
const char* statusText() {
  if (count >= capacity) return "FULL";
  if (count * 100 >= capacity * BUSY_PERCENT) return "BUSY";
  return "QUIET";
}

void showCount() {
  if (!hasOled) return;              // the counter still works without the screen
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print("People inside");
  display.setCursor(92, 0);
  display.print(cloudOk ? "ONLINE" : " LOCAL");
  display.setTextSize(4);
  display.setCursor(0, 14);
  display.print(count);
  display.setTextSize(2);
  display.setCursor(0, 48);
  display.print(statusText());
  display.setTextSize(1);
  display.setCursor(72, 53);
  display.print(count * 100 / capacity);
  display.print("% full");
  display.display();
}

void beep(int ms) {                  // works with active and passive buzzers
  unsigned long start = millis();
  while (millis() - start < (unsigned long)ms) {
    digitalWrite(BUZZER, HIGH); delayMicroseconds(250);
    digitalWrite(BUZZER, LOW);  delayMicroseconds(250);
  }
  digitalWrite(BUZZER, BUZZER_OFF);
}

// ---------- Counting ----------
bool blocked(int pin) { return digitalRead(pin) == LOW; }   // LOW = something in front

void record(const char* direction) {
  Crossing c;
  strlcpy(c.direction, direction, sizeof(c.direction));
  c.countAfter = count;
  c.atMs = millis();
  c.number = ++crossingNumber;
  if (xQueueSend(uploads, &c, 0) != pdTRUE) Serial.println("Upload queue full, crossing not saved");

  Serial.printf("%-5s count=%d\n", direction, count);
  showCount();
  beep(direction[0] == 'R' ? 400 : 100);
}

void waitUntilClear() {
  unsigned long start = millis();
  bool warned = false;
  while (blocked(SENSOR_A) || blocked(SENSOR_B)) {
    if (!warned && millis() - start > 5000) {
      Serial.println("A sensor has been blocked for 5 seconds. Check its blue screw.");
      warned = true;
    }
    delay(5);
  }
}

enum State { IDLE, A_FIRST, B_FIRST };
State state = IDLE;
unsigned long stateStart = 0;

void readDoorway() {
  bool a = blocked(SENSOR_A);
  bool b = blocked(SENSOR_B);

  switch (state) {
    case IDLE:
      if (a && !b)      { state = A_FIRST; stateStart = millis(); }
      else if (b && !a) { state = B_FIRST; stateStart = millis(); }
      break;

    case A_FIRST:                    // outside first: walking in
      if (b) {
        waitUntilClear();
        count = count + 1;
        record("IN");
        state = IDLE;
      } else if (!a && millis() - stateStart > CROSSING_TIMEOUT_MS) {
        state = IDLE;                // turned back
      }
      break;

    case B_FIRST:                    // inside first: walking out
      if (a) {
        waitUntilClear();
        if (count > 0) count = count - 1;
        record("OUT");
        state = IDLE;
      } else if (!b && millis() - stateStart > CROSSING_TIMEOUT_MS) {
        state = IDLE;
      }
      break;
  }
}

void readResetButton() {
  static unsigned long pressedAt = 0;
  static bool done = false;
  if (digitalRead(RESET_BUTTON) == HIGH) { pressedAt = 0; done = false; return; }
  if (pressedAt == 0) pressedAt = millis();
  if (!done && millis() - pressedAt > 2000) {
    count = 0;
    record("RESET");
    done = true;
  }
}

// ---------- Cloud ----------
// Calls one database function. Returns the HTTP code, or a negative number on a network error.
int callCloud(const char* function, const String& json, String* reply = nullptr) {
  WiFiClientSecure client;
  client.setInsecure();              // encrypted, but the server certificate is not checked
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(8000);
  if (!http.begin(client, String(SUPABASE_URL) + "/rest/v1/rpc/" + function)) return -1;
  http.addHeader("Content-Type", "application/json");
  http.addHeader("apikey", SUPABASE_KEY);
  int code = http.POST(json);
  // 204 means "saved, no reply text". Reading a reply then would wait forever.
  String body = (code > 0 && code != 204) ? http.getString() : "";
  if (code < 200 || code >= 300) Serial.printf("Cloud error %d %s\n", code, body.c_str());
  if (reply) *reply = body;
  http.end();
  return code;
}

String identity() {
  return String("{\"p_room\":\"") + ROOM_ID + "\",\"p_key\":\"" + DEVICE_KEY + "\"";
}

bool sendCrossing(const Crossing& c) {
  char eventId[24];
  snprintf(eventId, sizeof(eventId), "%08lx-%lu", (unsigned long)bootId, (unsigned long)c.number);
  String json = identity() +
    ",\"p_event_id\":\"" + eventId +
    "\",\"p_direction\":\"" + c.direction +
    "\",\"p_count\":" + c.countAfter +
    ",\"p_seconds_ago\":" + (millis() - c.atMs) / 1000 + "}";
  int code = callCloud("log_crossing", json);
  return code >= 200 && code < 300;
}

bool sendHeartbeat() {
  String reply;
  int code = callCloud("heartbeat", identity() + ",\"p_count\":" + count + "}", &reply);
  if (code < 200 || code >= 300) return false;
  int fromCloud = reply.toInt();
  if (fromCloud > 0) capacity = fromCloud;
  return true;
}

void uploadTask(void*) {
  unsigned long lastHeartbeat = 0;
  bool first = true;
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.println("Connecting to Wi-Fi...");

  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {
      cloudOk = false;
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    Crossing c;
    if (xQueuePeek(uploads, &c, pdMS_TO_TICKS(200)) == pdTRUE) {
      if (sendCrossing(c)) {
        xQueueReceive(uploads, &c, 0);   // remove it only after it is saved
        cloudOk = true;
      } else {
        cloudOk = false;
        vTaskDelay(pdMS_TO_TICKS(3000)); // try the same crossing again
      }
    } else if (first || millis() - lastHeartbeat > HEARTBEAT_MS) {
      cloudOk = sendHeartbeat();
      if (first && cloudOk) Serial.println("Cloud connected");
      first = false;
      lastHeartbeat = millis();
    }
  }
}

// ---------- Start ----------
void setup() {
  Serial.begin(115200);
  pinMode(SENSOR_A, INPUT_PULLUP);
  pinMode(SENSOR_B, INPUT_PULLUP);
  pinMode(RESET_BUTTON, INPUT_PULLUP);
  pinMode(BUZZER, OUTPUT);
  digitalWrite(BUZZER, BUZZER_OFF);

  Wire.begin(OLED_SDA, OLED_SCL);
  Wire.beginTransmission(OLED_ADDR);
  hasOled = (Wire.endTransmission() == 0) && display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR);
  Serial.println(hasOled ? "OLED found" : "OLED not found, counting without it");

  bootId = esp_random();
  uploads = xQueueCreate(200, sizeof(Crossing));
  record("RESET");                   // the count starts at 0 after power on
  xTaskCreatePinnedToCore(uploadTask, "upload", 12288, nullptr, 1, nullptr, 0);
  Serial.println("Ready. Walk through the doorway.");
}

void loop() {
  readDoorway();
  readResetButton();

  static bool shownOnline = false;   // refresh the screen when the cloud status changes
  static int shownCapacity = 0;
  if (shownOnline != cloudOk || shownCapacity != capacity) {
    shownOnline = cloudOk;
    shownCapacity = capacity;
    showCount();
  }
  delay(5);
}

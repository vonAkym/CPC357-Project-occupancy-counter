# Public Space Occupancy Counter

CPC357 IoT Architecture & Smart Applications, Universiti Sains Malaysia, 2026/2027.

Counts how many people are inside a shared room and shows it live on a web page, so people can check whether it is quiet, busy or full before they walk there. It supports **SDG 11 (Sustainable Cities and Communities), target 11.7**: access to public spaces.

Two infrared sensors at the doorway detect the direction of each person. No camera is used and no personal data is stored.

**[Open the live dashboard](https://vonakym.github.io/CPC357-Project-occupancy-counter/)** · **[Read the project manual (PDF)](https://vonakym.github.io/CPC357-Project-occupancy-counter/manual.pdf)**

[![Watch the promo video](docs/promo.jpg)](https://vonakym.github.io/CPC357-Project-occupancy-counter/promo.mp4)

**[Watch the promo video](https://vonakym.github.io/CPC357-Project-occupancy-counter/promo.mp4)** (45 seconds). The dashboard in the video shows sample data.

| Prototype (cardboard scale model) | Live dashboard |
| --- | --- |
| ![Scale model of the study room with the sensors and the OLED screen at the entrance](images/prototype.jpg) | ![Dashboard showing 2 people inside, the daily totals and the charts](images/dashboard.jpg) |

## Contents

[Architecture](#architecture) · [Folders](#folders) · [Hardware](#hardware) · [Requirements](#requirements) · [Setup](#setup) · [How it works](#how-it-works) · [Test results](#test-results) · [Troubleshooting](#troubleshooting) · [Known limits](#known-limits)

## Architecture

```mermaid
flowchart TB
  subgraph Sensing
    A[IR sensor A<br/>outside]
    B[IR sensor B<br/>inside]
  end
  subgraph Device
    E[ESP32<br/>finds the direction, keeps the count,<br/>queues up to 200 crossings]
    O[OLED screen]
  end
  subgraph Cloud [Cloud: Supabase]
    F[Write functions<br/>check the device key]
    T[(rooms, crossings)]
    N[Analytics functions<br/>hourly_summary, busy_hours]
  end
  subgraph Application
    D[Web dashboard<br/>GitHub Pages]
  end
  A --> E
  B --> E
  E --> O
  E -- "Wi-Fi, HTTPS, JSON" --> F
  F --> T
  T --> N
  T -- "read only, every 3 s" --> D
  N -- "read only" --> D
```

## Folders

| Folder | What is inside |
| --- | --- |
| `firmware/occupancy_counter` | ESP32 code (Arduino) |
| `database/setup.sql` | Tables, security rules and analytics functions |
| `docs` | Web dashboard, project manual and promo video (GitHub Pages serves this folder) |
| `images` | Pictures used in this README and the report |

## Hardware

- NodeMCU-ESP32S board and a micro USB data cable
- 2 × IR obstacle sensor modules
- 0.96" OLED display, 128×64, I2C, SSD1306 (optional)
- Breadboard and jumper wires

![Breadboard wiring of the ESP32, the two IR sensors and the OLED](images/wiring-breadboard.png)

| Part | Pin | ESP32 |
| --- | --- | --- |
| IR sensor A (outside) | OUT | GPIO26 |
| IR sensor B (inside) | OUT | GPIO27 |
| OLED | SDA | GPIO21 |
| OLED | SCL | GPIO22 |
| All parts | VCC | 3V3 |
| All parts | GND | GND |

The sketch also has code for a buzzer on GPIO32. This prototype has no buzzer, so that code is unused.

Power everything from **3V3, not 5V**. A 5 V signal can damage the ESP32 pins.

At a real doorway, place the two sensors 10 to 15 cm apart along the walking path, facing across the opening. In the scale model they sit on each side of the front wall. Turn the screw on each sensor until its light comes on only when someone is in front of it.

## Requirements

| Dependency | Used for |
| --- | --- |
| [Arduino IDE 2](https://www.arduino.cc/en/software) | Compiling and uploading the ESP32 code |
| Board package **esp32 by Espressif Systems** (compiled with 3.0.7) | ESP32 support. It includes `WiFi`, `WiFiClientSecure`, `HTTPClient` and `Wire` |
| Library **Adafruit SSD1306** | OLED screen |
| Library **Adafruit GFX Library** | Text on the OLED screen |
| A free [Supabase](https://supabase.com) project | Cloud database, API and analytics |
| A 2.4 GHz Wi-Fi network | The ESP32 cannot use 5 GHz |

Accept the extra dependencies when Arduino IDE asks. The dashboard is one HTML file with no packages to install.

## Setup

Get the code first:

```
git clone https://github.com/vonAkym/CPC357-Project-occupancy-counter.git
```

### 1. Database

1. Create a project in Supabase.
2. Open `database/setup.sql`. In section 2, change the room name and capacity. The prototype uses a capacity of 5.
3. In Supabase, open **SQL Editor**, paste the whole file and select **Run**.
4. Copy the **DEVICE_KEY** shown in the result. It is shown only once.
5. Copy the project URL and the **publishable** key from the project's API settings.

### 2. ESP32

1. Wire the parts as in the table above.
2. In `firmware/occupancy_counter`, copy `secrets.example.h` and rename the copy to `secrets.h`.
3. Fill in the Wi-Fi name and password, the project URL, the publishable key and the device key.
4. Open `occupancy_counter.ino`, choose the board **NodeMCU-32S**, and upload.
5. Open Serial Monitor at 115200 baud. It should print `Cloud connected`.

Hold the **BOOT** button for 2 seconds to set the count back to 0.

### 3. Dashboard

1. Put the project URL and the publishable key in `docs/config.js`.
2. Open `docs/index.html` in a browser to check it.
3. To publish it, open the GitHub repository's **Settings > Pages**, choose **Deploy from a branch**, then branch `main` and folder `/docs`.

To see the layout without a device, add `?demo` to the address. Those numbers are made up.

## How it works

- **Direction:** A then B means someone walked in. B then A means someone walked out. If only one sensor is triggered, and not the other within 1.5 seconds, the person turned back and nothing is counted.
- **No missed people:** one ESP32 core reads the sensors and the other handles the network, so a slow connection does not stop the counting.
- **Wi-Fi loss:** up to 200 crossings wait in memory and are sent with their original time when the connection returns.
- **Security:** the public can only read. Every write needs the device key, and the database stores only its hash.
- **Analytics:** the database calculates entries, exits and highest headcount per hour, and the usual busy hours over 7 days.

### Message from the ESP32

Each crossing is one HTTPS request to `/rest/v1/rpc/log_crossing`:

```json
{
  "p_room": "main",
  "p_key": "your device key",
  "p_event_id": "5f3a91c2-12",
  "p_direction": "IN",
  "p_count": 3,
  "p_seconds_ago": 0
}
```

`p_event_id` stops a retried upload from being saved twice. `p_seconds_ago` keeps the original time when the upload was delayed.

## Test results

Measured on 1 January 2027 with the scale model and a room capacity of 5.

| Test | Result |
| --- | --- |
| 12 recorded crossings (6 in, 6 out), moved through by hand | 12 of 12 correct on the OLED and the dashboard |
| Time from the OLED to the dashboard, average of the 12 crossings | About 3 seconds (1 to 4 seconds), read from two videos, give or take 1 second |
| 1 entry and 1 exit made at start-up, before the Wi-Fi had connected | Both stored with their original times, sent about 6 seconds later |
| Device unplugged | Dashboard showed `Device offline`. The time was not measured |
| Upload with a wrong device key | Refused: `Wrong room or device key` |
| Writing to the `crossings` table without the key | Refused: `permission denied` |
| Reading as the public | Allowed, as designed |

The model shows that the counting logic and the cloud link work. It does not measure accuracy with real people at a full-size door. The data stored for that day also includes bench testing, which is why the peak is above the capacity.

## Troubleshooting

| Problem | What to check |
| --- | --- |
| OLED shows `LOCAL` and never `ONLINE` | Check the Wi-Fi name and password, and use a 2.4 GHz network. Serial Monitor prints the error |
| `Cloud error 401` or `403` with `Wrong room or device key` | The key in `secrets.h` is not the latest one. Running `setup.sql` again makes a new key |
| `OLED not found` | Check SDA and SCL, then try address `0x3D` |
| Count goes the wrong way | Swap the OUT wires of sensors A and B |
| `A sensor has been blocked for 5 seconds` | Turn the blue screw until the light is off when nothing is in front |
| Upload fails in Arduino IDE | Use a data cable, pick the right port, and hold **BOOT** while it connects |
| Dashboard shows `Device offline` | The ESP32 has not reached the cloud recently. Check its power and Wi-Fi |

## Known limits

- The prototype is a scale model. A real doorway still has to be tested.
- Two people walking side by side are counted as one.
- The IR sensors detect up to about 30 cm, so the doorway or gate must be narrow.
- The count returns to 0 after a power cut.
- The connection is encrypted, but the ESP32 does not check the server certificate.

## Files that must not be uploaded

`secrets.h` holds the Wi-Fi password and device key. It is already in `.gitignore`. If you upload files through the GitHub website, `.gitignore` does not protect you, so leave `secrets.h` out yourself.

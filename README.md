# Public Space Occupancy Counter

CPC357 IoT Architecture & Smart Applications, Universiti Sains Malaysia, 2026/2027.

Counts how many people are inside a shared room and shows it live on a web page, so people can check whether it is quiet, busy or full before they walk there. It supports **SDG 11 (Sustainable Cities and Communities), target 11.7**: access to public spaces.

Two infrared sensors at the doorway detect the direction of each person. No camera is used and no personal data is stored.

```
IR sensor A ─┐
             ├─> ESP32 ──Wi-Fi (HTTPS)──> Supabase database ──> Web dashboard
IR sensor B ─┘     │
                   ├─> OLED screen (count and status)
                   └─> Buzzer (one beep per person)
```

## Folders

| Folder | What is inside |
| --- | --- |
| `firmware/occupancy_counter` | ESP32 code (Arduino) |
| `database/setup.sql` | Tables, security rules and analytics functions |
| `docs` | Web dashboard (GitHub Pages serves this folder) |

## Hardware

- NodeMCU-ESP32S board and a micro USB data cable
- 2 × IR obstacle sensor modules
- 0.96" OLED display, 128×64, I2C, SSD1306 (optional)
- Buzzer (optional)
- Breadboard and jumper wires

| Part | Pin | ESP32 |
| --- | --- | --- |
| IR sensor A (outside) | OUT | GPIO26 |
| IR sensor B (inside) | OUT | GPIO27 |
| Buzzer | I/O | GPIO32 |
| OLED | SDA | GPIO21 |
| OLED | SCL | GPIO22 |
| All parts | VCC | 3V3 |
| All parts | GND | GND |

Power everything from **3V3, not 5V**. A 5 V signal can damage the ESP32 pins.

Place the two sensors 10 to 15 cm apart along the walking path, facing across the doorway. Turn the screw on each sensor until its light comes on only when someone is in front of it.

## Requirements

- [Arduino IDE 2](https://www.arduino.cc/en/software)
- Board package: **esp32 by Espressif Systems** (tested by compiling with 3.0.7)
- Libraries: **Adafruit SSD1306** and **Adafruit GFX Library** (accept the dependencies when asked)
- A free [Supabase](https://supabase.com) project
- A 2.4 GHz Wi-Fi network. The ESP32 cannot use 5 GHz.

The dashboard is one HTML file with no packages to install.

## Setup

### 1. Database

1. Create a project in Supabase.
2. Open `database/setup.sql`. In section 2, change the room name and capacity.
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

- **Direction:** A then B means someone walked in. B then A means someone walked out. If only one sensor is triggered, the person turned back and nothing is counted.
- **No missed people:** one ESP32 core reads the sensors and the other handles the network, so a slow connection does not stop the counting.
- **Wi-Fi loss:** up to 200 crossings wait in memory and are sent with their original time when the connection returns.
- **Security:** the public can only read. Every write needs the device key, and the database stores only its hash.
- **Analytics:** the database calculates entries, exits and highest headcount per hour, and the usual busy hours over 7 days.

## Known limits

- Two people walking side by side are counted as one.
- The IR sensors detect up to about 30 cm, so the doorway or gate must be narrow.
- The count returns to 0 after a power cut.
- The connection is encrypted, but the ESP32 does not check the server certificate.

## Files that must not be uploaded

`secrets.h` holds the Wi-Fi password and device key. It is already in `.gitignore`. If you upload files through the GitHub website, `.gitignore` does not protect you, so leave `secrets.h` out yourself.

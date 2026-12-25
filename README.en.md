# 🌡️ ESP-01S Sensor Station

[🇧🇷 Português](README.md) · 🇺🇸 English

![Platform](https://img.shields.io/badge/platform-ESP--01S-blue)
![IDE](https://img.shields.io/badge/IDE-Arduino-00979D)
![Version](https://img.shields.io/badge/firmware-1.2.0-success)

An extra **temperature and humidity** reading for the [Weather Station](https://github.com/LuismarPavani/Estacao-Meteorologica) dashboard, on an **ESP-01S + DHT11** module. It reads the sensor every 10 s, sends the **average** to the dashboard (same API and same `device_id` format, so the dashboard accepts it unchanged) and shows the data on a local web page. Browser-based configuration with password, firmware update from the browser, backup and event log.

**Repositories:** [EstacaoSensorESP01](https://github.com/LuismarPavani/EstacaoSensorESP01) (this project) · [Estacao-Meteorologica](https://github.com/LuismarPavani/Estacao-Meteorologica) (ESP8266)

> The device's web pages are in Portuguese. Menu names below are shown as they appear on screen, with a translation.

---

## 📑 Contents

1. [Features](#-features)
2. [Hardware](#-hardware)
3. [Flashing](#-flashing)
4. [First setup](#-first-setup)
5. [Web page and `/config`](#-web-page-and-config)
6. [Local endpoints](#-local-endpoints)
7. [Code structure](#-code-structure)
8. [Security](#-security)
9. [Troubleshooting](#-troubleshooting)
10. [Version history](#-version-history)

---

## ✨ Features

- Temperature and humidity (DHT11) with calibration; the **average** is sent to the dashboard.
- **Own WiFi portal**: networks sorted by signal strength, and the **IP** shown on screen with copy and restart buttons.
- **Interactive chart** of the last 12 h (one point every 5 min), drawn by the browser.
- Browser update: upload the `.bin` and the page **compresses** it by itself (or upload a `.gz`).
- Password-protected `/config`, backup and event log.

---

## 🧰 Hardware

| Part | Detail |
|---|---|
| Module | "ESP8266 ESP-01 01S DHT11", with the ESP-01S (1 MB flash) plugged in |
| Sensor | DHT11 on **GPIO2** |
| Board button | it is **RST** (the program cannot read the press) |
| LED | unused (the ESP-01S blue LED is on GPIO2, shared with the sensor) |
| Power | through the module's 2 pins (the board regulator usually accepts 3.7 to 12 V; check your module) |

### The RST button

| RST | What happens |
|---|---|
| Once | just restarts |
| **Twice in a row** | opens the **WiFi portal** (network `EstacaoSensor`, password `PORTAL_SENHA`) for up to 5 min. Use it to change routers |
| **Three times in a row** | **factory reset**: erases WiFi and settings, and the password returns to the default |

"In a row" means less than 3 s between presses (`RESET_JANELA_MS`). The count is kept in the ESP's RTC memory, which survives a reset; powering it on clears it.

## 💻 Flashing

1. **Arduino IDE**, board **Generic ESP8266 Module**, with:
   - **Flash Size: 1MB (FS:none OTA:~502KB)** (without it, the network update does not fit; the build log shows `eagle.flash.1m.ld`, not `1m64`);
   - **SSL Support: All SSL ciphers**. With *Basic SSL ciphers*, sending to the dashboard fails (the server uses ciphers that are left out);
   - Upload Speed 115200.

   With all ciphers, the `.bin` is over 500 KB and no longer fits in a network update (two copies in 1 MB). The update page **compresses the `.bin` by itself**. That is why `OTA_IDE` stays at 0.
2. **Libraries:** **DHT sensor library** (Adafruit) and **Adafruit Unified Sensor**.
3. Copy `EstacaoConfig.example.h` to `EstacaoConfig.h` and change the passwords.
4. **First upload over USB:** remove the ESP-01S from the module and use an ESP-01 USB adapter (with the PROG switch, or GPIO0 to GND at power-on). Later versions are uploaded from the browser (`/config` → Sistema (System) → Manutenção (Maintenance)). With `OTA_IDE 1`, also through the IDE network port, if the program still fits.

### 📦 Updating from the browser

1. In the IDE, **Sketch → Export Compiled Binary**.
2. In `/config` → Sistema → Manutenção, choose `EstacaoSensorESP01.ino.bin`. The page **compresses it to `.gz`**, checks the result and sends it.

> ⚠️ The ESP must receive the `.gz`: the `.bin` does not fit in flash. Coming from a version older than 1.2.0, or on a browser without compression, create the `.gz` first with `Compactar.bat` (uses `Gerar_gz.ps1`, in the same folder as the `.bin`), with 7-Zip (gzip format) or with `gzip -9`.

## 🚀 First setup

1. With no saved WiFi, the ESP opens the **`EstacaoSensor`** network. Connect with your phone (password `PORTAL_SENHA`), tap your WiFi (the list shows the signal) and enter the password. Once connected, the screen shows the **sensor address**: tap **Copiar endereço** (Copy address), then **Reiniciar o sensor** (Restart the sensor).
2. Go back to your network and open the copied address (it also appears in `/config` → WiFi, in the router's client list and on the Serial Monitor at 115200), tap the gear and sign in with `CONFIG_SENHA`.
3. In **Painel e envio** (Dashboard and sending), enter the dashboard's `DEVICE_KEY` (the URL already comes from `EstacaoConfig.h`).
4. In **Cidade** (City), search for the city by name: the dashboard then shows its weather and the sensor appears on the map.
5. In **Sensor**, give it a name and calibrate it (see below).
6. In **Sistema → Segurança** (Security), change the default password.

On the dashboard, the sensor appears under **Devices** as a new ESP (`esp8266-<chip>`) after the first upload; the admin names it and grants access to users.

## 🌐 Web page and `/config`

- **Home page** (no login): animated **thermometer** (0 to 50 °C, colored by range, 12 h minimum and maximum), **half-circle gauge** for humidity (with comfort level), feels-like temperature, dew point with comfort level, chart of the last 12 h (kept in RAM, every 5 min) with both axes (tap or hover to read a point), signal, last and next upload, and uptime. Refreshes every 10 s.
- **`/config`** (login required): **Sensor** (name and calibration), **Painel e envio** (interval of 5, 10, **15**, 30 or 60 min, URL, `DEVICE_KEY`, ID and send now), **Cidade** (name search on OpenStreetMap, done by the browser, no key; or latitude and longitude), **WiFi** (details, portal, erase), **Data e hora** (time zone and daylight saving time), **Sistema** (Information, Security and Maintenance tabs), **Registro** (Log) and **Sobre** (About).

### Calibration

The DHT11 sits right next to the ESP and the regulator, which get warm, and usually reads 2 to 5 °C high. In `/config` → Sensor, adjust from −10 to +10 °C (in 0.1 steps) and from −20 to +20 % humidity, comparing with a reliable thermometer away from the board, after 30 min of operation. The page shows the raw value, the offset and the result. The offset applies to the page, the log and the dashboard. DHT11 accuracy is ±2 °C and ±5 %.

### Sending to the dashboard

At each interval, the ESP sends the **average** of the readings since the last successful upload (the DHT11 changes in 1-degree steps). If it fails, it retries in 2 min. Fields sent: `device_id`, `temperature`, `humidity`, `city_id` (null), `city_name`, `lat`, `lon`, `ip`, `rssi`, `rssi_pct`, `firmware` (`esp01-1.2.0`), `battery_active` (false), `battery`, `battery_voltage`, `external_power` (null), `charge_state` (null), `sensor_ok`, `uptime_s`, `reset_reason`, `free_heap`, `chip_id` and `send_interval_s`.

### Password, update and backup

Same as the Weather Station:

- **Password:** `CONFIG_SENHA` is the factory one; change it in Sistema → Segurança (only the salted hash goes to EEPROM); a factory reset restores it.
- **Browser update:** under Manutenção, using the `@@ESTACAO-FW|chip=esp8266|placa=esp01|versao=…@@` tag in the `.bin`. Weather Station firmware (board `comum` or `oled`) is rejected, and vice versa.
- **Download** the installed firmware (`sensor-esp01-<version>.bin`, with its MD5).
- **Backup:** `sensor-<chip>.json` with the settings and `DEVICE_KEY`; without WiFi, passwords or ID. Only backups from this project are accepted (`"projeto":"sensor-esp01"`).

## 🔗 Local endpoints

| Method | Route | Purpose |
|---|---|---|
| GET | `/` | Home page |
| GET | `/json` | Current state (name, calibrated reading, signal, dashboard, uptime) |
| GET | `/historico` | 12 h every 5 min (`iv` interval, `ha` age of the last point, `t` in °C × 10, `h` in %, `null` with no reading) |
| GET | `/sobre` | Version and links |
| GET | `/favicon.svg` | Tab icon (same as the dashboard) |
| GET | `/config` and `/config?s=sensor\|painel\|cidade\|wifi\|hora\|sistema\|log` | Menu and sections (login; Sistema with `&a=seg` or `&a=man`) |
| GET/POST | `/login` | Sign in |
| POST | `/sair`, `/sair-todos`, `/senha` | Sign out, sign out everywhere, change password |
| POST | `/sensor`, `/painel`, `/enviar`, `/cidade`, `/hora` | Save settings and send now |
| POST | `/portal`, `/reset-wifi`, `/reiniciar`, `/reset-geral` | WiFi and restarts |
| GET/POST | `/exportar`, `/importar` | Backup |
| POST | `/atualizar?t=<bytes>&v=<version>` | Firmware from the browser |
| GET | `/firmware.bin` | Download the installed firmware |
| POST | `/log/limpar` | Clear the log |

## 📁 Code structure

| Tab | Contents |
|---|---|
| `EstacaoSensorESP01.ino` | Libraries, types, globals, prototypes, pages in flash, repeated RST, WiFi, `setup` and `loop` |
| `Config.ino` | EEPROM and time zone |
| `Portal.ino` | WiFi portal |
| `Sensor.ino` | DHT11, average and history |
| `Painel.ino` | Sending to the dashboard |
| `Web.ino` | Utilities, login and public pages |
| `WebConfig.ino` | `/config` |
| `WebAcoes.ino` | Actions (POST) and backup |
| `Atualizacao.ino` | Browser update and download |
| `Registro.ino` | Event log |

## 🔐 Security

- Do not publish `EstacaoConfig.h` (passwords). The template without passwords is `EstacaoConfig.example.h`.
- The ESP only speaks HTTP: use it on a trusted network and do not expose port 80 to the internet.
- Every POST checks the origin (CSRF) and the login. After 5 wrong passwords in a row, it waits 1 min.

## 🩺 Troubleshooting

| Symptom | What to check |
|---|---|
| **Nothing reaches the dashboard** | Build with *SSL Support: All SSL ciphers* |
| **The update rejects the file for its size** | The browser did not compress it: update the browser or upload the `.gz` |
| **No networks in the portal** | The ESP-01S only sees 2.4 GHz networks; tap "Buscar redes de novo" (Search again) |
| **The "Conectando..." (Connecting) screen does not refresh** | The phone left the sensor's network: reconnect and open `192.168.4.1` |
| **I don't know the IP** | Router's client list, Serial Monitor at 115200, or open the portal (2× RST) |

## 📜 Version history

| Version | Changes |
|---|---|
| **1.0.0** | First release: DHT11 on GPIO2 with calibration, average sent to the dashboard (5 to 60 min), page with 12 h chart, `/config` with changeable password, city via OpenStreetMap, RST 2× = portal and 3× = factory reset, browser update (tag `placa=esp01`), firmware download, backup, event log and browser tab icon |
| **1.0.1** | **Own WiFi portal** (`Portal.ino`) replacing WiFiManager, about 31 KB smaller |
| **1.0.2** | Browser update accepts **`.gz`** as well as `.bin`; portal network list as buttons (it did not load on some phones) |
| **1.0.3** | Signal of each network in the portal, strongest first; address with a **Copy** button in `/config` → WiFi; `.local` name (removed in 1.1.0) |
| **1.1.0** | The portal shows the **IP** after connecting, with copy and restart buttons; `.local` removed (smaller); **interactive chart** with axes and point selection, one point every 5 min; built with *All SSL ciphers* |
| **1.1.1** | The portal opens on the router's channel (fewer drops while connecting) and warns when the chosen network is on another channel; `.gz` notice on the update screen; `Compactar.bat` and `Gerar_gz.ps1` scripts |
| **1.2.0** | The update page **compresses the `.bin` in the browser** and verifies it before sending; repository links on the About page and in the README |

## 🙏 License

MIT. Sister project of the ESP8266 Weather Station.

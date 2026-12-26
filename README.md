# WiFiManager_ESP32

Modern ESP32 WiFi connection manager with a responsive captive portal, native ESP-IDF NVS persistence, non-blocking event-driven operation, and authenticated OTA firmware updates.

> **Baseline:** Version 3.1.x is **ESP32-only** and targets **Arduino-ESP32 3.x / ESP-IDF 5.x** (`ESP32`, `ESP32-S2`, `ESP32-S3`, `ESP32-C3`, `ESP32-C6`).

[![Build CI Status](https://github.com/mrcodetastic/WiFiManager_ESP32_v2/actions/workflows/compile_library.yml/badge.svg)](https://github.com/mrcodetastic/WiFiManager_ESP32_v2/actions/workflows/compile_library.yml)
[![Build CI Status Examples](https://github.com/mrcodetastic/WiFiManager_ESP32_v2/actions/workflows/compile_examples.yaml/badge.svg)](https://github.com/mrcodetastic/WiFiManager_ESP32_v2/actions/workflows/compile_examples.yaml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

---

## Table of Contents

- [Architectural Overview](#architectural-overview)
  - [Module Map](#module-map)
  - [Connection & Portal Lifecycle](#connection--portal-lifecycle)
- [User Guide](#user-guide)
  - [Installation](#installation)
  - [Quick Start (Blocking)](#quick-start-blocking)
  - [Non-Blocking Mode (Recommended)](#non-blocking-mode-recommended)
  - [Persistence & Custom Parameters](#persistence--custom-parameters)
  - [OTA Firmware Updates (During & After WiFi Setup)](#ota-firmware-updates-during--after-wifi-setup)
  - [Logging & ESP32-S2 USB-CDC Support](#logging--esp32-s2-usb-cdc-support)
  - [UI Theming, Custom HTML & Localization](#ui-theming-custom-html--localization)
  - [Static IP, Hostname & Callbacks](#static-ip-hostname--callbacks)
  - [Kconfig Reference](#kconfig-reference)
- [Security Best Practices](#security-best-practices)
- [Running Host Unit Tests](#running-host-unit-tests)
- [Credits & License](#credits--license)

---

## Architectural Overview

`WiFiManager_ESP32` is structured as a modular ESP-IDF 5.x / Arduino-ESP32 3.x component that separates WiFi/FreeRTOS lifecycle orchestration, HTTP portal rendering, OTA flashing, and NVS persistence into dedicated translation units.

```mermaid
flowchart TD
    App["Application Sketch / ESP-IDF App"] --> Core["WiFiManager Core<br/>(WiFiManager.cpp)"]

    subgraph CoreSub["Lifecycle & Radio Control"]
        Core --> EvGrp["FreeRTOS EventGroup<br/>&amp; WiFiEvent Handler"]
        Core --> Timer["esp_timer Deferred<br/>Non-Blocking Transitions"]
        Core --> Radio["SoftAP Radio Tuning &amp;<br/>DHCP Option 114 (RFC 8910)"]
    end

    subgraph HTTPSub["Web & Captive Portal"]
        Core --> HTTP["HTTP Server &amp; Captive Probes<br/>(WiFiManagerHTTP.cpp)"]
        HTTP --> Assets["Cacheable Flash Assets<br/>/style.css, /app.js, /scan.json"]
        HTTP --> UI["Shared HTML Skeleton (wm_html.h)<br/>+ Locale Packs (wm_strings_*.h)"]
        HTTP --> CSRF["Hardware TRNG CSRF<br/>(esp_fill_random + Constant-Time)"]
    end

    subgraph OTASub["Firmware Update"]
        HTTP --> OTA["OTA Upload &amp; SHA-256 Check<br/>(WiFiManagerOTA.cpp)"]
    end

    subgraph StorageSub["Persistence"]
        Core --> Storage["WiFiManagerStorage<br/>(WiFiManagerStorage.cpp)"]
        Storage --> NVS["Native ESP-IDF NVS<br/>Dedicated Namespace (wifimgr)"]
    end
```

### Module Map

| File | Responsibility |
|---|---|
| `WiFiManager.h` / `WiFiManager.cpp` | Public facade, `WiFiManagerParameter`, `autoConnect()`, FreeRTOS `EventGroupHandle_t` connection wait, `esp_timer` deferred state transitions, SoftAP radio tuning, RFC 8910 DHCP Option 114, and pluggable `writeLog()` logging. |
| `WiFiManagerHTTP.cpp` | HTTP route registration, cacheable flash-served static assets (`/style.css`, `/app.js`), `/scan.json` async scan API, OS captive portal probes, HTML page builders, HTTP Basic Auth, and hardware TRNG CSRF protection. |
| `WiFiManagerOTA.cpp` | `/update` UI page and `/u` streaming firmware upload handler with optional HTTP Basic Auth, CSRF check, and constant-time mbedTLS SHA-256 verification. |
| `WiFiManagerStorage.h` / `WiFiManagerStorage.cpp` | Native ESP-IDF `nvs.h` / `nvs_flash.h` persistence (zero `Preferences` dependency), schema versioning, SSID-deduplicated multi-network ring buffer, hashed custom parameter keys, and scoped namespace erase. |
| `wm_html.h` / `wm_consts.h` / `wm_strings_*.h` | Single-source-of-truth HTML/CSS/JS templates (`wm_html.h`), language-independent tokens/routes (`wm_consts.h`), and word-only translation packs (`EN`, `DE`, `ES`, `FR`, `PT`, `PT_BR`). |
| `CMakeLists.txt` / `idf_component.yml` / `Kconfig` | First-class ESP-IDF 5.x component registration and `idf.py menuconfig` configuration. |

### Connection & Portal Lifecycle

1. **Boot & Stored Retry:** On `autoConnect()`, `WiFiManager` initializes its dedicated NVS namespace (`wifimgr`) and attempts to connect to saved networks in order (up to `CONFIG_WIFIMANAGER_MAX_NETWORKS`, default `5`). Connection completion is synchronized via a FreeRTOS `EventGroupHandle_t` rather than `delay()` polling.
2. **Fallback Captive Portal:** If no credentials exist or all saved networks fail, `WiFiManager` starts a SoftAP, disables STA auto-reconnect and modem sleep (preventing channel-hopping drops), configures **DHCP Option 114 (RFC 8910)** on the SoftAP `esp_netif`, starts the DNS redirector, and launches the HTTP server.
3. **Save & Deferred Transitions:** Submitting WiFi credentials validates the 128-bit hardware-TRNG CSRF token, persists custom parameters immediately, sends the HTML response, and schedules the STA connection via `esp_timer_get_time()` so `process()` never blocks the caller's loop.
4. **Shutdown & Restore:** Once connected, the SoftAP and HTTP server shut down and the previous STA auto-reconnect and modem sleep settings are restored.

---

## User Guide

### Installation

#### PlatformIO (`platformio.ini`)
```ini
[env:esp32dev]
platform = espressif32
board = esp32dev
framework = arduino
lib_deps =
  https://github.com/mrcodetastic/WiFiManager_ESP32_v2.git
```

#### ESP-IDF Component
Clone or add this repository into your project's `components/WiFiManager_ESP32` directory (with `espressif/arduino-esp32 >= 3.0.0` in your project). Run `idf.py menuconfig` -> **WiFiManager** to customize defaults.

#### Arduino IDE
Download or clone this repository into your `Arduino/libraries/` folder. Requires **esp32 core 3.x** in Boards Manager.

---

### Quick Start (Blocking)

For simple sketches where setup can wait until WiFi is configured:

```cpp
#include <WiFiManager.h>

void setup() {
  Serial.begin(115200);

  WiFiManager wm;
  // Optional: wipe saved WiFi credentials for testing
  // wm.resetSettings();

  // Connects to saved WiFi, or starts AP "MyDeviceAP" with password "configure-me"
  if (!wm.autoConnect("MyDeviceAP", "configure-me")) {
    Serial.println("Failed to connect or portal timed out");
    ESP.restart();
  }

  Serial.print("Connected! IP: ");
  Serial.println(WiFi.localIP());
}

void loop() {
  // Normal application code
}
```

---

### Non-Blocking Mode (Recommended)

Keep your `loop()`, sensors, displays, and watchdog responsive while the captive portal is running:

```cpp
#include <WiFiManager.h>

WiFiManager wm; // Must live in global scope for non-blocking mode

void setup() {
  Serial.begin(115200);

  wm.setConfigPortalBlocking(false);
  wm.setConfigPortalTimeout(180); // Auto-close portal after 3 minutes of inactivity

  if (wm.autoConnect("MyDeviceAP", "configure-me")) {
    Serial.println("Connected immediately");
  } else {
    Serial.println("Config portal running in background");
  }
}

void loop() {
  wm.process(); // Drives DNS, HTTP, and deferred timers without blocking
  // Your application tasks run normally here
}
```

---

### Persistence & Custom Parameters

`WiFiManager` owns a dedicated NVS namespace (`wifimgr` by default) via native ESP-IDF `nvs.h`:

- **Scoped Erase:** `wm.erase(true)` clears **only** the `WiFiManager` namespace. Your application NVS namespaces, calibration data, and BLE bonds are never touched.
- **Automatic Parameter Persistence:** Custom `WiFiManagerParameter` values are automatically saved to NVS on form submit and restored when `addParameter()` is called on the next boot.
- **Multiple Saved Networks:** Up to 5 distinct SSIDs are stored in a deduplicated ring buffer and tried automatically during `autoConnect()`.
- **NVS Encryption:** Because persistence uses standard ESP-IDF `nvs_open()` / `nvs_set_str()` / `nvs_commit()`, enabling **ESP-IDF NVS Encryption** in `sdkconfig` transparently encrypts all stored WiFi credentials and custom parameters at rest.

```cpp
WiFiManager wm;
WiFiManagerParameter mqtt_host("mqtt_host", "MQTT Broker", "broker.local", 64);
WiFiManagerParameter mqtt_port("mqtt_port", "MQTT Port", "1883", 6);

void setup() {
  wm.addParameter(&mqtt_host); // Automatically restores saved value from NVS
  wm.addParameter(&mqtt_port);

  wm.autoConnect("MyDeviceAP", "configure-me");

  Serial.println(mqtt_host.getValue());
  Serial.println(mqtt_port.getValue());
}
```

---

### OTA Firmware Updates (During & After WiFi Setup)

#### Controlling Visibility & Security
- **Authentication:** OTA requires HTTP Basic Auth by default (`CONFIG_WIFIMANAGER_OTA_AUTH_REQUIRED=y`). Call `wm.setAuth("admin", "strong-password")` before using `/update`.
- **Show / Hide OTA Tab:** Call `wm.setOTAEnabled(false)` (or set `CONFIG_WIFIMANAGER_ENABLE_OTA=n` / `-DWIFI_MANAGER_ENABLE_OTA=0`) to hide the **Update** button in the main menu and Info page and return `404` on `/update` and `/u`.
- **SHA-256 Verification:** Optionally enforce firmware integrity with `wm.setOTASHA256("<64-char-hex-digest>")`.

#### Keeping OTA Available *After* WiFi Is Connected
By default, once `autoConnect()` connects to WiFi, the SoftAP and HTTP server shut down so no open port remains exposed. To keep the web UI and `/update` OTA page accessible on your LAN after WiFi is configured, start the **Web Portal** on the STA interface and call `wm.process()` in `loop()`:

```cpp
WiFiManager wm;

void setup() {
  Serial.begin(115200);
  wm.setAuth("admin", "strong-password");
  wm.setOTAEnabled(true);

  if (wm.autoConnect("MyDeviceAP", "configure-me")) {
    // Starts HTTP portal on WiFi.localIP() (no SoftAP) -> http://<STA_IP>/update
    wm.startWebPortal();
  }
}

void loop() {
  wm.process();
}
```

---

### Logging & ESP32-S2 USB-CDC Support

By default, `WiFiManager` routes logs through ESP-IDF's `esp_log.h` (`ESP_LOGE`/`I`/`D`/`V` under tag `"wm"`), respecting `CONFIG_LOG_MAXIMUM_LEVEL` and `esp_log_level_set("wm", ...)`.

Because all logs funnel through a single virtual sink (`writeLog(level, tag, message)`), you can intercept or redirect them anywhere — ideal for **ESP32-S2 on PlatformIO** (where precompiled IDF libraries route `ESP_LOGx` to UART0 rather than USB-CDC), WebSerial, Telnet, or ring buffers:

```cpp
// Option 1: Pluggable callback (intercepts all WiFiManager logs)
wm.setLogCallback([](wm_debuglevel_t level, const char *tag, const char *msg) {
  Serial.printf("[%s][%d] %s\n", tag, (int)level, msg);
});

// Option 2: Switch directly to Print& _debugPort (Arduino Serial / USBSerial)
wm.setUseEspLog(false);

// Option 3: Pass a custom Print& stream in the constructor
WiFiManager wm(Serial1);
```

> **ESP32-S2 Note:** When `CONFIG_IDF_TARGET_ESP32S2` and `ARDUINO_USB_CDC_ON_BOOT=1` are detected at compile time, `WM_USE_ESP_LOG` automatically defaults to `0` so logs go directly to USB-CDC `Serial`.

---

### UI Theming, Custom HTML & Localization

- **Automatic Dark Mode:** The portal follows the client OS `prefers-color-scheme: dark` setting automatically. Override explicitly with `wm.setDarkMode(true)` (force dark) or `wm.setDarkMode(false)` (force light).
- **Cacheable Assets:** `/style.css` and `/app.js` are served directly from flash (`PROGMEM`) with `Cache-Control: public, max-age=3600`, keeping per-request heap usage low.
- **Custom CSS / Markup:**
  - Append CSS/meta tags via `wm.setCustomHeadElement("<style>...</style>")`.
  - Inject header/footer/menu HTML via `setCustomBodyHeader()`, `setCustomBodyFooter()`, and `setCustomMenuHTML()`.
  - Replace the entire stylesheet at compile time with `-DWM_CSS_CUSTOM`.
- **Languages:** Set a build flag (`-DLANG_EN`, `-DLANG_DE`, `-DLANG_ES`, `-DLANG_FR`, `-DLANG_PT`, `-DLANG_PT_BR`) or select in `idf.py menuconfig`.

---

### Static IP, Hostname & Callbacks

```cpp
// Custom hostname (DHCP client ID + optional mDNS with -DWM_MDNS)
wm.setHostname("esp32-livingroom");

// Static STA IP (optional 4th argument for DNS)
wm.setSTAStaticIPConfig(
  IPAddress(192, 168, 1, 50),
  IPAddress(192, 168, 1, 1),
  IPAddress(255, 255, 255, 0),
  IPAddress(1, 1, 1, 1)
);

// Common lifecycle callbacks
wm.setAPCallback([](WiFiManager *mgr) {
  Serial.printf("Portal AP started: %s\n", mgr->getConfigPortalSSID().c_str());
});
wm.setSaveConfigCallback([]() { Serial.println("WiFi connected & saved"); });
wm.setSaveParamsCallback([]() { Serial.println("Custom parameters updated"); });
wm.setConfigPortalTimeoutCallback([]() { Serial.println("Portal timed out"); });
```

---

### Kconfig Reference

Available under `idf.py menuconfig` -> **WiFiManager**:

| Option | Default | Description |
|---|---|---|
| `WIFIMANAGER_DEBUG_LEVEL` | `2` | Default verbosity (`0`=silent .. `5`=max + heap stats). |
| `WIFIMANAGER_USE_ESP_LOG` | `y` | Route default logging via `esp_log.h` (`"wm"` tag). |
| `WIFIMANAGER_NVS_NAMESPACE` | `"wifimgr"` | Dedicated NVS namespace (max 15 chars). |
| `WIFIMANAGER_MAX_NETWORKS` | `5` | Number of deduplicated SSIDs retained for fallback retry. |
| `WIFIMANAGER_HTTP_PORT` | `80` | Portal HTTP server TCP port. |
| `WIFIMANAGER_AP_PASSWORD_REQUIRED` | `n` | Reject `startConfigPortal()` if AP password is empty. |
| `WIFIMANAGER_ENABLE_OTA` | `y` | Show OTA Update tab and enable `/update` & `/u` endpoints. |
| `WIFIMANAGER_OTA_AUTH_REQUIRED` | `y` | Require `setAuth()` before permitting OTA uploads. |
| `WIFIMANAGER_SAVE_TIMEOUT` | `15` | Seconds to wait for STA connect after saving from portal. |
| `WIFIMANAGER_DISABLE_PORTAL_RADIO_TUNING` | `n` | Keep STA auto-reconnect/modem sleep active during portal. |
| `WIFIMANAGER_DHCP_CAPTIVE_PORTAL` | `y` | Advertise Captive-Portal URI via DHCP Option 114 (RFC 8910). |
| `WIFIMANAGER_NO_HELP` | `n` | Omit the endpoint help table from `/info` to save flash. |
| `WIFIMANAGER_LANGUAGE` | `EN` | Compile-time UI language (`EN`, `DE`, `ES`, `FR`, `PT`, `PT_BR`). |

---

## Security Best Practices

1. **Always password-protect the setup AP** (`wm.setAPPasswordRequired(true)` and pass an 8–63 character passphrase to `autoConnect()`).
2. **Protect portal & OTA with authentication:** Call `wm.setAuth("admin", "<unique-password>")` before starting the portal or web portal, and disable OTA (`wm.setOTAEnabled(false)`) if unused.
3. **Enable ESP-IDF NVS Encryption & Secure Boot v2** in production firmware so credentials in flash and uploaded OTA binaries are cryptographically protected.
4. **Keep `setShowPassword(false)`** (default) so saved WiFi passphrases are never echoed back into HTML inputs.

---

## Running Host Unit Tests

`WiFiManagerStorage` has zero Arduino dependencies and includes a host-side unit test suite backed by an in-memory ESP-IDF NVS mock:

```bash
make -C tests test
```

The suite verifies NVS auto-initialization, schema versioning, credential save/load/clear, SSID deduplication, ring-buffer eviction, long parameter ID hashing, and NVS namespace isolation.

---

## Credits & License

Originally created by [tzapu](https://github.com/tzapu) and [tablatronix](https://github.com/tablatronix), modernized for ESP32 / ESP-IDF 5.x by [mrcodetastic](https://github.com/mrcodetastic).

Licensed under the [MIT License](LICENSE).

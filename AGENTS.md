## Project Summary

Aether is a full air-quality monitor project built around an ESP32-C3, a Sensirion SEN66, a 3.7" GDEY037T03 e-paper display, a local browser UI, a USB (Web Serial) flashing page, and the supporting PCB/enclosure design files. Most agent work should focus on `firmware/`, `manifests/`, and `www/`; `hardware/` and `enclosure/` are reference/design assets and should usually only receive small, targeted documentation or file-organization updates.

## Repository Layout

```text
AGENTS.md                                  # This repo-wide guide for coding agents
README.md                                  # User-facing project overview
LICENSE                                    # Per-directory license scope + CC BY-NC-SA 4.0 text
display-compatibility.md                   # Notes on alternative e-paper panels/ICs
.github/workflows/
├── build.yml                              # PR + weekly compile against latest ESPHome
├── release.yml                            # Firmware release on firmware/ pushes to main
└── pages.yml                              # Deploys www/ + manifests + release binaries
docs/images/                               # README photos (resized for the web; ~1400 px wide)
enclosure/                                 # SolidWorks enclosure + assembly files
firmware/
├── LICENSE                                # GPLv3 (covers everything under firmware/)
├── aether.yaml                            # Main (release) ESPHome config
├── aether-dev.yaml                        # Release config + ESPHome network OTA, for development
├── components/
│   ├── aether_epaper/
│   │   ├── aether_epaper.h                # Display driver, render loop, mode state
│   │   ├── aether_epaper_boot.h           # Startup animation
│   │   ├── aether_epaper_dashboard.h      # Main dashboard: readings -> view -> pixels
│   │   ├── aether_epaper_gift.h           # Christmas greeting, kept on the panel when unplugged
│   │   ├── aether_epaper_layout.h         # Shared drawing primitives + info screen layout
│   │   ├── aether_epaper_text.h           # Every display text, in English and Slovak
│   │   └── fonts/                         # Adafruit GFX font headers, Inter TTFs, font licenses (README.md)
│   ├── aether_home/
│   │   ├── __init__.py                    # ESPHome codegen
│   │   ├── aether_home.h/.cpp             # Home Assistant REST client (own FreeRTOS task)
│   │   └── home_settings.h                # Settings validation and value parsing (plain C++)
│   ├── aether_network/
│   │   ├── __init__.py                    # ESPHome codegen
│   │   ├── aether_network.h/.cpp          # DHCP or static IP address, chosen at runtime
│   │   └── network_settings.h             # Settings validation (plain C++)
│   └── aether_web_ui/
│       ├── __init__.py                    # ESPHome codegen + HTML inlining
│       ├── aether_web_ui.h                # AsyncWebHandler + JSON/API endpoints
│       ├── aether_web_ui_html.h           # Generated at build time (gitignored); do not edit
│       └── web/                           # Source HTML/CSS/JS for the device UI
manifests/
├── manifest.json                          # Factory flashing manifest
└── ota-manifest.json                      # OTA manifest consumed by firmware updates
www/
├── index.html                             # Combined Quick Start Guide & USB (Web Serial) flasher
├── style.css                              # Site styling
├── app.js                                 # Scroll animations, tab logic, Web Serial check
├── assets/                                # Site images
└── vendor/                                # Self-hosted ESP Web Tools and Inter font (with licenses)
hardware/
├── pcb/                                   # KiCad project
├── manufacturing/                         # PCB zip, BOM, centroid exports
└── datasheets/                            # Reference component datasheets
```

## Agent Priorities

- Prioritize `firmware/`, `www/`, and `manifests/`.
- Keep `hardware/` and `enclosure/` changes brief and surgical unless the user explicitly asks for CAD/PCB work.
- Do not hand-edit `firmware/components/aether_web_ui/aether_web_ui_html.h`; edit the files in `web/` instead.

## Firmware Overview

### Core Hardware

- **MCU:** ESP32-C3 (`esp32-c3-devkitm-1`), Arduino framework
- **Sensor:** Sensirion SEN66 via I2C on SDA=10, SCL=0, address `0x6B`
- **Display:** GDEY037T03 416x240 black/white e-paper via SPI
  - MOSI=7, SCK=6, CS=5, DC=4, RST=3, BUSY=1
- **Boot button:** GPIO 9, `INPUT_PULLUP`, active low

### Main Firmware Entry Point

`firmware/aether.yaml` wires together:

- SEN66 sensor entities
- the custom `aether_web_ui` external component
- the e-paper render loop
- Wi-Fi / captive portal / Improv setup (`improv_serial` over USB, `improv_ble` over Bluetooth, authorized by a side-button press)
- HTTP OTA update support (no ESPHome network OTA in release builds; see OTA / Update Path)
- the native API with keyless encryption (`api: encryption:` with no key; a client such as Home Assistant provisions one)
- the persisted temperature unit and language preferences
- ESPHome's native `esp-idf` build toolchain (see ESPHome Version Policy below)

### Sensor Update and Render Flow

- The SEN66 platform updates every **5 seconds**.
- A YAML `interval` calls `aether::aether_epaper::tick_and_draw(...)` every **500ms**.
- Display and web UI both consume the same nine sensor values:

| YAML sensor ID | Metric      | Web UI key |
| -------------- | ----------- | ---------- |
| `co2`          | CO2         | `co2`      |
| `temp`         | Temperature | `temp`     |
| `rh`           | Humidity    | `rh`       |
| `pm1_0`        | PM1.0       | `pm1`      |
| `pm2_5`        | PM2.5       | `pm25`     |
| `pm4_0`        | PM4.0       | `pm4`      |
| `pm10_0`       | PM10        | `pm10`     |
| `voc_index`    | VOC Index   | `voc`      |
| `nox_index`    | NOx Index   | `nox`      |

When adding or renaming a metric, keep YAML IDs, `aether_web_ui` config keys, Python codegen, C++ setters/fields, display cache state, and web JS rendering aligned.

### Display Path

`firmware/components/aether_epaper/aether_epaper.h` owns display state and rendering. It has five modes:

- `MODE_BOOT` - startup wave animation (`aether_epaper_boot.h`), until every sensor has a value or 75 s pass
- `MODE_NORMAL` - main dashboard
- `MODE_INFO` - device information / QR screen
- `MODE_RESET` - factory reset confirmation
- `MODE_GIFT` - "Veselé Vianoce" greeting (`aether_epaper_gift.h`), always in Slovak. It is meant to be unplugged: the panel is put to sleep and keeps the picture, and nothing is stored, so the next start is a normal one

The main dashboard lives in `aether_epaper_dashboard.h`; primitives shared by the other screens live in `aether_epaper_layout.h`.

Display behavior worth knowing before changing it:

- The main dashboard only refreshes when what it would draw changes. `make_dashboard_view()` turns readings into a `DashboardView` (formatted text, meter segments, fill levels, verdict), `render_dashboard()` draws only from that view, and the driver compares views. Anything new on the dashboard must go through the view, or changes to it won't trigger a refresh. It also does a full refresh every 24 h to clear ghosting.
- Up to two values from `aether_home` are passed to `tick_and_draw()` as `HomeValues`; NaN draws as `--`. Unused ones take no space: a single value gets the whole width, and without any the climate and meters spread out.
- The dashboard's fonts are in `fonts/Inter_Dashboard_Fonts.h`, generated by `fonts/generate_dashboard_fonts.py` and holding only the characters it draws. The script takes them from the texts in `aether_epaper_text.h`, so run it after changing a text; missing characters are silently skipped. `InterDash15` draws names and units of home values, so it holds all of ASCII plus `ACCENTED`. `encode_text()` turns such runtime text into font codes, with `?` for anything else.
- GxEPD2's BUSY wait (up to 10 s per phase) runs a busy callback that feeds the watchdog. A refresh slower than 8 s marks the panel faulted. Rendering then stops blocking the main loop and retries every 5 minutes, so a missing or broken panel can't boot-loop the device (issue #5). Each refresh logs its duration at DEBUG level (`Display refresh took N ms`). On a working GDEY037T03 a partial refresh takes about 0.4-0.5 s and a full one about 2.3 s.
- `MODE_RESET` cancels itself back to `MODE_NORMAL` after 30 s.

### Temperature Unit Preference

Temperature unit is currently a persisted **ESPHome template select**, not a switch:

- Entity ID: `temp_unit_select`
- Options: `"Fahrenheit"` and `"Celsius"`
- Default initial option: Celsius. A unit the user picked before is restored, by option index, so keep the option order.
- `restore_value: true`

Internally, temperatures stay in Celsius. The display converts at render time, and the web UI toggles units through `POST /api/temp_unit?unit=C|F`.

### Language

The display and the web UI share one language, English (default) or Slovak, persisted in the template select `language_select` (options `"English"` and `"Slovak"`; stored by index, so keep the order).

- Display texts are in `aether_epaper_text.h`, one `Strings` table per language. Slovak texts are written as `encoded<"…">`, which maps accented letters to the single-byte codes used by the generated fonts. The language is part of `DashboardView`.
- Web UI texts are written in English in `web/index.html` and `web/app.js`, and looked up in `web/i18n.js`. Mark static text with `data-t`, show dynamic text with `say(el, text, ...args)`, and add the Slovak text to `i18n.js`. A text without a translation stays in English.
- Slovak uses a decimal comma.
- ESPHome's own pages (the captive portal) and Home Assistant entity names stay in English.

### Web UI Path

`aether_web_ui` registers an `AsyncWebHandler` on the ESPHome web server and serves:

- `GET /` or `/index.html` - the inlined device dashboard (yielded to the captive portal's Wi-Fi form while the setup AP's portal is active)
- `GET /api/state` - JSON state for metrics, the Home Assistant values in use (`home`), firmware version, temp unit, language, and update status
- `POST /api/perform_update` - starts the HTTP update flow
- `POST /api/check_update` - re-checks the OTA manifest
- `POST /api/temp_unit?unit=C|F` - changes the temperature unit select
- `POST /api/language?lang=en|sk` - changes the language select
- `GET /api/home` - Home Assistant settings and fetch status; reports `token_set`, never the token
- `POST /api/home` - saves the settings from a form body (`url`, `token`, `interval`, and `entity_N`, `name_N`, `unit_N`, `style_N`, `min_N`, `max_N` for values 1 and 2); `422` with an error code when invalid
- `GET /api/network` - addresses in use, SSID and whether a static address was reverted
- `POST /api/network` - saves the IP settings from a form body (`mode` = `dhcp`/`static`, `ip`, `subnet`, `gateway`, `dns1`, `dns2`); `422` with an error code when invalid
- `POST /api/home/fetch` and `POST /api/home/clear` - fetch now; forget all settings

Requests are served on the ESP-IDF httpd task, not the main loop:

- Handlers never change entities directly. Selects, update installs and checks go through `this->defer(...)`, as ESPHome's own `web_server` does.
- `/api/state` reads update and unit status from a snapshot that `loop()` refreshes under a mutex. Sensor floats are read directly.
- As of ESPHome 2026.12.2, `web_server_base` wraps every handler registered with `add_handler()`, this one included, and answers `403` to any request whose `Origin` doesn't match `Host`, before the handler runs. Requests without an `Origin` (curl, scripts) and same-origin browser requests pass. `aether_web_ui`'s own check on `/api/*` (`400`, `forbidden_origin`, same rule) is now only a fallback; it would matter only if `web_server: allowed_origins` widened ESPHome's check.
- ESPHome's ESP32 server sends any status other than 200, 204, 400, 401, 403, 404, 409, 422 or 503 as 500, so handlers only use those codes.
- ESPHome's ESP32 server answers `411` to a POST without `Content-Length`, before any handler runs. Browsers always send it; from a shell, use `curl --data '' http://<device-ip>/api/check_update` rather than `curl -X POST`.
- `POST /api/perform_update` returns `409` when no update is available, and `/api/state` includes `install_failed` after an install drops back to AVAILABLE.
- Paths are read with `url_to()` into a stack buffer; `AsyncWebServerRequest::url()` was removed in ESPHome 2026.9.0.
- The component declares `DEPENDENCIES = ["web_server"]`, because `web_server` is what starts the HTTP listener.
 The browser app in `firmware/components/aether_web_ui/web/` polls `/api/state` every **5 seconds** and loads no external resources (no web fonts or CDNs), so it works on a LAN without internet.

### Home Assistant Values

`aether_home` reads up to two numeric entities (`kHomeSlots`) from Home Assistant's REST API (`GET /api/states/<entity>`). Everything is configured in the web UI and stored in flash; there is nothing to set in YAML.

- Requests run on a separate FreeRTOS task, so an unreachable server can't block the main loop. `loop()` only decides when a fetch is due.
- Intervals are listed in `kHomeIntervalsS` (30 s to 1 h, default 1 min) and must match the options in `web/index.html`. Connection errors are retried after a minute at most; a rejected token only after an hour, because Home Assistant can ban clients that keep failing.
- The last value stays on screen through connection trouble for three intervals, at least 5 minutes, then becomes `--`.
- The access token must never be logged, returned by the API or sent to another host: redirects are off, and changing the address requires entering the token again.
- Each value has a style (`HomeStyle`: number, level bar or battery), and an optional name and unit that default to Home Assistant's. Temperatures are converted to Celsius, also the level bar's range. Kelvin is only converted when °C or °F is chosen as the unit, because lights report color temperature in it.
- Names, units and anything else people type or Home Assistant sends must be escaped in JSON and never put into HTML.
- `HomeSettings` is stored as raw bytes. If its layout changes, change `HOME_PREF_KEY` too, and convert the old settings as `migrate_home_settings()` does for firmware 1.1.x (`HomeSettingsV1`, always a battery and a boiler). The old copy is erased the next time the settings are saved or cleared, so a rollback still finds it.

### Network Settings

`aether_network` switches between DHCP and a static IP address at runtime. ESPHome's own `manual_ip` is a compile-time table, so don't combine the two.

- ESPHome turns DHCP on before every connection. The component applies the static address through `esp_netif` on each `WIFI_EVENT_STA_CONNECTED`.
- That handler runs on ESP-IDF's event task, which has 2304 bytes of stack. Don't log or format strings in it; `loop()` logs the result.
- A new static address is on trial: it is written to flash only once a web request arrives on it (`note_request()`), and dropped after 3 minutes or a restart otherwise. Keep this, or a typo makes the device unreachable.
- The address is tied to the SSID it was set on; other networks use DHCP.
- `NetworkSettings` is stored as raw bytes. If its layout changes, change `NETWORK_PREF_KEY` too.

### Web UI Build Pipeline

`firmware/components/aether_web_ui/__init__.py` runs `_generate_html_header()` at import/codegen time:

1. Reads `web/index.html`, `web/style.css`, `web/i18n.js`, and `web/app.js`
2. Inlines CSS and JS into the HTML
3. Writes `aether_web_ui_html.h` as a raw string literal

Always edit the `web/` source files, never the generated header.

### OTA / Update Path

The release firmware (`aether.yaml`) installs updates only through `update: platform: http_request`, from this fork's manifest over verified HTTPS, or over USB.

- There is deliberately no `ota: platform: esphome` in `aether.yaml`. It would let anyone on the LAN flash firmware, and a password would be readable in the public binary.
- `firmware/aether-dev.yaml` includes `aether.yaml` as a package and adds `ota: platform: esphome` for development flashing over Wi-Fi. Never release it.
- `web_server: ota: false` keeps `POST /update` closed. The captive portal still accepts uploads while the setup AP is active, as ESPHome's recovery path.

This repo is a fork of `EnriqueNeyra/aether` and publishes its own updates. When merging from the original, keep this fork's `fw_version`, manifests, update source and `pages.yml`; the original's would send devices back to its firmware.

Current OTA source in firmware:

- Site: `https://tomasrebro.github.io/aether/` (GitHub Pages, source "GitHub Actions", no custom domain). The address is set in `aether.yaml` (`update: source`) and `aether_epaper.h` (`INFO_INSTRUCTIONS_URL`, the info screen's QR code), and linked from `README.md`.
- Manifest URL: `https://tomasrebro.github.io/aether/ota-manifest.json`
- Binary path inside the manifest: `aether-ota.bin`, relative to the manifest, a GitHub Pages mirror of that version's GitHub Release asset (copied by `pages.yml`, which checks it against the manifest MD5)
- `http_request: verify_ssl: true` - the TLS certificate is checked against ESP-IDF's common CA bundle. GitHub Pages serves a Let's Encrypt chain that is cross-signed by ISRG Root X1, which is in that bundle. Releases pick up newer bundles, so keep shipping them regularly.
- A device offers an update whenever the manifest's version differs from its own, not only when it is newer. This fork's versions start at 1.1.0 to stay apart from the original's 1.0.x tags.
- `pages.yml` skips a push whose version has no GitHub Release yet; the release triggers it again.

The web UI triggers installation through `fw_update_->perform(false)`.

### Network and Boot Behavior

- The device starts with a temporary AP for captive-portal onboarding.
- After 10 minutes, if Wi-Fi is still unconfigured, firmware disables Wi-Fi and enters offline mode.
- `api.reboot_timeout: 0s` and `wifi.reboot_timeout: 0s` avoid reboot loops while disconnected.
- `web_server` runs on port 80 with local access enabled, `ota: false`, and without `include_internal`.
- `improv_ble` uses `authorizer: boot_button`, so Bluetooth Wi-Fi provisioning needs a physical button press.

### Button Behavior

The boot button supports three gestures via `on_multi_click`:

- Short press (50ms-1s): toggle normal/info screen
- Medium press (1.2-2.9s, on release): from the info screen only, show the gift screen. A short press leaves it; long presses are ignored there
- Long press (>=3s): enter reset flow, confirm reset, or reboot from disconnected info mode depending on the current display mode. An unconfirmed reset screen times out after 30 s.

The button has a 10 ms `delayed_on_off` debounce filter. It is also the `improv_ble` authorizer, so pressing it authorizes Bluetooth provisioning.

## Web and Manifests

`www/` contains the combined Quick Start Guide and USB flashing flow. It uses ESP Web Tools over Web Serial, self-hosted from `www/vendor/` at a pinned version, and loads no third-party scripts. Fontshare's CSS for the Satoshi logo font is the only external resource.
`manifests/` contains the JSON definitions used by both the flasher and firmware updates:

- `manifest.json` points to the factory image (`aether-factory.bin`) for ESP Web Tools. Its `name` must stay equal to the ESPHome `project.name` (`syntropylabs.aether`): Improv reports that name, and ESP Web Tools uses the match to offer a settings-preserving update instead of an erase-and-install.
- `ota-manifest.json` points to the OTA image (`aether-ota.bin`) and its MD5. It is for the firmware's `http_request` update only; it has no `parts`, so ESP Web Tools cannot use it.

If you change release artifact names or URLs, update both the firmware OTA source and the manifests in `manifests/`.

## Hardware and Enclosure

Keep work here brief unless the user explicitly asks for PCB or CAD changes.

- `hardware/pcb/` contains the KiCad project (`Aether.kicad_pro`, `.sch`, `.kicad_pcb`)
- `hardware/manufacturing/` contains generated fabrication outputs, BOM, and centroid files
- `hardware/datasheets/` contains reference PDFs used during design
- `enclosure/` contains SolidWorks part and assembly files for the enclosure and display stack

Do not casually rename or reorganize CAD, KiCad, or manufacturing artifacts; these files are tooling-sensitive and often referenced outside the repo.

## Build and Validation

### Firmware

From the repo root:

```bash
esphome config firmware/aether.yaml
esphome compile firmware/aether.yaml
```

From inside `firmware/`:

```bash
esphome config aether.yaml
esphome compile aether.yaml
```

To flash a development build over Wi-Fi, use the dev config. The device must already run a dev build; release builds only accept USB or the official update:

```bash
esphome run aether-dev.yaml --device <device-ip>
```

Build output lands in `.esphome/build/aether/build/`. `release.yml` searches the whole build tree for `firmware.factory.bin` / `firmware.ota.bin`, so it also handles the PlatformIO layout (`.pioenvs/aether/`).

### ESPHome Version Policy

This project tracks the **latest ESPHome release**. `release.yml` installs the newest ESPHome on every release, so a new ESPHome version can break `main` with no repo change.

- `build.yml` compiles every PR, and runs weekly, against the latest stable ESPHome. Its "Release config (ESPHome stable)" job builds exactly what `release.yml` builds; make it the required status check on `main`. An early-warning job, "Release config (ESPHome beta)", reports failures as annotations without failing the check. It pins the newest pre-release of ESPHome only, not of its dependencies.
- GitHub disables scheduled workflows after 60 days without repository activity. If the weekly run stops, re-enable it in the Actions tab.
- Treat ESPHome deprecation warnings as must-fix. They name the release that removes the feature, and `build.yml` surfaces them as annotations and in the job summary.
- Build locally with the newest ESPHome before changing firmware. ESPHome supports Python 3.12-3.14.
- Toolchain: `aether.yaml` sets `esp32: toolchain: esp-idf`, ESPHome's native build, which still reads the libraries in `esphome.platformio_options.lib_deps`. The PlatformIO toolchain is deprecated and ESPHome removes it in 2027.2.0. It also needs `lib_ldf_mode: deep+` for Adafruit GFX to find Adafruit BusIO, which the esp-idf toolchain ignores with a warning, so the YAML no longer sets it.

## Codebase Conventions

### C++ / Firmware

- Custom code lives under `namespace aether`.
- `aether_epaper` is header-only and organized around free functions/state in a nested namespace.
- `aether_web_ui` uses the `AetherWebUI` class extending `esphome::Component` and `AsyncWebHandler`.
- `aether_epaper_layout.h` and `aether_epaper_dashboard.h` are templated for display-type-independent layout rendering.
- Prefer lightweight/static patterns over heap-heavy abstractions.
- Feed the watchdog during paged display rendering loops.

### Python Codegen

- Keep `CONFIG_SCHEMA`, `to_code()`, and the C++ API in sync.
- `AUTO_LOAD = ["web_server_base", "update"]` is required and should remain intact.
- The current temperature-unit dependency is `select.Select`, not `switch.Switch`.

### Web UI

- Device UI sources live in `firmware/components/aether_web_ui/web/`.
- The UI is a small single-page app with four tabs: Environment, Home Assistant, Network, and Firmware & Updates.
- The frontend expects the `/api/state` schema to stay stable unless the user explicitly wants an API change.

## Safe Change Rules

- Prefer small, wiring-consistent changes over broad rewrites.
- Preserve stable IDs, config keys, API keys, and route names unless migration is part of the task.
- When editing firmware features that span YAML, Python, C++, and browser JS, update every touchpoint together.
- When changing OTA behavior, keep `firmware/` and `manifests/` aligned.
- Pushes to `main` that touch `firmware/` cut a release that is offered to every device over OTA. For firmware changes that should not ship yet, put `[skip release]` in the pushed commit's message. When merging a PR, that means the merge commit's subject or the PR title, since GitHub puts the PR title in the merge commit. Changes to `www/` and `manifests/` only redeploy the site.
- `release.yml` rebases its version-bump commit onto `main` if `main` moved during the build, and tags the commit that was pushed.

## Licensing

- `firmware/` is GPLv3 (`firmware/LICENSE`) because the firmware is built on GPLv3 code (ESPHome's C++ runtime, GxEPD2). Anything added to the firmware build must be GPLv3-compatible (e.g. MIT, BSD, Apache-2.0, LGPL, GPLv3). Never add non-commercial or proprietary code to it.
- Everything else (hardware, enclosure, `www/`, manifests, docs) is CC BY-NC-SA 4.0; see the root `LICENSE`.
- Third-party assets keep their own licenses: the Inter font (SIL OFL 1.1) in `firmware/components/aether_epaper/fonts/` (see its README), and ESP Web Tools (Apache-2.0) and Inter in `www/vendor/`. Don't commit Satoshi font files; the site loads it from Fontshare.

## Maintenance Rule

Keep this file, as well as any other markdown documentation, in sync with the actual repo. Update it when repository structure, firmware wiring, or OTA/flash workflows materially change.

README images live in `docs/images/` and are linked by relative path. Resize photos before adding them: about 1400 px wide for images shown at 700 px, 1600 px for the top banner, as progressive sRGB JPEGs of roughly 50-100 KB each. Full-size camera photos (3-4 MB each) make the README slow to load. The same applies to `www/assets/`: the site's device photo is an 880 px WebP (about 60 KB), since the page shows it at most 440 px wide.

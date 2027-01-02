![Home Assistant](https://img.shields.io/badge/home_assistant-2024.11+-blue.svg?logo=homeassistant)

# WIzar

**WIzar** is a Wi-Fi gateway (based on a D1 Mini and a CC1101 radio module) that receives the readings your **Izar** water meter sends by radio, and publishes them to your home automation with MQTT.

- 🔎 Finds the meters around and helps you recognise yours: no meter ID to know
- 💧 Follows up to 4 meters (cold water, hot water, ...), each with its own name
- 📡 MQTT with Home Assistant auto-discovery
- 🖥️ Web interface: live readings
- ⬆️ Online firmware update from GitHub (also as a Home Assistant Update entity)
- 💾 Configuration backup and restore
- 🔒 Optional password protection of the web interface

> [!NOTE]
> WIzar only listens: it never sends anything to the meter and doesn't touch it.

> [!IMPORTANT]
> WIzar is in early development (0.1.0) and no release is published yet: see [Firmware](#install-the-firmware) to build it.

## Contents

- [WIzar](#wizar)
  - [Contents](#contents)
  - [Quick start](#quick-start)
  - [Build your gateway](#build-your-gateway)
    - [Parts](#parts)
    - [Wiring](#wiring)
    - [Install the firmware](#install-the-firmware)
  - [First boot](#first-boot)
  - [Find your meter](#find-your-meter)
  - [Web interface](#web-interface)
    - [Overview](#overview)
    - [Settings](#settings)
      - [WiFi](#wifi)
      - [System](#system)
      - [Water meters](#water-meters)
      - [Home Automation](#home-automation)
      - [Backup \& Restore](#backup--restore)
      - [Maintenance](#maintenance)
    - [Firmware](#firmware)
  - [MQTT topics](#mqtt-topics)
  - [Home Assistant](#home-assistant)
  - [Troubleshooting](#troubleshooting)
  - [Recovery Mode](#recovery-mode)
  - [Credits](#credits)

## Quick start

1. [Connect](#wiring) the CC1101 radio module to the D1 Mini and [install the firmware](#install-the-firmware)
2. Connect to the `WIzar` Wi-Fi network (password: `password`)
3. In **Settings**, enter your Wi-Fi credentials and click **Save & apply**
4. Open <http://wizar.local> and click **Find my meter** (see [Find your meter](#find-your-meter))
5. Configure [Home Automation](#home-automation)

## Build your gateway

### Parts

- a **D1 Mini** (ESP8266). An **MH-ET LIVE ESP32 MiniKit** can be used too
- a **CC1101** radio module for **868 MHz**, with its antenna

> [!NOTE]
> The CC1101 chip can be tuned to several frequencies, but the other components and the antenna of each module are made for one of them. A 433 MHz module may receive a meter that is very close, with a much shorter range.

### Wiring

![Wiring of the CC1101 module to the D1 Mini](img/wiring.svg)

The same wiring, with the pins of the ESP32 MiniKit too:

| CC1101 | D1 Mini | ESP32 MiniKit |
| --- | --- | --- |
| `VCC` | `3V3` | `3V3` |
| `GND` | `G` | `GND` |
| `SCK` | `D5` | `IO14` |
| `MISO` | `D6` | `IO12` |
| `MOSI` | `D7` | `IO13` |
| `CSN` | `D8` | `IO15` |

`GDO0` and `GDO2` are not used.

> [!WARNING]
> The CC1101 works with **3.3 V only**: never connect `VCC` to `5V`, it would destroy the module. Unplug the board before changing the wiring.

The position of the pins differs from one CC1101 module to another: follow the names printed on yours, or its documentation. They may be named differently: `SCLK` for `SCK`, `SO` or `GDO1` for `MISO`, `SI` for `MOSI`, `CS` or `SS` for `CSN`.

### Install the firmware

The firmware is built with [PlatformIO](https://platformio.org/) (e.g. its extension for VS Code). Connect the board with USB, then, from the folder of the project:

```sh
pio run -e d1_mini -t upload
```

Use `-e mhetesp32minikit` for the ESP32 MiniKit.

Next versions can be installed from the web interface (see [Firmware](#firmware)).

## First boot

On first boot, the module creates its own Wi-Fi network (AP mode):

| SSID | Password |
| --- | --- |
| `WIzar` | `password` |

You should be redirected to the module page automatically. If not, go to <http://192.168.4.1>.

Once the module is connected to your Wi-Fi network, it is reachable at 👉 <http://wizar.local> 👈

> [!NOTE]
> The access point is only started when the module is not connected to your Wi-Fi network (first boot, wrong settings, network down).

## Find your meter

A meter sends its reading all the time, for everyone: WIzar lists the meters it hears, which can include the ones of your neighbours. You only have to recognise yours. The numbers on the picture are those of the steps below.

![Settings page: Find your meter](img/find-meter.png)

1. Place the module close to the meter
2. On the **Overview**, click **Find my meter**: it opens **Settings** → **Water meters**
3. Wait for the meters to appear. Each one is listed once two of its messages have been received, usually within a minute
4. Type what the dial of your meter shows, e.g. `842317` (every digit, red ones included) or `842` (only the m³, often in black): the closest readings come first, and the ones that match are marked **Matches your dial**
5. If several meters match, type every digit, or use the **Tap test**: open a tap for about a minute, your meter is the one that moves most
6. Click **This is mine**, give the meter a name, then click **Save & apply**

To add a second meter, click **Follow another meter**.

> [!TIP]
> On some meters, WIzar also shows the serial number printed on the meter (e.g. `C15FA123456`), before the ID sent by radio: it is the easiest way to recognise yours.

Once your meter is found, you can move the module away from it, as long as the **Overview** still shows recent readings.

## Web interface

The web interface has three pages (**Overview**, **Settings** and **Firmware**) and works on phones. It follows the light or dark theme of your device; the button at the top right switches it.

### Overview

![Overview page](img/overview.png)

1. **Live**: values update by themselves. When a newer page takes the live updates, this one shows **Paused**: click **Resume** to get them back
2. **Water meters**: last reading of each followed meter, in litres, when it was received, alarms, remaining battery life, printed serial number (when the meter sends it) and signal strength
3. **MQTT**: broker connection state and connection count (shown when MQTT is used)
4. **System**: firmware, serial number, uptime, local time and free heap of the module. Logged crashes are shown at the top of the page, with Download and Clear buttons
5. **Network**: connection, signal, IP address, MAC, access point

**Radio module not detected** is shown when the CC1101 doesn't answer, see [Troubleshooting](#troubleshooting).

### Settings

Settings are grouped into **Device**, **Application** and **Maintenance** (list on the left on wide screens). Changed settings are kept until you click **Save & apply** in the bar at the bottom of the page (or **Discard**).

![Settings page: Device](img/settings-device.png)

#### WiFi

- **Network**: nearby networks (strongest signal first). Click one to fill in the SSID
- **SSID & Password**: credentials of your Wi-Fi network
- **Hostname**: name of the module on the network
- **Static IP**: use a fixed IP configuration instead of DHCP
  - **IP address, Netmask, Gateway, DNS 1 & 2**: fixed IP configuration (IP address is required)

Leave the SSID empty to keep the module in AP mode (reachable at <http://192.168.4.1>).

#### System

- **Timezone**: your timezone, used for the module local time (default: Europe/Paris)
- **NTP server**: time server used by the module (IP or DNS name). Leave empty to use `pool.ntp.org` (default)
- **Web password**: protects the web interface with a password (user: `admin`). Leave empty to disable authentication (default). The password is never requested from devices connected to the module's own Wi-Fi network (AP mode). After setting a new password, the page reloads and asks for it

![Settings page: Application](img/settings-application.png)

#### Water meters

The followed meters (4 at most), with their ID and last reading:

- **Rename**: change the name of a meter. Its MQTT topics don't change, they use its ID
- **Remove**: stop following a meter
- **Follow another meter**: list the meters heard, see [Find your meter](#find-your-meter)
- **Ignore tampering alarms**: hide `Sensor tampering` and `Mechanical tampering`, current and past, from the pages, MQTT and Home Assistant. A meter can keep this alarm long after maintenance work. The other alarms are still reported

#### Home Automation

- **Protocol**: **Disabled** or **MQTT**
- **Broker, Port, Username, Password**: MQTT broker details (username and password are optional)
- **Upload period**: time between two publications, in seconds (15 at least, 60 by default)
- **Base topic**: prefix of all WIzar topics (placeholders: `$sn$`, `$mac$`, `$model$`, default `$model$`)
- **MQTT type**: topics and format of the readings, see [MQTT topics](#mqtt-topics). The topics of your own meters are shown below the field
- **Home Assistant discovery**: enable/disable Home Assistant auto-discovery (see [Home Assistant](#home-assistant))

#### Backup & Restore

- **Backup**: downloads the configuration in a JSON file named after the module serial number, firmware version and date. WiFi settings are not included
- **Restore**: select a backup file, check the summary of the settings that will be replaced, then confirm. The module restarts with the restored configuration; its WiFi settings are kept as they are

> [!WARNING]
> The backup contains the **Web password** and the MQTT password: keep the file in a safe place. Restoring it also replaces the current Web password, or removes it if the backup has none.

#### Maintenance

- **Restart**: restart the module
- **Recovery Mode**: reminder of how to start the module in [Recovery Mode](#recovery-mode)
- **Reset configuration**: erase all settings (System, WiFi, Application) and restart the module with its default configuration (after a confirmation). The module then starts its own Wi-Fi network (AP mode, see [First boot](#first-boot)) and is reachable at <http://192.168.4.1>

### Firmware

- **Installed / Available**: version installed on the module and latest release published on [GitHub](https://github.com/Domochip/WIzar/releases), with its title, date, summary and link
  - **Check again**: check GitHub again for the latest release
  - **Update**: download and install the latest release (shown as **Up to date** when there is no newer version)
- **Manual update**: drop a firmware file, or click to browse, then confirm
  - Expected file name: `WIzar.x.y.z.bin` (`WIzar.esp32.x.y.z.bin` for the ESP32)

> [!CAUTION]
> Do not power off the module during the update. It reboots automatically when the update is done.

- ℹ️ Online update requires Internet access from the module (not available in AP mode). If you configured a static IP, make sure Gateway and DNS are set (not needed with DHCP).
- 🏠 With MQTT and Home Assistant discovery enabled, a firmware **Update** entity is also available in Home Assistant (checked once a day).

## MQTT topics

The readings are published under the ID of each meter (8 hexadecimal digits, e.g. `21A07C35`), in litres. The **MQTT type** defines the topics:

| MQTT type | Topic | Content |
| --- | --- | --- |
| **Generic** | `{baseTopic}/21A07C35` | `842317` |
| **Generic JSON** (default) | `{baseTopic}/21A07C35` | `{"Name":"Water","Reading":842317,"Alarms":"No alarm","PastAlarms":"No alarm","Battery":7.5,"Serial":"C15FA123456","Signal":-80}` |
| **Generic Categorized** | `{baseTopic}/21A07C35/Name`<br>`{baseTopic}/21A07C35/Reading`<br>`{baseTopic}/21A07C35/Alarms`<br>`{baseTopic}/21A07C35/PastAlarms`<br>`{baseTopic}/21A07C35/Battery`<br>`{baseTopic}/21A07C35/Serial`<br>`{baseTopic}/21A07C35/Signal` | `Water`<br>`842317`<br>`No alarm`<br>`No alarm`<br>`7.5`<br>`C15FA123456`<br>`-80` |

| Value | Description |
| --- | --- |
| `Alarms` | Alarms of the meter, separated by commas, or `No alarm`: `General`, `Leak`, `Blocked`, `Backflow`, `Underflow`, `Overflow`, `Submerged`, `Sensor tampering`, `Mechanical tampering` |
| `PastAlarms` | Alarms that are over, but that the meter remembers, or `No alarm`: `Leak`, `Mechanical tampering` |
| `Battery` | Remaining battery life estimated by the meter, in years |
| `Serial` | Serial number printed on the meter. Missing when the meter doesn't send it |
| `Signal` | Strength of the radio signal received from the meter, in dBm: the closer to 0, the better |

The **Generic** type only has the reading.

A reading is published at the end of the "Upload period" during which it was received: nothing is published for a meter that is not heard anymore. The last readings are published again when the module connects to the broker. They are not retained.

Other topics published by the module:

| Topic | Content |
| --- | --- |
| `{baseTopic}/connected` | `0`: not connected / `1`: connected |
| `{baseTopic}/Core` | Module status in JSON (manufacturer, model, sn, version, uptime in seconds, localtime, freeheap), refreshed every "Upload period" |
| `{baseTopic}/WiFi` | Wi-Fi status in JSON (apmode, stationmode, stationip, bssid, rssi, ...), refreshed every "Upload period" |
| `{baseTopic}/App` | WIzar status in JSON, refreshed every "Upload period" (see below) |
| `{baseTopic}/update` | Latest available firmware update information |
| `{baseTopic}/update/install` | Command topic to trigger a firmware update (used by Home Assistant) |

Main values of `{baseTopic}/App`:

| Key | Description |
| --- | --- |
| `radio` | `true` when the CC1101 radio module is detected |
| `meters` | Followed meters: `id` (decimal), `name`, `usage` (last reading, in litres) and `age` (seconds since it was received). `serial`, `battery`, `signal`, `alarms` and `pastalarms` are the values described above (the last two are empty when there is none). Only `id` and `name` are present until the meter is heard |

## Home Assistant

With MQTT and **Home Assistant discovery** enabled (Home Assistant 2024.11 or newer), these devices are created automatically (device discovery):

- **one device per followed meter**, with its name and a water sensor in litres, which can be added to the water consumption of the **Energy** dashboard. Except with the **Generic** MQTT type: **Leak** (on/off), **Alarms**, **Past alarms**, **Battery life**, **Serial number** and **Signal** too
- **the module**, named after its hostname: connectivity, Wi-Fi signal, BSSID, Wi-Fi and MQTT connection counts and last disconnection reasons, firmware **Update**

A meter removed from WIzar is removed from Home Assistant too. Discovery data and states are published again when Home Assistant restarts.

## Troubleshooting

| Problem | What to check |
| --- | --- |
| **Radio module not detected** | Unplug the board and check each wire of the [Wiring](#wiring), `VCC` on `3V3` included. A badly soldered pin header is a common cause. The module is looked for every 5 seconds: the message disappears by itself once it answers |
| No meter appears | Move the module next to the meter: walls, pits and metal covers block the signal. Check that the antenna is connected, and that the radio module is made for 868 MHz. Each meter needs two messages to be listed: wait a few minutes |
| Still no meter, right next to it | Check that the meter is an **Izar with radio**: other meters are not supported |
| My meter is not in the list, but others are | Only 24 meters are kept: where there are more, the ones heard longest ago are replaced. Move the module closer to your meter |
| No meter matches my dial | Yours may not have been heard yet: wait a few minutes. Type every digit of the dial, or only the m³ ones (often black) |
| The reading is not updated anymore | **Overview** shows when it was received. Move the module closer to the meter, or improve the position of the antenna |
| "Not heard since the module started" | Readings are not kept when the module restarts: the next messages of the meter bring them back |
| `wizar.local` does not open | Some devices (e.g. Android, some Windows setups) don't support mDNS: use the module IP address (shown in your router) |
| Wrong Wi-Fi settings, module unreachable | If it can't connect, the module starts its own access point: connect to it and go to <http://192.168.4.1>. You can also press the RST button 3 times to start in [Recovery Mode](#recovery-mode) |
| Web Password forgotten | Press the RST button 3 times to start in [Recovery Mode](#recovery-mode): the password is not requested, so you can change it in **Settings** → **System** |
| Online Update fails | The module needs Internet access. If you configured a static IP, make sure Gateway and DNS are set (not needed with DHCP) |
| MQTT not connected | **Overview** → **MQTT** shows the connection state. When the broker can't be reached, the module tries again after 20 seconds, then waits 20 seconds more after each failed attempt (up to 2 minutes) |

## Recovery Mode

Recovery Mode gives you access to the module when you can't reach it normally, without losing its configuration. Use it when:

- the module can't be reached after a Wi-Fi settings change (wrong SSID, password or static IP)
- you forgot the **Web Password**

**Enter Recovery Mode**:

- press the **RST** button of the board **3 times in a row**, each press within 5 seconds of the previous one
- on the D1 Mini, only presses of the RST button are counted: unplugging/replugging the module does not trigger Recovery Mode. On the ESP32, power-ups are counted too

**In Recovery Mode**:

- the module does not connect to your Wi-Fi network: it only starts its own (SSID and password in [First boot](#first-boot)). Connect to it and go to <http://192.168.4.1>
- the **Web Password** is not requested
- the stored configuration is loaded but not modified: nothing is erased

**Leave Recovery Mode**:

- save the settings (e.g. **Settings** → **WiFi** or **Settings** → **System**), after a confirmation: the module goes back to normal operation immediately (connection to your Wi-Fi network, **Web Password** if set). Reconnect your device to your Wi-Fi network and open the module address
- or reboot the module: it starts normally with its stored configuration

## Credits

- The [wmbusmeters](https://github.com/wmbusmeters/wmbusmeters) project, whose public sample messages are used to check the decoding of the Izar ones
- The [izar-wmbus-esp](https://github.com/maciekn/izar-wmbus-esp) library by MaciekN, used by the first versions of WIzar

# Roller Shutter Control Panel — Main CPU (ESP8266)

This serves as the primary CPU for the roller shutter control panel; it uses the [ESP8266]
microcontroller and is programmed using the [Arduino IDE].

## Introduction

This firmware runs on an ESP8266 module and acts as the “brain” of a roller shutter control panel.
It drives a 16x2 I²C LCD; reads panel buttons; and commands three shutters through a radio module
via I²C. When Wi-Fi is enabled it connects as a station; fetches the current temperature and the
timezone shift; keeps the clock in sync; and shows status on the LCD. All common settings can be
changed from the panel; no reflash required.

## Alexa (local)

The panel can be controlled by voice with an Amazon Echo on the same network, without cloud
services or accounts. It uses [Espalexa], which emulates a Philips Hue bridge; for Alexa each
shutter is a **dimmable light** named `Persiana izquierda`, `Persiana central` or
`Persiana derecha`.

| Alexa command                  | Shutter action |
|--------------------------------|----------------|
| "enciende" (turn on)           | Up             |
| "apaga" (turn off)             | Down           |
| "pon al 50 %" (any brightness) | Stop           |

Setup:

1. Make sure Wi-Fi is connected and **ALEXA: SI** is set in *CONFIG DE WIFI* (enabled by
   default).
2. Say "Alexa, busca dispositivos" (or *Add device → Other* in the Alexa app). Three lights
   appear.
3. For natural phrases, create **Routines** in the Alexa app, for example:
   "Alexa, sube la persiana izquierda" → turn on *Persiana izquierda*;
   "baja" → turn off; "para" → set brightness to 50 %.

Notes:

- **Keep the shutters out of light groups and rooms with lights.** Otherwise "Alexa, apaga las
  luces" would lower them.
- Alexa talks to the panel through its IP address. Reserve the panel's IP in the router (DHCP
  reservation); if the IP changes, reboot the panel and run device discovery again.
- Only real Echo devices are supported. While a configuration menu is open, Alexa commands are
  not handled (same as OTA).
- A status page is available at `http://<panel-ip>/espalexa`.
- Wi-Fi power saving is disabled once Alexa starts, so discovery is reliable.

## Proposed Enhancements

1. **AP fallback for first-time setup.** If repeated station connects fail; bring up a temporary AP
   and a tiny config page; go back to STA when saved.
2. **Location and API key in UI.** Add menu items to edit OpenWeatherMap `lat` and `lon` and rotate
   the API key; mask the key in the UI; store in the settings file.
3. **HTTPS for the web UI** start with a self-signed cert; allow uploading a new certificate for
   encrypted credentials.
4. **Language option** Keep Spanish strings; add English selection in a simple Language menu.
5. **Update radio-module** Update radio-module firmware from ESP8266; and from the web UI or OTA.
6. **Diagnostics** Optional web pages to visualize additional data when it adds value.

[ESP8266]: https://en.wikipedia.org/wiki/ESP8266
[Arduino IDE]: https://www.arduino.cc/en/Main/Software
[Espalexa]: https://github.com/Aircoookie/Espalexa

# Retro Desk Display

![The Retro Desk Display on a desk, showing the time and the weather](docs/img/1-hero.jpg)

<sub>The pictures are renderings, made from the same files that you print.</sub>

<!-- PHOTO: put a real photo of the finished device here, for example:
![The finished device](docs/img/0-photo.jpg)
-->

**A little e-paper display for your desk. Clock, weather, and messages from your own network. Print it, solder one pin header and eight wires, flash it in the browser.**

Printing takes about 7 hours, so let it run while you do something else. After that, plan one evening.

The case is printed and built, and everything fits. The firmware is new: it passes its tests on a computer, but has not run on a device yet.

## Three ways in

- **Just build it.** Follow the [build guide (PDF)](docs/retro-desk-display-build-guide.pdf). It covers parts, printing, wiring, assembly and setup. You do not write any code.
- **Modify it with AI.** Give this repo to your AI and tell it what you want. Start at [For all vibe coders](#for-all-vibe-coders-who-want-to-modify-this).
- **Write your own code.** The firmware is small on purpose. One screen is one file. Jump to [Write your own code](#write-your-own-code).

## Parts

<!-- VARIANT heat-insert: the two insert and screw rows depend on the version of the case. -->

| Qty | Part | Good to know |
|---|---|---|
| 1 | Waveshare 4.2inch e-Paper Module, 400 × 300, black and white, SPI | Rev2.2 board with the V2 panel. Not the raw panel, not a version with red or yellow |
| 1 | Waveshare ESP32-C3-Zero | without pin header |
| 1 | Pin header, 8 pins, straight, 2.54 mm | for the display |
| 8 | Jumper wires, 20 cm, female plug on one end | 10 cm is too short |
| 9 | M3×6 button head screw, hex socket | display, sides, top |
| 4 | M3×6 countersunk screw, hex socket | ESP module |
| 9 | M3 heat-set insert, 5 mm outer diameter, 4 mm long | all in the base |
| 1 | USB-C cable that carries data, and any 5 V USB power supply | many cables can only charge |
| | Filament: 88 g white PETG, 13 g black PETG, 80 g light brown matte PLA | plus three drops of glue |

Tools: 3D printer, soldering iron with a tip for heat-set inserts, flush cutters, wire stripper, 2 mm hex key, multimeter, and a computer with Chrome, Edge or Opera.

Search terms and details are in the build guide.

![All printed parts](docs/img/6-parts.jpg)

### Which file do I print?

The 3MF from the quick start has everything on three plates. If you use the single STL files, take these:

| Print this | Qty |
|---|---|
| `hood-grooves`, `base-flush-heat-insert`, `chin-insert`, `side-inlay-left`, `side-inlay-right`, `esp-module` | 1 each |

These files are in the folder too, but they are not part of this build:

| File | Status |
|---|---|
| everything with `insert-free` in its name, `fit-test` | not print-tested yet |
| `hood-recess`, `base-raised-heat-insert` | other looks for hood and base, not print-tested yet |

## Quick start

1. **Print.** Open [`retro-desk-display-heat-insert.3mf`](hardware/3mf/retro-desk-display-heat-insert.3mf) in Bambu Studio and print the three plates. Another printer? Take the [STL files](hardware/stl). There are [STEP files](hardware/step) too.
2. **Solder.** Pin header on the display, eight wires on the ESP32 board. See [Wiring](#wiring).
3. **Flash.** **[Flash it in your browser](https://xP0m1d0r.github.io/retro-desk-display/docs/flash/)** with Chrome, Edge or Opera. Plug in the board, click the button. Do this before you close the case.
4. **Assemble.** Eight steps, 13 screws, all in the [build guide](docs/retro-desk-display-build-guide.pdf). The small clip that holds the ESP32 board is not print-tested yet.
5. **Set up.** The display shows its own WiFi name and a password. Join it with your phone, open `http://192.168.4.1`, pick your WiFi. From then on the settings live at `http://retro-display.local`.

## Wiring

> **VCC to 3V3, not 5V.** 5V sits right next to GND on the ESP32 board. Count twice.

| Display | ESP32-C3-Zero | Wire |
|---|---|---|
| VCC | 3V3 | red |
| GND | GND | black |
| DIN | GPIO0 | blue |
| CLK | GPIO1 | yellow |
| CS | GPIO2 | orange |
| DC | GPIO3 | green |
| RST | GPIO4 | white |
| BUSY | GPIO5 | purple |

![Wiring plan with eight colored wires](docs/img/wiring.png)

The jumper wires plug onto the pin header of the display. On the ESP32 board you solder them. Want to solder both ends? Works too.

## The screens

| Clock | Weather | Message |
|---|---|---|
| ![Clock screen](docs/img/screen-clock.png) | ![Weather screen](docs/img/screen-weather.png) | ![Message screen](docs/img/screen-message.png) |
| Time, date, week number. After the first time sync it needs no internet. | Now, high, low, rain. Data from Open-Meteo, no key, no account. | Send a text from the settings page or with one line of code. |

![Three displays side by side](docs/img/7-three-screens.jpg)

### Send a message

```bash
curl -X POST http://retro-display.local/api/message \
  -H "Content-Type: application/json" \
  -d '{"text": "Dinner is ready!"}'
```

Up to 200 characters and 10 lines. An empty text removes the message. If you set a password for the settings page, add `-u :YOUR_PASSWORD`. After a power cut the message is gone.

Home Assistant works the same way. We have not tried it with a real one yet, tell us how it goes. In `configuration.yaml`:

```yaml
rest_command:
  retro_display:
    url: "http://retro-display.local/api/message"
    method: post
    content_type: "application/json"
    payload: "{{ {'text': message} | to_json }}"
    # Only with a password:
    # username: "display"
    # password: !secret retro_display_password
```

And in an automation:

```yaml
action: rest_command.retro_display
data:
  message: "The washing machine is done."
```

If it does not find `retro-display.local`, use the IP address.

### What goes online

No account, no cloud, no tracking, no server of ours. The device asks a time server for the time and Open-Meteo for the weather. Switch the Weather screen off and it never asks for weather. Updates come over USB.

- Open-Meteo gets your IP address and your place, rounded to about 1 km. When you search a place, your browser asks Open-Meteo directly.
- Nothing is reachable from the internet, as long as you do not open a port in your router.
- The settings page uses plain HTTP. Everybody in your network can open it until you set a password. Use one that you use nowhere else.
- Your WiFi password is never shown again. It is stored on the board without encryption, so do a factory reset before you give the device away.

## For all vibe coders who want to modify this

Take it. Break it. Make it yours.

Download the repo, open the folder in your AI tool, say what you want. The file [AI.md](AI.md) tells your AI how the device works and, more important, what it should leave alone. Some of the code looks odd. It is odd for a reason, and the reason is written down.

You can see every screen in your browser before you touch the real thing:

```
python3 tools/sim.py
```

Five prompts to copy:

```text
Read AI.md first. Add a screen that counts down the days to a date I can set in the web UI.
```

```text
Read AI.md first. Add a screen that shows the moon phase. Calculate it, do not use an API.
```

```text
Read AI.md first. Add a screen with the air quality from Open-Meteo for my place. Show me the picture from the simulator first.
```

```text
Read AI.md first. Show the temperature of my living room. My home automation should send it with a POST request, like a message.
```

```text
Read AI.md first. Give the clock screen a second time zone that I can choose on the settings page.
```

## Write your own code

- One screen is one file in `firmware/src/screens/`. Data goes in, a picture comes out. It knows nothing about WiFi or the display driver.
- Data sources live in `firmware/src/sources/`, pins only in `firmware/src/pins.h`.
- C++ on Arduino, built with PlatformIO. Every version is pinned.

```
python3 tools/sim.py            # preview in the browser
tools/test_all.sh               # all tests
pio run -d firmware -t upload   # flash over USB
```

What you need for that, and how it all fits together, is in [AI.md](AI.md). It is written for humans too.

## Ideas to build next

None of this exists yet. Pick one:

- countdown to a date
- weather for the next days
- air quality or pollen
- moon phase
- public holidays
- football results
- stock or crypto prices
- your calendar, your 3D printer, your solar panels

## When it does not work

| You see | Try this |
|---|---|
| Display stays blank | Push all plugs on firmly. Then compare the eight wires with the table. VCC goes to 3V3. |
| Still blank | Look for the V2 label on the back of the display. This firmware does not drive the older panel. |
| “BUSY timeout” in the settings | Check the plugs first, then the purple wire. |
| Picture is upside down | The flex cable of the display belongs at the top of the hood. |
| No port when flashing | Hold BOOT (on the ESP32 board, inside the case), plug in the cable, let go. Or try another cable. |
| It does not join your WiFi | Only 2.4 GHz works. Check the password. |
| `retro-display.local` does not open | Use the IP address. The display shows it for 30 seconds after a start. |
| Everything is messed up | Hold BOOT (inside the case) for 10 seconds while it runs. That erases all settings. |

More in the [build guide](docs/retro-desk-display-build-guide.pdf) and in [AI.md](AI.md#11-when-it-does-not-work).

## License

- **Firmware, tools and everything not listed below:** [GPL-3.0](LICENSE), © 2026 xP0m1d0r
- **Case, build guide and pictures:** [CC BY-NC-SA 4.0](LICENSE-HARDWARE). Print it, change it, share it. Do not sell it. Credit: “Retro Desk Display by xP0m1d0r” with a link to this page.
- **Weather data:** [Open-Meteo.com](https://open-meteo.com/), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), rounded for the display. The free service is for **non-commercial use only**.
- Libraries and fonts: [THIRD_PARTY.md](THIRD_PARTY.md)

## Show us yours

Built one? Made a screen nobody asked for? Open an issue or a pull request and post a photo. Those are the best ones.

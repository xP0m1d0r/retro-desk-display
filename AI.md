# AI.md: read this before you change the code

This file is for AI coding tools and for the people who use them. It says what must not be changed, why the code
looks the way it does, and how to add your own things without breaking the device.

Short version: put new things into `firmware/src/screens/`, `firmware/src/sources/` and `firmware/src/core/`. Leave
`display/` and `net/` alone unless you have read the entries about them. Run `tools/test_all.sh` before you say "done".

Contents: [1 What this is](#1-what-this-is) · [2 Do NOT do this](#2-do-not-do-this) ·
[3 Why the code looks like this](#3-why-the-code-looks-like-this) · [4 Rules for your AI](#4-rules-for-your-ai) ·
[5 Hardware facts](#5-hardware-facts) · [6 Architecture](#6-architecture) · [7 Recipes](#7-recipes) ·
[8 Design for 1-bit ePaper](#8-design-for-1-bit-epaper) · [9 Build, simulate, test, flash](#9-build-simulate-test-flash) ·
[10 Definition of done](#10-definition-of-done) · [11 When it does not work](#11-when-it-does-not-work) ·
[12 Not verified](#12-not-verified)

## 1. What this is

The Retro Desk Display is a small desk gadget in a printed case: a 4.2 inch black and white ePaper display and an
ESP32-C3-Zero board. It shows a clock, the weather, or a message from your own network. You set it up in the browser,
there is no account and no cloud, and nothing to install on your phone. The goal of this firmware is a small and very stable base for your own
screens. Stability and readable code matter more than features.

## 2. Do NOT do this

Most of these places look like something to clean up. They are intentional.

**What "Status" means.** It tells how we know about the *problem*:

- `seen on real hardware`: it happened on this display and board
- `measured`: we have numbers from this display and board
- `tested in simulator`: a test on the computer shows it
- `precaution`: we have not seen it happen, but the risk is real

**The code in this repository is new. It passes all tests on a computer, but it has not run on a device yet.** So no
entry claims that this exact code was proven on hardware. See [12 Not verified](#12-not-verified).

### Display

### DON'T raise the SPI clock above 2 MHz
Looks like:   an easy speed-up, the chip supports more
What happens: possible results are a BUSY line that hangs and random pixels
Why:          2 MHz runs stable with this wiring. Higher clocks are not tested with it. It would not help anyway: sending a full picture takes 0.06 s, the panel itself then needs 0.4 to 2.6 s
Instead:      partial refresh is already there, and it is the only thing that makes updates faster
Code:         firmware/src/display/epd.h (SPI_HZ, the only place)
Status:       seen on real hardware (2 MHz runs stable), higher clocks not tested

### DON'T connect VCC to 5V
Looks like:   more power for the display, and the 5V pin is right next to GND
What happens: BUSY can come back with 5 V into GPIO5, and that can destroy the ESP32-C3
Why:          the display board shifts its signals to the level of VCC, and the pins of the ESP32-C3 only allow 3.3 V
Instead:      display VCC goes to the 3V3 pin of the board
Code:         firmware/src/pins.h
Status:       precaution

### DON'T switch the display driver class
Looks like:   GxEPD2_420 has the simpler name and is also for a 4.2 inch panel
What happens: no picture, and a BUSY timeout at every command
Why:          there are two panels that look almost the same. V1 has the controller UC8176, V2 has the SSD1683, and their BUSY signals are opposite. This project uses V2
Instead:      keep GxEPD2_420_GDEY042T81. Is your panel a V2? Look for the "V2" sticker on the back of the panel (the glass part, not the circuit board). "Rev 2.2" is printed on the board and says nothing about the panel
Code:         firmware/src/display/epd.cpp
Status:       seen on real hardware (the V2 panel works with this class), the V1 part is from the data sheets

### DON'T wait for BUSY without a limit
Looks like:   `while (digitalRead(BUSY)) {}` is what many examples do, and the "give up for 10 minutes" part looks like dead code
What happens: BUSY can stay stuck, for example when the line has no contact. Then the whole device hangs forever
Why:          the clock, the web page and the WiFi must keep running, and the display must come back by itself
Instead:      keep the order: timeout (10 s, in GxEPD2), start the panel again and try once more, then wait 10 minutes and try again. epd::show() returns false in the meantime
Code:         firmware/src/display/epd.cpp (show)
Status:       seen on real hardware

### DON'T check BUSY right after init
Looks like:   a good early test whether the display is there
What happens: a timeout is reported although the display is fine
Why:          init() only pulls the reset line. The first real command comes with the first picture, and before that BUSY means nothing
Instead:      check after a refresh, as stillBusy() does
Code:         firmware/src/display/epd.cpp (stillBusy)
Status:       seen on real hardware

### DON'T remove the inverted picture before a partial refresh
Looks like:   a bug: the opposite of the picture is written to the display, and later the right one again
What happens: shadows of old digits stay on the glass
Why:          in a partial refresh the panel only drives pixels that differ between its two memories, "new" (0x24) and "old" (0x26). With the opposite picture in 0x26 every pixel in the window differs, so every pixel is driven. Afterwards both memories get the real picture, otherwise the next refresh would drive the old window again
Instead:      keep all three writes in partialRefresh(), in this order. GxEPD2's own drawImage() does not do this
Code:         firmware/src/display/epd.cpp (partialRefresh)
Status:       seen on real hardware (the shadows), tested in simulator (the bytes that are sent)

### DON'T skip the regular full refresh
Looks like:   an ugly black and white flash every 50 minutes that could go away
What happens: faint shadows build up over the day
Why:          partial refreshes are gentle and never clean the glass completely
Instead:      a lower number is fine, a higher one is not. The first picture after the start is always a full refresh too, because nobody knows what the glass shows
Code:         firmware/src/display/epd.h (MAX_PARTIAL_REFRESHES)
Status:       seen on real hardware

### DON'T refresh every second
Looks like:   a clock should show seconds
What happens: constant flicker, 0.4 s of every second is spent on refreshing, and the panel wears out early
Why:          ePaper is made for rare changes. One refresh per minute is 525,600 per year already
Instead:      one picture per minute, plus one at once for a new message, new settings or a lost connection
Code:         firmware/src/main.cpp (updateDisplay)
Status:       precaution

### DON'T redraw because the WiFi signal changed
Looks like:   the WiFi symbol should always be current
What happens: the signal jumps all the time, so the display would flicker all the time
Why:          measured values swing by several dBm even when nothing moves
Instead:      the bars are averaged over 60 s, need a clear change before they move, and are drawn when the picture changes anyway. DrawKey leaves them out on purpose
Code:         firmware/src/core/logic.h (SignalBars, DrawKey), firmware/src/core/state.cpp (setNet)
Status:       seen on real hardware

### DON'T let the library set up SPI by itself
Looks like:   panel.init() calls SPI.begin() anyway, so ours is not needed
What happens: the library starts SPI on the default pins of the board and with its default of 4 MHz
Why:          SPI.begin(pins) and selectSPI() must come first, then the second begin() inside the library does nothing
Instead:      keep the order in epd::begin()
Code:         firmware/src/display/epd.cpp (begin)
Status:       tested in simulator

### DON'T turn the picture with panel commands
Looks like:   the picture memory holds everything upside down, that must be a mistake
What happens: with the turn removed, the picture is upside down in the case
Why:          the display is built in turned by 180 degrees, so its cable is at the top
Instead:      canvas.setRotation(2) in main.cpp is the only place that knows about it. Screens draw normally
Code:         firmware/src/main.cpp (setup)
Status:       seen on real hardware

### DON'T write pin numbers anywhere but pins.h
Looks like:   a quick digitalWrite(10, LOW)
What happens: two parts of the code disagree, or somebody uses GPIO12 to GPIO17 and the board does not start any more
Why:          those pins belong to the flash chip. The wiring in the guide, in the README and in pins.h must stay the same
Instead:      add a name to pins.h. A test compares pins.h with the tables
Code:         firmware/src/pins.h
Status:       precaution

### WiFi

### DON'T connect to the first access point
Looks like:   setScanMethod() and setSortMethod() are extra lines, WiFi.begin() works without them
What happens: in a house with several access points the device took the first one it heard: -86 to -91 dBm instead of -57 dBm
Why:          the default is a fast scan that stops at the first match
Instead:      scan all channels, sort by signal, and check the signal once more 20 s after connecting
Code:         firmware/src/net/wifi_task.cpp (join, moveIfBetter), firmware/src/core/logic.cpp (RoamCheck)
Status:       measured

### DON'T poll scanComplete()
Looks like:   the normal way to wait for a scan
What happens: it reports an error after 6 s although the scan is still running
Why:          while connected, a scan takes 7 to 8 s, and the library has a fixed limit of 6 s
Instead:      wait for the SCAN_DONE event with our own limit of 15 s, and call scanComplete() only after it
Code:         firmware/src/net/wifi_task.cpp (checkScan)
Status:       measured

### DON'T give up on the WiFi
Looks like:   after some failed tries the device could stop, or restart, or only open its setup WiFi
What happens: after a night without a router the device would stay offline until somebody unplugs it
Why:          routers restart, move and get new channels. Nobody wants to look after a clock
Instead:      try again every 30 s for as long as it takes. After 10 minutes open the setup WiFi in addition and keep trying. Never replace this with a restart
Code:         firmware/src/core/logic.cpp (WifiPlan)
Status:       tested in simulator

### Memory

### DON'T add Bluetooth
Looks like:   an easy way to set up the device from a phone
What happens: HTTPS fails, because there is no memory left
Why:          one TLS connection needs about 40 KB. Together with Bluetooth, 888 bytes were left
Instead:      setup works through the setup WiFi
Code:         firmware/src/net/wifi_task.cpp (openSetup)
Status:       measured

### DON'T open two HTTPS connections at once
Looks like:   two APIs could be asked at the same time to save time
What happens: twice 40 KB of memory, and connections fail at random
Why:          the board has about 200 KB left for everything
Instead:      add your API to SOURCES. The fetch task asks one after the other and closes each connection
Code:         firmware/src/net/fetch_task.cpp, firmware/src/sources/sources.cpp
Status:       measured (the 40 KB)

### DON'T accept answers of any size
Looks like:   the 6 KB limit in the fetcher is mean, some APIs send more
What happens: one big answer, or an error page, eats the memory and the device restarts
Why:          the server decides how much it sends, not you
Instead:      ask the API for less. Most have parameters for fields and days. If you must, raise the buffer in fetcher.h and look at "largest block" on the settings page afterwards
Code:         firmware/src/core/fetcher.h, firmware/src/core/http_get.cpp
Status:       tested in simulator

### DON'T use String in code that runs forever
Looks like:   the normal Arduino way, and shorter than snprintf
What happens: after days the free memory is in small pieces, and TLS does not find a big enough one
Why:          every String asks for memory and gives it back, always in different sizes
Instead:      fixed char buffers, snprintf and the helpers in core/text.h
Code:         firmware/src/core/fetcher.h, firmware/src/core/text.h
Status:       precaution

### DON'T restart on a schedule
Looks like:   a restart every night keeps the memory fresh
What happens: real problems stay hidden, and the time is unknown after every restart
Why:          a healthy device does not need it
Instead:      HeapWatch restarts only when the largest free block was under 20 KB for 10 minutes. The reason is saved and shown on the settings page
Code:         firmware/src/core/logic.cpp (HeapWatch), firmware/src/net/wifi_task.cpp (everySecond)
Status:       precaution

### Internet

### DON'T call setInsecure()
Looks like:   the quick fix when HTTPS fails, and it is in many examples
What happens: anybody in between can send wrong data, and nobody notices
Why:          without the check, HTTPS is only decoration
Instead:      find the reason: no internet, wrong host name, or a root certificate that is missing. The list in certs/ holds all roots that browsers trust. tools/check_certificates.py tells you if your API is covered
Code:         firmware/src/net/https.cpp
Status:       precaution

### DON'T shorten the certificate list
Looks like:   113 certificates for one weather service is a waste of 51 KB
What happens: one day the service changes its certificate company and the weather is gone on every device
Why:          updates come over USB, so nobody would get the fix in time. There are about 1.9 MB of free flash
Instead:      keep the whole list. tools/make_ca_bundle.py makes a new one
Code:         firmware/certs/x509_crt_bundle.bin, tools/make_ca_bundle.py
Status:       precaution

### DON'T ask an API more often
Looks like:   fresher data
What happens: the service answers "too many requests" or blocks you
Why:          Open-Meteo is free for everybody. Weather does not change by the minute
Instead:      every 30 minutes plus a random part. After an error the pause grows: 1, 2, 4, 8, 16, 30 minutes
Code:         firmware/src/core/logic.cpp (FetchTimer), firmware/src/sources/sources.cpp
Status:       precaution

### DON'T put API keys into the code
Looks like:   `const char* KEY = "..."`, it is only a small project
What happens: the key is on GitHub, in the .bin file and in every copy, and bots find it within minutes
Why:          git never forgets, even when you delete the line
Instead:      make it a setting, like web_password. See the recipe "An API with a key"
Code:         firmware/src/core/settings.cpp
Status:       precaution

### Time

### DON'T show a time before the first time sync
Looks like:   the chip still has some time after a restart, or the old picture still shows one
What happens: after a power cut the glass still showed the old picture with the old time, and everybody believed it
Why:          ePaper keeps its picture without power
Instead:      draw at once after the start, show "--:--" until a time server answered, and ask every 30 s until it does
Code:         firmware/src/net/time_sync.cpp, firmware/src/screens/clock.cpp
Status:       seen on real hardware

### DON'T use millis() for anything that lasts
Looks like:   the normal Arduino clock
What happens: it starts again at 0 after 49.7 days, and old data can suddenly look fresh
Why:          it has only 32 bits
Instead:      esp_timer_get_time() / 1000 as int64_t. The logic gets the time as a parameter, so tests can jump two years ahead
Code:         firmware/src/core/logic.h
Status:       tested in simulator

### Tasks and safety

### DON'T wait without a limit
Looks like:   `while (!ready) delay(100);` or a wait with portMAX_DELAY, or a library call with its default timeout
What happens: one part hangs and takes the device with it
Why:          everything outside can fail: router, server, display, phone
Instead:      every wait has an end. A short delay() at the end of a task loop is fine, that is how the tasks share the chip. Look up the default timeouts of a library: the one for the TLS handshake is two minutes
Code:         firmware/src/net/https.cpp, firmware/src/core/http_get.cpp
Status:       precaution

### DON'T share data between tasks without core/state.h
Looks like:   a global variable would be simpler than all this copying
What happens: a screen draws half of the old and half of the new text, about once a month
Why:          four tasks run at the same time and can be interrupted anywhere
Instead:      state::read() gives you a copy. state::changeData() changes it under a lock. Never wait for the network, the flash or the display inside of changeData()
Code:         firmware/src/core/state.h, firmware/src/core/state.cpp
Status:       tested in simulator (with a tool that finds data races)

### DON'T remove the watchdog or the safe mode
Looks like:   a lot of code for something that never happens
What happens: one bad screen restarts the device forever, and the settings page is never up long enough to fix it
Why:          you will write code that crashes. Everybody does
Instead:      keep them. 3 crashes in 5 minutes start the safe mode: the settings page works, the screens are off. The watchdog limit of 90 s is longer than the slowest real job
Code:         firmware/src/core/logic.cpp (CrashGuard), firmware/src/main.cpp
Status:       precaution

### DON'T let log output block
Looks like:   Serial.setTxTimeoutMs(0) is a strange line
What happens: without it every log line can wait for a computer that is not there, and the display gets slow
Why:          the serial port of this board is USB, and it only takes data when somebody listens
Instead:      keep the line. Lost log lines are fine
Code:         firmware/src/main.cpp (setup)
Status:       precaution

### DON'T take a restart from the serial monitor for a crash
Looks like:   the device crashes every time you want to look at the log
What happens: you search for a bug that does not exist
Why:          opening the serial port restarts this board
Instead:      look at "Last restart" and "Crashes" on the settings page. A real crash says "crash"
Code:         firmware/src/main.cpp (readRestartReason)
Status:       seen on real hardware

### Settings and web

### DON'T change settings before they are saved
Looks like:   set the new value first and write to flash later, that feels faster
What happens: the write fails, the device runs with one setting and starts next time with another
Why:          flash can be full or damaged
Instead:      storage::change() checks everything, saves, reads back, and only then uses the new settings. Damaged settings lead to factory settings, not to a hanging device
Code:         firmware/src/net/storage.cpp (change, load, begin)
Status:       tested in simulator

### DON'T write to flash often
Looks like:   the message should survive a power cut, so save it
What happens: a home automation that sends a message every minute wears out the flash
Why:          flash survives a limited number of writes
Instead:      messages live in memory only. Settings are written only when something really changed
Code:         firmware/src/net/web.cpp (postMessage), firmware/src/net/storage.cpp (save)
Status:       precaution

### DON'T send or log passwords
Looks like:   the settings page could show the WiFi password, that would be handy
What happens: everybody in your network can read it, and it ends up in logs that people paste into chats
Why:          the page has no encryption, and logs travel
Instead:      settings::toJson() hides secrets unless flash storage asks for them. A new secret goes into the `Secrets::Include` part
Code:         firmware/src/core/settings.cpp (toJson)
Status:       tested in simulator

### DON'T loosen the checks on web requests
Looks like:   Host, Origin and Content-Type checks are too much for a home gadget
What happens: any web page that you open could change the device, with your browser as its helper
Why:          the browser is inside your network, and a foreign page can send requests to local addresses. With a DNS trick it can even read the answers
Instead:      every route in web.cpp goes through handle(), which does all checks. Only add routes to the ROUTES list. Never send an Access-Control-Allow-Origin header
Code:         firmware/src/net/web.cpp (handle), firmware/src/core/web_guard.cpp
Status:       tested in simulator

### DON'T build HTML out of text from outside
Looks like:   `innerHTML = name` is shorter
What happens: a neighbour names his WiFi `<script>...` and runs code on your settings page
Why:          WiFi names, places and messages come from strangers
Instead:      the page uses textContent and value only. The device sends JSON, never HTML with values in it
Code:         firmware/web/index.html (add)
Status:       precaution

### Text

### DON'T draw text without measuring it
Looks like:   the text fits, I tried it with "Berlin"
What happens: a line with umlauts was 430 pixels wide on a 400 pixel display. Characters that the font does not have disappear
Why:          place names and messages can be anything
Instead:      Painter::text() measures, cuts with "..." and replaces missing characters. Use it, not the font library directly
Code:         firmware/src/screens/painter.cpp
Status:       seen on real hardware

### DON'T set a font without setFontMode(1)
Looks like:   setFontMode(1) after every setFont() is a repetition
What happens: every letter gets a white box, visible on black areas
Why:          setFont() in U8g2_for_Adafruit_GFX switches back to "with background" each time
Instead:      use Painter, it does both
Code:         firmware/src/screens/painter.cpp (select)
Status:       tested in simulator

### Building

### DON'T loosen or reorder the pinned versions
Looks like:   `^1.6.9` is modern, and the order of a list does not matter
What happens: with GxEPD2 first in the list, PlatformIO fetches the newest Adafruit GFX for it and installs a second copy next to the pinned one. Newer cores change the WiFi and TLS functions
Why:          GxEPD2 accepts any Adafruit GFX, so ours must be there first
Instead:      change one version at a time, run all tests, then try it on the device
Code:         firmware/platformio.ini
Status:       measured (the second copy)

### DON'T name your files like system files
Looks like:   qrcode.h or sync() are good names
What happens: errors in files that you never touched
Why:          the ESP32 core has its own qrcode.h, and sync() is a system function. Arduino.h also defines macros such as degrees, radians, min, max, round and abs
Instead:      use longer names, or put the code into a namespace
Code:         firmware/src/core/logic.h (an example for a namespace)
Status:       seen on real hardware (while building for it)

## 3. Why the code looks like this

### Four tasks and one state
What we chose:  the display task (main.cpp), the WiFi task, the fetch task and the web server each run on their own. They only meet in core/state.
The obvious alternative: everything in loop(), one after the other.
Why not:        a full refresh takes 2.6 s and a slow server up to 20 s. In one loop the web page would be dead during a refresh, and the clock would stand still during a request.
You may change it when: never merge them. You may add work to the fetch task by adding a source.

### Own time zone code instead of the C library
What we chose:  about 200 lines in core/clock_time.cpp that read the time zone rules.
The obvious alternative: setenv("TZ"), tzset() and localtime_r().
Why not:        those use one global setting for all tasks, and the library on the chip is another one than on your computer, so tests would prove nothing. Ours is the same code in both places. The test compares it with Python for all 490 zones and every clock change until 2032.
You may change it when: you find a wrong time. Then add the case to the test first.

### Our own small HTTP request instead of HTTPClient
What we chose:  about 100 lines in core/http_get.cpp. They send HTTP/1.0 and read until the server closes.
The obvious alternative: the HTTPClient library of the core.
Why not:        it uses String, has no limit for the whole request, and we could not run it against the fake server. HTTP/1.0 means that the server may not send the answer in chunks, so there is no code for that.
You may change it when: an API needs chunks, a redirect or POST. Then add the case to tools/fake_server.py as well.

### Certificate dates are checked by hand
What we chose:  datesAreFine() compares the dates of the server certificate with our clock.
The obvious alternative: trust that the TLS library does it.
Why not:        the ESP32 Arduino core is built without this check. The library checks the signature and the name, but not the dates. While the clock is not set, we skip the dates, so a missing time server does not also take away the weather. Signature and name are always checked.
You may change it when: a newer core checks the dates itself. Then connections fail until the time is known, so fetching must wait for time_sync::known().

### The browser searches the place, not the device
What we chose:  the settings page asks the place search of Open-Meteo directly.
The obvious alternative: a search route on the device.
Why not:        the device would need a second big HTTPS answer, while the browser can do it with three lines. The result goes through the same checks as every other setting.
You may change it when: the service stops allowing requests from browsers. tools/check_apis.sh notices that.

### Settings are stored as JSON text
What we chose:  one JSON text in flash, read and written by the same functions that serve the web page.
The obvious alternative: a struct written byte by byte, or one flash entry per setting.
Why not:        after an update a struct with a new field reads garbage. With JSON a new setting just gets its default, and you add it in one place.
You may change it when: the settings grow over 1.5 KB. Raise STORED_SIZE then, the flash area allows about 4 KB for one entry.

### A screen is a plain function
What we chose:  a table with function pointers in screens.cpp.
The obvious alternative: a base class with virtual methods.
Why not:        a screen has no memory of its own. It gets data and draws. That is why the simulator and the tests can call it a thousand times with different values.
You may change it when: you never need to. If a screen has to remember something, put that into core/model.h.

### The display task draws the whole picture each time
What we chose:  draw everything into memory, compare it with the last picture, send only the box that changed.
The obvious alternative: draw only the new digit.
Why not:        then every screen would need to know what was there before. Drawing takes a few milliseconds, the refresh takes 400, so there is nothing to win.
You may change it when: never needed so far.

### Empty screens are skipped
What we chose:  hasContent() lets the rotation jump over a weather screen without a place and a message screen without a message.
The obvious alternative: show every screen that is switched on.
Why not:        nobody wants to look at "No message" for five minutes.
You may change it when: you like.

### A flashed release erases the settings
What we chose:  the .bin for the browser is one file from address 0, and the settings area in it is empty.
The obvious alternative: several files, so the settings survive.
Why not:        one file works with every flash tool and always gives a clean start. `pio run -t upload` keeps the settings.
You may change it when: you want updates in the browser without a new setup. Then list the parts one by one in the manifest and leave out 0x9000 to 0xDFFF.

## 4. Rules for your AI

*Before you change or "clean up" code marked WHY, read the entry, tell the user what could break, and ask first.*

- Do not delete a `// WHY:` comment. If you move the code, move the comment with it.
- If somebody asks you to make the display faster or the code simpler, look at section 2 first. The refresh time comes from the panel, not from the code. Say so instead of removing the safety parts.
- Do not change a test to make it pass. If a test is wrong, explain why before you touch it.
- Add only what was asked for. No new library for a few lines of code.
- Never flash a device or open a serial port without asking. There may be other software on it.
- Everything that people see is in simple English.
- Be honest about what you tested. "It draws correctly in the simulator" is not "it works on the device".

## 5. Hardware facts

| Display | ESP32-C3-Zero | Wire color in our pictures |
|---|---|---|
| VCC | 3V3 | red |
| GND | GND | black |
| DIN | GPIO0 | blue |
| CLK | GPIO1 | yellow |
| CS | GPIO2 | orange |
| DC | GPIO3 | green |
| RST | GPIO4 | white |
| BUSY | GPIO5 | purple |

- **Connection:** solder an 8-pin header (2.54 mm) into the labelled row of holes on the display board and push jumper wires on. On the ESP32-C3-Zero solder the wires directly. If you prefer to solder both ends, that works as well. Push the plugs on firmly. If the display cuts out, check the plugs first.
- BUSY goes straight to GPIO5, without a resistor. Power comes from USB-C only.
- **Board:** Waveshare ESP32-C3-Zero. GPIO9 is the BOOT button (hold it for 10 s for a factory reset), GPIO10 is the RGB LED (switched off at the start), GPIO12 to GPIO17 belong to the flash.
- **Display:** Waveshare 4.2inch e-Paper Module, board Rev 2.2, panel V2, controller SSD1683, 400 x 300 pixels, black and white. It is built in turned by 180 degrees.
- **Measured times:** full refresh about 2.6 s, partial refresh about 0.4 s.
- **Memory:** 320 KB RAM. The firmware reserves about 79 KB, WiFi takes its share at run time, one HTTPS connection needs about 40 KB more. Two pictures of 15 KB each are always in memory.
- **Flash:** 4 MB. The program uses 1.2 MB of 3 MB. There is no second slot, because updates come over USB. Settings are in the area `nvs` (20 KB).

## 6. Architecture

```
firmware/src/
  main.cpp        start-up and the display task: decides the page, draws, shows
  pins.h          the wiring
  device_info.h   version and restart reason
  core/           pure logic, no hardware: compiles on your computer too
    model.h         the data that screens get
    state.*         the only meeting point of the tasks
    settings.*      all settings, their limits, to and from JSON
    logic.*         decisions: when to ask, when to join, which page, when to restart
    clock_time.*    time zones, dates, weeks        timezones*   list of zones
    fetcher.*       asks the sources in turn        http_get.*   one HTTP request
    web_guard.*     which web requests may pass     message.*    checks a message
    text.*          UTF-8 helpers
  screens/        one file per screen, plus painter.* (text and shapes)
  sources/        one file per web API: builds the request, reads the answer
  fonts/          big digits, made by tools/make_digits.py
  display/epd.*   the only code that talks to the panel
  net/            WiFi, web server, HTTPS, time sync, flash storage
firmware/web/index.html   the settings page
firmware/native/          simulator, tests, and stand-ins for the hardware
tools/                    all commands
```

`core/`, `screens/` and `sources/` must not include Arduino, WiFi or driver files. A test checks that.

**Who calls whom**

```
fetch task  -> core/fetcher -> sources/* -> state::changeData --+
web server  -> storage::change / message::set -> state ---------+--> core/state --> display task (main.cpp)
WiFi task   -> logic::WifiPlan -> state::setNet ----------------+        state::read -> pickPage -> drawPage -> epd::show
```

**Start:** LED off, read settings, start the WiFi task and the fetch task, draw the first picture. The time is "--:--" until
a time server answers. After connecting, the address is on the display for 30 s.

**WiFi gone:** the clock keeps running. The WiFi symbol turns into a cross at once. The device tries again every 30 s. After
10 minutes the setup WiFi opens too, and its page takes turns with the clock. When the WiFi is back, the setup WiFi closes.

**API gone:** the last values stay. After 90 minutes the screen says from when they are, after 6 hours it says "No data".
The pause between requests grows up to 30 minutes.

**Display does not answer:** see "DON'T wait for BUSY without a limit". Everything else keeps running, and the status on the
settings page says "BUSY timeout".

**Crash:** the device restarts. After 3 crashes in 5 minutes: safe mode. Restart from the settings page to leave it.

**Web API** (JSON, on port 80)

| Route | What it does |
|---|---|
| `GET /api/settings`, `POST /api/settings` | read and change settings. Send only what should change. |
| `GET /api/message`, `POST /api/message` | `{"text": "Hi"}`, up to 200 characters, empty text removes it |
| `GET /api/status` | version, signal, memory, last restart, state of the display |
| `GET /api/networks`, `POST /api/networks` | list of WiFi networks, start a new search |
| `GET /api/timezones` | all time zones |
| `POST /api/restart`, `POST /api/factory-reset` | send `{}` as the body |

Every POST needs the header `Content-Type: application/json`. With a password set, every request needs basic
authentication. The user name does not matter.

## 7. Recipes

### A new screen

Example: "Countdown". It needs three places, then it shows up in the simulator and on the settings page by itself.

1. Write `firmware/src/screens/countdown.cpp`:

   ```cpp
   // Countdown: days until a date.
   #include <stdio.h>

   #include "core/model.h"
   #include "screens/painter.h"
   #include "screens/screens.h"

   bool countdownHasContent(const ScreenData& d) { return d.timeKnown; }

   void drawCountdown(Painter& p, const ScreenData& d) {
       const int64_t today = clock_time::daysFromDate(d.now.year, d.now.month, d.now.day);
       const int days = static_cast<int>(clock_time::daysFromDate(d.now.year, 12, 31) - today);
       char line[16];
       snprintf(line, sizeof(line), "%d", days);
       p.digits(Painter::WIDTH / 2, 190, Digits::Large, line, Align::Center);
       p.text(Painter::WIDTH / 2, 250, Font::Title, "days left this year", Align::Center);
   }
   ```

2. Declare both functions in `screens/screens.h`.
3. Add a line at the **end** of the list in `screens/screens.cpp`:
   `{"countdown", "Countdown", countdownHasContent, drawCountdown, false},`

Then look at it: `python3 tools/sim.py draw countdown out.png`. The tests draw every screen in the list with nasty values
and check that it keeps the border and the WiFi corner free. They do not notice text that was cut with "...", so look at
pictures with your longest words. For a picture in `docs/img/`, add the screen to `PICTURES` in `tools/sim.py`. The name of a screen is stored in the settings, so do not
change it later. On a device that already has settings, the new screen is off until you switch it on in the browser.

If the screen has its own data, add that data to the test `testScreens` in `firmware/native/tests.cpp`, with the longest
and strangest values you can think of.

### A new setting

Example: a text called `motto`.

1. `core/settings.h`: add `char motto[41] = "";` to the struct. The value there is the default.
2. `core/settings.cpp`, in `applyFrom`: `r.text("motto", s.motto, sizeof(s.motto));`. Reader also has `flag` and
   `number` with limits. For your own rules call `r.fail("motto must ...")`. Never cut or fix a wrong value silently.
3. `core/settings.cpp`, in `toJson`: `out["motto"] = s.motto;`
4. `firmware/web/index.html`: an input with `id="motto"`, one line in `form()`, and the id in `showSettings()`.
5. `firmware/native/tests.cpp`, in `testSettings`: one good and at least one bad value.

Screens read it as `d.settings.motto`. Saving, loading and the "Save changes" button work without more code. For a date,
use text like `2027-12-24` and refuse days that do not exist: `sscanf` and `clock_time::daysFromDate` alone accept 30 February.

The rules also run on the stored settings at every start. One value that fails sends **all** settings back to the defaults,
the WiFi included. So a rule must never depend on today's date ("not in the past") and must not get stricter later.

### A new API without a key

1. Look at a real answer: `curl --http1.0 -i "https://..."`. It must fit into 6 KB together with its headers. Ask for
   fewer fields if it does not.
2. `python3 tools/check_certificates.py api.example.com` must say that the root is in the firmware.
3. `core/model.h`: a struct for the values with `bool valid` and `int64_t receivedUptimeMs`, and a member in `Data`.
4. `sources/example.h` and `.cpp`: `wanted`, `buildPath`, `accept`, `forget`. Copy the shape of `weather.cpp`. Check every
   value: is it there, is it a number, is it in a sensible range? `accept` returns false for anything strange.
5. `sources/sources.cpp`: add a line. Raise `SOURCE_COUNT` in `sources/source.h`.
6. Save a real answer in `tools/testdata/` and test the parser like `testWeather` does. Add the API to
   `tools/check_apis.sh`, with a line for its certificate if the host is new.
7. For pictures, let `firmware/native/sim.cpp` fill the new values from the JSON it gets, and pass them in `tools/sim.py`.
8. Name the source on the settings page and in `THIRD_PARTY.md`, if its license wants that. Update what the README and
   the settings page say about data that goes online.

The settings page only shows the result of the weather request. To see yours, add a field to `Diagnostics` in
`core/state.h`, fill it at the end of `Fetcher::step`, send it in `getStatus` in `net/web.cpp`, and show it in
`loadStatus()` in `web/index.html`.

Do not open a connection yourself. Pauses, limits, retries and "the settings changed meanwhile" are solved in
`core/fetcher.cpp`.

### An API with a key

Do the same as above. The key is a **setting**, never a line of code:

1. Add it like `web_password`: in `applyFrom` with `r.text(...)`, in `toJson` only inside the `Secrets::Include` part. For
   the page send only `out["example_key_set"] = s.exampleKey[0] != 0;`
2. On the settings page use an `<input type="password">` that starts empty.
3. `wanted` returns false while the key is empty.
4. Extend the test that looks for secrets in `testSettings`.
5. Never print the path of the request to the log when it contains the key.

### Another font

Text: choose a font that ends in `_te` (or `_tf` without Polish or Turkish letters) from the
[U8g2 list](https://github.com/olikraus/u8g2/wiki/fntlistall) and put it into the table at the top of
`screens/painter.cpp`. Check its license, it is different for every font, and add it to `THIRD_PARTY.md`.

Big digits: `python3 tools/make_digits.py YourFont.ttf 128 88 50`. The names `Digits128` and so on follow the heights. The
time "00:00" must stay narrower than 384 pixels, a test checks that.

### Another symbol

Draw it with circles, lines and rectangles as in `screens/weather_icons.cpp`. Lines of 5 or 6 pixels look right next to
the big digits. For a cloud, draw a bigger black shape and a smaller white one on top.

## 8. Design for 1-bit ePaper

- There is only black and white. No gray, no thin gray lines, no dithering, no pictures of photos.
- People look at it from two meters away. Main value: at least 88 px high. Second values: `Font::Title` (25 px capitals).
  `Font::Small` (14 px) is for labels only.
- One main thing per screen. Leave empty space.
- Keep 20 px (`Painter::MARGIN`) free on all sides. The case covers a little of the edge.
- Keep the top right corner free (x from 352, y up to 44). The WiFi symbol lives there.
- No animation, no seconds, no blinking.
- Lines at least 2 px thick.
- Big black areas are possible (`fillRect` and text in white), but they show shadows sooner.
- Digits all have the same width, so the picture does not jump when the time changes.

## 9. Build, simulate, test, flash

You need Python 3.9 or newer and [PlatformIO](https://docs.platformio.org/en/latest/core/installation/). The simulator and the
tests also need a C++ compiler (clang or g++), curl and openssl. On Windows use WSL for the tests.

PlatformIO is often not in the PATH. Then `pio` is `~/.platformio/penv/bin/pio` on macOS and Linux and
`%USERPROFILE%\.platformio\penv\Scripts\pio.exe` on Windows. The tools here find it by themselves.

| What | Command (in the main folder) | You should see |
|---|---|---|
| Preview in the browser | `python3 tools/sim.py` | `Simulator: http://localhost:8042` |
| One picture | `python3 tools/sim.py draw weather out.png` | `wrote out.png`, 400 x 300 |
| One picture with your values | `python3 tools/sim.py draw message out.png '{"message": "Hi", "settings": {"invert": true}}'` | the same |
| Pictures for the docs | `python3 tools/sim.py png` | four times `wrote docs/img/...` |
| All tests | `tools/test_all.sh` | `ALL TESTS PASSED` at the end |
| Tests without internet, without the ESP32 build | `tools/test_all.sh --offline --no-build` | the same, in about a minute |
| Build only | `pio run -d firmware` | `SUCCESS`, about 38 % flash |
| Flash over USB (keeps the settings) | `pio run -d firmware -t upload` | `Hash of data verified.` |
| Read the log | `pio device monitor -d firmware` | `Retro Desk Display 1.0.0, last restart: ...` |
| New release file | `python3 tools/make_release.py` | `wrote firmware/dist/...` |

`draw` takes these values: `utc` (seconds, `null` = clock not set), `wifi_bars` (0 to 4, `null` = no WiFi), `message`,
`weather_body` (text of an API answer), `weather_age_minutes`, `setup_open`, `join_failed`, and `settings` with the same
keys as the web API.

After you changed a screen, run `python3 tools/sim.py png`, because a test compares the pictures in `docs/img/` with the code.

**Browser flasher:** `docs/flash/` loads the file from `firmware/dist/`. That file does not change by itself: after a code
change raise `VERSION` in `device_info.h` and run `tools/make_release.py`, otherwise the page still installs the old firmware. For GitHub Pages choose "Deploy from a branch" and the
folder `/ (root)`, not `/docs`. The page is then at
`https://xP0m1d0r.github.io/retro-desk-display/docs/flash/`. Keep the empty file `.nojekyll`, otherwise GitHub tries to process the
Markdown files and stumbles over the `{{ }}` in the examples.

## 10. Definition of done

Go through this list before you say "done":

- [ ] `tools/test_all.sh` ends with `ALL TESTS PASSED`, and you did not weaken a test
- [ ] You looked at a picture of every screen you changed, also with the longest text, no data, no time and no WiFi
- [ ] The main value is readable from two meters, the border and the WiFi corner are free
- [ ] New settings have limits, a default, a field on the settings page and a test
- [ ] New API: every value is checked, broken answers are tested, the source is named
- [ ] No key, password or WiFi name in the code, in the tests or in the log
- [ ] No WHY comment is gone. If you made a new unusual decision, there is a new WHY comment and an entry here
- [ ] Flash is under 100 % and the firmware reserves less than about 100 KB of RAM
- [ ] You told the user what you did not test. Without a device that is at least: the real refresh, the WiFi and the run time

## 11. When it does not work

| What you see | Reason | What to do |
|---|---|---|
| Status says "BUSY timeout", the picture does not change | the BUSY line does not answer | Check the plugs first and push them on firmly. Then the wiring of BUSY (GPIO5), VCC (3V3) and GND. The device tries again every 10 minutes, a restart tries at once |
| Display stays white after flashing | a wire is wrong, or the panel is a V1 | compare all 8 wires with the table in section 5, then look for the "V2" sticker on the back of the panel |
| Picture is upside down | the display is built in the other way round | `canvas.setRotation(0)` in `main.cpp` |
| Shadows of old digits | normal after many partial refreshes, gone after the next full one | if they stay, compare `partialRefresh()` with the original |
| "--:--" for more than a minute | no answer from the time server | check the internet connection, or write `router` as time server |
| "No data" on the weather screen | see "Weather" in the status | "no connection": internet or DNS. "too many requests": wait. "answer not usable": the API changed, run `tools/check_apis.sh` |
| WiFi does not work | wrong password, or a network with 5 GHz only | the ESP32-C3 only knows 2.4 GHz. The setup WiFi opens after 10 minutes, or at once after a factory reset |
| `retro-display.local` is not found | some routers and phones block these names | use the IP address. It is on the display for 30 s after the start |
| Settings page says "403" | the address in the browser is not one of the allowed names | use `http://retro-display.local` or the IP address |
| Device restarts when you open the log | normal, see "DON'T take a restart from the serial monitor for a crash" | nothing |
| "Safe mode" on the display | 3 crashes in 5 minutes | go back to your last working version. The last thing you changed is the reason |
| Upload does not start | the board is not in flash mode | hold BOOT, plug in the USB cable, let go, upload again |
| Build says `No module named 'intelhex'` | the Python inside PlatformIO misses a package | macOS and Linux: `~/.platformio/penv/bin/python -m pip install intelhex`, Windows: `%USERPROFILE%\.platformio\penv\Scripts\python.exe -m pip install intelhex` |
| `pio: command not found` | it is not in the PATH | see section 9 |

**What to give your AI:** the text of `http://retro-display.local/api/status`, the log from `pio device monitor`, the output
of `tools/test_all.sh`, and what you changed last (`git diff`). Remove the names of WiFi networks from the log before you post
it in public. Passwords are not in it.

**When a crash prints addresses:** run `pio device monitor -d firmware -f esp32_exception_decoder`. It turns them into file
names and lines.

**Back to the original:** `git stash` puts your changes aside, `git checkout <tag or commit>` gets an older version. Or flash
the release file in the browser. Factory reset: hold the BOOT button for 10 seconds while the device is running.

## 12. Not verified

We did not test these things. Please tell us when you do.

- **This firmware on a real device.** The hardware facts above come from this display and board, the code is new.
- Refresh times, memory use and signal values with this code. The numbers in section 5 were measured before.
- Running for weeks, a real router failure, a real power cut, a real scan in a house with several access points
- The setup WiFi with different phones. Some do not open the setup page by themselves, then open `http://192.168.4.1`
- The browser flasher with a real board
- Higher SPI clocks
- V1 panels and displays from other makers
- Building on Windows and Linux. We built on macOS
- The simulator and the tests on Windows
- Countries that change their clock rules after December 2026. New rules need `tools/make_timezones.py` and an update

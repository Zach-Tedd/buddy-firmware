# Buddy firmware

Firmware for Buddy, the voice learning companion for Kenyan Junior School,
running on the DFRobot UNIHIKER K10. It talks to the Buddy backend
(`buddy-backend`); the messages between them are described in that repo's
`docs/device-protocol.md`.

Buddy is built on [xiaozhi-esp32](https://github.com/78/xiaozhi-esp32)
(MIT licence, see `LICENSE`), which provides the hardware drivers, audio,
Wi-Fi setup and over-the-air updates. The Buddy changes are in the commits
after the upstream history.

## Build variant

`buddy-k10`, in `main/boards/dfrobot/df-k10/config.json`:

- connects to the Buddy backend at
  `https://web-production-6c611.up.railway.app/buddy/ota/`;
- English interface (`en-US`);
- no wake word: press **A** once to start talking. Buddy keeps listening
  between answers until the conversation goes quiet.
- the Buddy screen (`CONFIG_BUDDY_SCREEN`, in
  `main/boards/dfrobot/df-k10/buddy_display.cc`). Every conversation follows
  the same beats: **Welcome** (who Buddy is, what it helps with, example
  questions), **Listening** (face and sound wave), **You asked** (the question
  shown back while Buddy thinks), **the answer** (topic, animation, the key idea
  in large letters and the sentence being spoken) and **what next** (the key
  idea stays while Buddy listens again). A label at the top-right edge, next to
  the side buttons, says what button A does on each screen. Fonts: Lexend and
  Bricolage Grotesque (SIL Open Font License, see
  `main/boards/dfrobot/df-k10/BUDDY_FONTS_LICENSE.md`).
- asks the server for Buddy screen messages (`buddy_protocol: 2`), which
  carry the learner's name, the subject, the answer's topic, key idea and
  animation (`mixture`, `fraction_parts`).

## Building

Needs ESP-IDF `release/v6.1` (see `README.md`).

```bash
. $IDF_PATH/export.sh
python scripts/build.py dfrobot/df-k10 --name buddy-k10 --language en-US --wake-word disabled
```

The file to flash is `build/merged-binary.bin`.

## Flashing (Windows)

1. Connect the K10 by USB-C and find its port in Device Manager → Ports
   (for example `COM5`).
2. In a terminal with Python:

   ```powershell
   pip install esptool
   python -m esptool --chip esp32s3 -p COM5 -b 460800 write-flash 0x0 buddy-k10.bin
   ```

3. The device restarts. The first time, it opens a Wi-Fi hotspot: connect a
   phone to it and enter the school's Wi-Fi name and password.

To go back to the DFRobot firmware, flash its file the same way.

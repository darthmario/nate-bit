# Roadmap

Where the project stands as of 2026-12-26. Update this page when something changes.

## Working now

| Part | Where | Tested how |
| --- | --- | --- |
| Nate-bit BASIC | [Desktop prototype](basic-prototype.md) | Automatic tests on Linux and macOS |
| Emulator with graphics, sound and controllers | [Desktop prototype](basic-prototype.md) | Automatic tests |
| BASIC on a Pico 2 W, typing over USB | [BASIC on a Pico 2](pico2.md) | On a real board, 29 December 2026 |

## Written, waiting for real hardware

| Part | Where | Tested how |
| --- | --- | --- |
| HDMI from the main chip | [BASIC on a Pico 2](pico2.md) | It builds |
| Video and sound chip | [BASIC on a Pico 2](pico2.md) | The link's packet code is tested on a computer |
| SD card | [BASIC on a Pico 2](pico2.md) | File code tested against a pretend card |
| Keyboard firmware and program lights | [BASIC on a Pico 2](pico2.md) | Tested against a pretend keyboard |

[First power-on](first-power-on.md) is the checklist for testing these.

## Designed, not made

| Part | Where | Before making it |
| --- | --- | --- |
| Case | [Case](../hardware/case/README.md) | Print a small test of a switch opening, a screw insert and a seam. That test piece still needs designing |
| Keyboard board and plate | [Keyboard](../hardware/keyboard/README.md) | Check the case fit, and order the minimum quantity first |
| Keycaps | [Keycaps](../hardware/keycaps/README.md) | Check every legend and compare colour samples |
| Parts storage | [Parts storage](../hardware/parts-storage/README.md) | Print the fit test first |

## Not started

**Hardware**

- Main circuit board, with both chips, HDMI, sound, SD card, optional extra memory (PSRAM), the keyboard connector
  and wireless. [Wi-Fi](wifi.md) lists what wireless needs
- Controller ports, built in, and USB ports for gamepads and keyboards. [Custom controller](controller.md) has
  proposed wiring for the built-in ports
- Speaker, headphone jack and the case's back panel openings

**BASIC**

- Your own sprite pictures. Today there are five built in, and BASIC can't load more
- Tiles and scrolling
- The full-screen editor (`EDIT`), `RENUM` and `CONT`
- Reading and writing data files, for things like high scores
- Mouse input, ready-made instruments and songs loaded from files
- Commodore 64 and Apple II modes, as a stretch goal

**The system**

- Start-up screen: a picture menu of games, or READY, chosen in Settings
- Safe updates that keep the previous firmware as a backup
- A graphical desktop. See the look agreed so far in [Decisions](decisions.md)

**Wi-Fi**

After the picture and sound work. [Wi-Fi](wifi.md) has the details. The Pico 2 W has the
hardware for it, but the firmware doesn't use it yet:

- Join a home network and set the clock
- Load games over Wi-Fi
- Work with Home Assistant, so programs can use lights and sensors at home
- Filtered internet access, through a proxy server at home
- Bluetooth keyboards and controllers, later

## Someday

Ideas that are written down but parked. The general computer comes first.

- A custom Intellivision-style controller with a touchscreen for overlays. [Custom controller](controller.md) has the design so far,
  the scope and the open questions. Its direction is chosen: 9-pin for Intellivision mode, USB for overlays

## The original plan

Other notes mention step numbers. These are the steps:

1. Desktop prototype of BASIC: done
2. Desktop emulator: done
3. Main chip on a Pico 2: BASIC runs on a real board over USB. HDMI not tried yet
4. Video chip on a second Pico 2: written, not tried on hardware. Tiles are not started
5. Sound: music, effects and DAC output written, not tried on hardware. Recorded samples are not started
6. Storage and start-up: SD card and `ROM:` drive written. The menu and safe updates are not started
7. Graphical desktop: not started

Back to [Nate-bit notes](home.md)

# First power-on

A checklist for the first test on real hardware. Each step adds one thing, so when something fails you know where to look.
Wiring tables, flashing and card formatting are in [BASIC on a Pico 2](pico2.md). A one-page pin list is in
[Pins](pins.md).

> [!NOTE]
> Steps 1 and 2 have passed on a real board. Nobody has done the rest yet. If a step is wrong or missing, fix this page.

Turn the power off before you change any wires.

## 1. One Pico 2, USB only

- [x] Flash `natebit.uf2`
- [x] Open a serial terminal to the Pico ([how, on Windows, Mac and Linux](pico2.md#opening-a-serial-terminal)): it greets
      you with `READY.`
- [x] Type `PRINT 2 + 2` and get 4
- [x] Type `DIR` and see `catch`, `guess` and `hello` on `ROM:`
- [x] Type `RUN "guess"` and play a round

This needs no screen, card or wiring. If it works, BASIC works. It passed on a Pico 2 W on 29 December 2026.

## 2. Add the SD card

- [x] Format the card as FAT32
- [x] Wire the card breakout to the main chip
- [x] Type `10 PRINT "HELLO"`, then `SAVE "test"`
- [x] Type `NEW`, then `LOAD "test"`, then `RUN`
- [x] Unplug the Pico, plug it back in, open the terminal again and `LOAD "test"` again
- [ ] Put the card in a computer and open `test.bas`

If you get "There's no SD card in the slot.", check the four signal wires, the power and that the wires are short.
A blue module with its own 5 V regulator needs its VCC on VBUS (pin 40), not 3V3: that was the cause on the first try.

This passed on a Pico 2 W on 29 December 2026, except for reading the card on a computer, which nobody has checked yet.

## 3. Add the screen

With one board, the HDMI connector goes on the main chip.

- [ ] Fit the HDMI connector and plug in a monitor or TV that takes 640 x 480 at 60 Hz
- [ ] See the blue READY screen
- [ ] Type `RUN "hello"`: a cat, a dog, a star and a sun
- [ ] Type `RUN "catch"`: the star should fall smoothly

There's no joystick over USB serial, so you can watch `catch` but not steer it until the keyboard is connected.

## 4. Add the video chip

No screen yet? Skip step 3 and the lines here about HDMI. The sound works without a screen, and the video chip's serial
port says every five seconds how many packets came in and how fast the picture runs, which should be 60.0 Hz.

- [ ] Flash `natebit-video.uf2` on the second Pico 2
- [ ] Move the HDMI connector to it and power it alone: it should say it's waiting for the main chip
- [ ] Turn off, wire the two boards together and power both
- [ ] See the READY screen, now drawn by the video chip
- [ ] Check both serial ports: the main chip says it found the video chip, and the video chip counts no bad packets

## 5. Add sound

- [ ] Wire the DAC to the video chip and plug in headphones or a speaker with its own amplifier
- [ ] Turn the volume down, then type `BEEP`
- [ ] Type `PLAY SOUND COIN`
- [ ] Type `PLAY "T120 O4 L8 C D E F G"`

## 6. Add the keyboard

The keyboard board has to be ordered and soldered first. See [Keyboard](../hardware/keyboard/README.md).

- [ ] Test the board on its own before fitting switches, as its build steps say
- [ ] Connect it to the main chip with **3.3 V**
- [ ] Type on it at READY
- [ ] Type `LIGHTS 170`: every other program light comes on
- [ ] Type `RUN "catch"` and steer with the arrow keys

## Write down what you find

When a step passes on real hardware, change its status in the [roadmap](roadmap.md) and take the "not tried" note out of
[BASIC on a Pico 2](pico2.md).

Back to [Nate-bit notes](home.md)

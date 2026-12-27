# Custom controller

Ideas for a custom Intellivision-style controller that would work with the Nate-bit computer and with older machines.
Written 2026-12-26. Updated 2026-12-27 with exact port wiring and a [draft of the USB messages](controller-messages.md).

The controller has its own repository, [IntvPro](https://github.com/darthmario/IntvPro).

> [!NOTE]
> **Parked on 2026-12-27.** This is a someday idea. The general computer comes first. The [scope](#scope-if-this-is-picked-up-again)
> says what the work would involve.

> [!IMPORTANT]
> Nothing here is built or tested. The one thing decided is the direction: the 9-pin plug for Intellivision mode, and USB for a
> two-way Nate-bit mode. The controller is being designed separately, and the computer's main board,
> where the controller ports go, hasn't been designed yet. Everything under **Proposal** is a suggestion to argue with.
> The [open questions](#open-questions) are at the end.

## If you're new to the project

The Nate-bit is a homebrew home computer with BASIC built in, made for games and music. Its main chip is an RP2350
(the chip on a Raspberry Pi Pico 2), and all its signals are 3.3 V. The case has room for one 9-pin DE-9 controller port on
each side. There is no controller port code yet. [How it works](how-it-works.md) has the overview.

## What we know about the controller

- It's a custom design in the style of an Intellivision controller: a direction disc, a 12-key keypad and side buttons.
- It uses a standard 9-pin controller port.
- A setting on the controller picks which machine it's plugged into, because machines use the pins differently.
- It has its own battery, so it doesn't need power from the computer.
- It has a touchscreen display for Intellivision overlays, the cards that show what each keypad key does in a game.
- Its chip is a Raspberry Pi Pico (RP2040), which runs at 3.3 V. The current design leaves one pin spare.
- The screen is a 3.5-inch ILI9488, 480x320, that senses one touch at a time. The keypad is drawn on it.
- Overlay pictures are kept on a microSD card inside the controller.
- Each of the port's eight signal wires goes through its own **optocoupler**, a part that passes a signal by light. The
  controller's electronics never touch the port.

This is the design so far. The electronics haven't been tested yet.

## How the older machines use the port

Both kinds of controller are only switches. The computer holds each signal wire high, and pressing something connects
wires to ground.

| Pin | Intellivision II | Atari joystick |
| --- | --- | --- |
| 1 | Left | Up |
| 2 | Up | Down |
| 3 | Right | Left |
| 4 | Down | Right |
| 5 | **Ground** | Not used by a joystick |
| 6 | Keypad and side buttons | Fire |
| 7 | Keypad and side buttons | +5 V from the computer |
| 8 | Keypad and side buttons | **Ground** |
| 9 | In-between disc directions | Not used by a joystick |

### Intellivision signals

Each entry lists the pins connected to pin 5 while that thing is pressed.

| Disc, clockwise from up | Pins | Disc | Pins |
| --- | --- | --- | --- |
| 1 (up) | 2 | 9 (down) | 4 |
| 2 | 2, 9 | 10 | 4, 9 |
| 3 | 2, 3, 9 | 11 | 1, 4, 9 |
| 4 | 2, 3 | 12 | 1, 4 |
| 5 (right) | 3 | 13 (left) | 1 |
| 6 | 3, 9 | 14 | 1, 9 |
| 7 | 3, 4, 9 | 15 | 1, 2, 9 |
| 8 | 3, 4 | 16 | 1, 2 |

| Keypad row | Left key | Middle key | Right key |
| --- | --- | --- | --- |
| Top | 1: pins 4, 6 | 2: pins 4, 7 | 3: pins 4, 8 |
| Second | 4: pins 3, 6 | 5: pins 3, 7 | 6: pins 3, 8 |
| Third | 7: pins 2, 6 | 8: pins 2, 7 | 9: pins 2, 8 |
| Bottom | Clear: pins 1, 6 | 0: pins 1, 7 | Enter: pins 1, 8 |

The side buttons have three different signals: pins 6 and 8, pins 7 and 8, or pins 6 and 7.

Because these share pins, the disc and one side button can be read together, but a keypad key can't be read reliably
at the same time as either of them.

The tables come from [Jay Tilton's signal chart](https://arcarc.xmission.com/Web%20Archives/Deathskull%20(May-2006)/games/tech/intvcont.html).
The [ConsoleMods pinout](https://consolemods.org/wiki/Intellivision:Connector_Pinouts) agrees on the ground pin. Nobody on
this project has measured a real controller yet. The original 1979 Intellivision has its controllers wired in, so this is about the
Intellivision II style of plug.

## Proposal: what the controller should do electrically

These apply to every machine it plugs into.

- **Only pull signal wires low. Never drive them high.** Use transistors or open-drain outputs. Two chips can then never
  fight over a wire.
- **Expect 5 V on the wires.** Older machines hold them at 5 V, so a 3.3 V chip needs protection on any pin it connects.
- **Carry the computer's ground through the cable**, even with a battery. Without it the signals mean nothing. In this
  controller, that ground goes only to the output side of the optocouplers. It must **not** be joined to the Pico's ground,
  because that would undo the isolation.
- **Use a different cable for each kind of machine.** Ground is pin 5 on the Intellivision and pin 8 on Atari-style ports, and
  software can't easily move it. The Nate-bit's port can use the Intellivision cable.
- **Leave pin 7 unconnected in an Atari-style cable.** Those ports put +5 V on it, and the controller could short it to ground.

The controller's optocouplers already do the first two: they can only pull a wire low, and they keep 5 V away from the Pico.

## Proposal: the Nate-bit's ports

One port could accept three things: this controller in Intellivision mode, a plain Atari joystick and an original
Intellivision II controller.

The catch is that Atari-style sticks that draw power from the port, such as some rapid-fire ones, won't work.

### Wiring for each port

| Pin | Connects to |
| --- | --- |
| 1, 2, 3, 4, 6, 7, 9 | An input, held at 3.3 V by a 10k resistor, through a 220 ohm resistor |
| 5 | Ground |
| 8 | An input like the others, plus a transistor that can ground it |

- **No pin carries power.** Intellivision keys 2, 5, 8 and 0 and two of the side-button signals would short pin 7 to ground.
- **The computer's connector has pins** and the cable's has holes, as on the older machines. Check this against a real
  Intellivision II before buying connectors.
- The 220 ohm resistors limit the current if someone plugs in the wrong thing. They also go between pin 8 and its transistor.

### Reading the ports

Two ports make 16 inputs. Two 74HC165 chips in a chain can read them all. The keyboard already uses that kind of chip, and
these can share its clock and latch wires.

| Main chip | Goes to |
| --- | --- |
| GP20 (shared with the keyboard) | Clock on both 74HC165 chips |
| GP22 (shared with the keyboard) | Load on both 74HC165 chips |
| GP6 | Data from the second 74HC165 |
| GP7 | The "Atari check": a 4.7k resistor to the base of each of two 2N3904 transistors, one for each port's pin 8 |

The ports need their own data wire because the keyboard always drives GP26. This replaces the earlier idea of an input chip on
GP6 and GP7 with pin 9 going straight to the main chip. It leaves GP0, GP27 and GP28 free.

The two ports must have separate transistors. Sharing one would join their pin 8 wires.

### Telling the controllers apart

Read each port three times: with the Atari check off, on, then off again.

| Low with the check off | Low with the check on | It means |
| --- | --- | --- |
| Nothing, both times | Only pin 8 | Nothing pressed |
| Nothing, both times | Pin 8 and others | Atari joystick. Ignore pin 8 and use the Atari column above |
| Something | Anything | Intellivision signals. Use the check-off reading |

The third reading matters. If an Intellivision direction is pressed between the first two, it would look like an Atari
joystick for a moment. Only believe a result that comes out the same several times in a row.

For Intellivision signals, look at pins 6, 7 and 8:

- **None low:** pins 1, 2, 3, 4 and 9 give the disc direction.
- **Two low:** a side button, and the other pins give the disc direction.
- **One low**, with exactly one of pins 1 to 4 and not pin 9: a keypad key.
- **Anything else:** several things pressed at once. Keep the last good answer.

### What BASIC sees

For Intellivision signals, pins 2, 4, 1 and 3 are up, down, left and right for `JOY`, so each of its eight directions covers two disc positions. Any side
button is fire. USB should give the same results, so games can't tell the difference.

## Chosen direction: a Nate-bit mode over USB

Chosen on 2026-12-27. The details below are still proposals.

In this mode the controller stops imitating switches and talks to the computer in messages.

- The disc, a keypad key and the side buttons can be used at once.
- Information goes **both ways**, which the touchscreen needs.
- It works with a Mac or PC too, so the controller can be tested before the Nate-bit can use it. The emulator could support it.
- The controller can run from USB power while it's plugged in.

[Controller USB messages](controller-messages.md) has the draft format. The controller should switch to this mode when the computer
says HELLO, not just because a cable is plugged in, so charging or programming it doesn't change anything.

**On the computer.** The main chip's own USB port is used for typing and loading firmware. So there are two choices:

| Choice | Good | Bad |
| --- | --- | --- |
| A second USB port on GP27 and GP28, using [Pico-PIO-USB](https://github.com/sekigon-gonnoc/Pico-PIO-USB) | The first port keeps working as it does now | Uses two free pins and some of the chip's time. Not tried alongside BASIC and HDMI |
| Turn the chip's own port into the controller port | Uses no pins | Typing and loading firmware over USB need another way |

The first looks better to start with. Either way, more than one socket needs a USB hub chip on the main board.

**On the controller:**

- The shell needs an opening for the Pico's USB port. Its only opening now is for charging.
- USB joins the controller's ground to the computer's. The 9-pin side stays isolated, but don't plug it into a second machine
  at the same time until someone has checked that.
- USB also brings 5 V into a controller that has its own battery. The design has a diode meant to keep that away from the
  battery, but it hasn't been tested. Check it before plugging in USB with the battery connected.

**Why not messages on pin 9?** That was the first idea. The controller's optocouplers only send outwards, so it couldn't hear the
computer, and they're probably too slow. Nobody has measured them.

## The touchscreen: what the computer could do with it

From easiest to hardest:

| Idea | What the computer sends | Good for |
| --- | --- | --- |
| 1. Pick a stored overlay | A name, such as `catch` | Pictures already saved on the controller |
| 2. Describe an overlay | A label, colour and maybe a small icon for each key | Any BASIC game, with no image files |
| 3. Send a whole picture | The full image | Custom artwork kept with the game |
| 4. Use it as a second screen | Updates while the game runs | Maps, inventories, scores, drawing with a finger |

Whole pictures are the slow part. These are for the controller's 480x320 screen, using the draft USB messages at their fastest,
64,000 bytes a second:

| Sent | Size | Time |
| --- | --- | --- |
| 12 text labels with colours | 13 messages | about 0.1 s, waiting for each answer |
| 12 icons, 32x32, 256 colours | 12 KB | 0.2 s |
| Full picture, 16-bit colour | 307 KB | 4.8 s |

These are calculated, not measured.

**Suggested start:** ideas 1 and 2, which the draft messages cover, apart from icons. They're quick to send, and a game could change its labels while running. A picture sent once at
the start of a game could come later. Button presses must still get through while a picture is being sent.

Games should stay playable without this controller. The emulator and keyboard could offer the same 12 keys.

### How it might look in BASIC

Today `JOY(1)` gives the direction and fire, and `BUTTON(1)` gives fire. The disc and side buttons would feed those, so
existing games would work unchanged. The keypad, all 16 directions and the overlay need new keywords. This is only a sketch, and
**none of these words exist**:

```basic
OVERLAY "catch"
KEYLABEL 1, "JUMP", 2 : REM 2 is red
IF KEYPAD(1) = 1 THEN PRINT "JUMP!"
D = DISC(1)
```

## Open questions

Some of these now have answers. The numbers haven't changed.

**About the controller**

| Question | Answer so far |
| --- | --- |
| 1. Which chip does it use, and at what voltage? | Raspberry Pi Pico (RP2040), 3.3 V |
| 2. What is the screen, and can it sense more than one touch? | 3.5-inch ILI9488, 480x320, one touch at a time |
| 3. Is the keypad drawn on the touchscreen, or are there real keys? | Drawn on the touchscreen |
| 4. Does it show overlay pictures, hold printed overlays, or both? | Pictures only |
| 5. Where are overlay pictures stored, and how do they get there? | On a microSD card. **Open:** the file format, and whether the computer can add to it |
| 6. Does the disc sense all 16 directions? | It's meant to, using an analog stick. Not tested |
| 7. How many side buttons are there? | Three separate signals, like the original |
| 8. Which machines should it support? | Intellivision II first, then perhaps the Atari-style family. Each pinout needs checking |
| 9. Is it always wired? | Yes for now. A Pico W could make wireless possible later |
| 10. How is the battery charged and protected? | A TP4056 lithium charging board with its own USB socket. **Open:** nobody qualified has checked it, which matters more if a young child will use it |

**About the connection**

11. Do we want the Nate-bit mode at all? **Yes**, chosen 2026-12-27.
12. Is USB the right connection for it? **Yes**, chosen 2026-12-27. The 9-pin plug stays for Intellivision mode.
13. Is it right for the controller to switch modes when the computer says HELLO?
14. Is it fine that Atari-style sticks needing port power won't work?

**About overlays on the computer**

15. Which of the four touchscreen ideas are worth doing, and which comes first?
16. Should an overlay be a file next to the game, or part of the BASIC program?
17. What happens to the overlay when a game ends or the controller is unplugged?
18. Can two controllers show different overlays?
19. What should the BASIC keywords be called?

20. Which USB choice should the computer use: a second port, or the chip's own?

The [scope](#scope-if-this-is-picked-up-again) says which of these matter first.

## Scope, if this is picked up again

**Already decided:** the 9-pin plug for Intellivision mode, and USB for the two-way Nate-bit mode.

**Decide before starting:** question 14 before step 2, question 13 before step 3, questions 15 to 19 before step 5, and question 20 before
step 6.

| Step | What it involves | Needs |
| --- | --- | --- |
| 1. Ports on a breadboard | Wire one port, write the code that reads it, and connect it to `JOY` and `BUTTON` | A Pico 2, the port parts, an Atari joystick or jumper wires |
| 2. Ports on the main board | Add both ports to the board design | Step 1 working, question 14, and the main board design started |
| 3. Controller over USB | The controller's own firmware sends report 1 and answers HELLO, tested on a Mac or PC | Question 13, the controller working in Intellivision mode, and an opening for its USB port |
| 4. Emulator support | The emulator reads the controller and sends it labels | Step 3 |
| 5. BASIC keywords | Choose and add words for the keypad, 16 directions and overlays | Step 4, to try them out, and questions 15 to 19 |
| 6. USB on the Nate-bit | Get a USB port for controllers working while BASIC runs | A choice for question 20 |

Steps 1 and 2 are useful without the custom controller, because they give the computer working joystick ports. Step 6 also helps with
ordinary USB gamepads and keyboards. It's the least certain step.

**Not included:** whole pictures, using the touchscreen as a second screen, and wireless.

## What to test first

1. **Port wiring:** build one port on a breadboard with a Pico 2. Try the controller's optocoupler board or jumper wires before
   a real controller.
2. **USB messages:** plug the controller's Pico into a computer and check report 1, then HELLO and LABEL. No battery connected yet.
3. **USB on the Nate-bit:** try Pico-PIO-USB while BASIC is running.

## See also

[Controller USB messages](controller-messages.md) · [Pins](pins.md) · [Roadmap](roadmap.md) · [How it works](how-it-works.md) · [BASIC reference](basic-reference.md) ·
[Nate-bit notes](home.md)

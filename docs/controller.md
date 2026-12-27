# Custom controller

Ideas for a custom Intellivision-style controller that would work with the Nate-bit computer and with older machines.
Written 2026-12-26. Updated the same day with answers from the controller's own design notes.

> [!IMPORTANT]
> Nothing here is built, tested or decided. The controller is being designed separately, and the computer's main board,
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

One port could accept three things: this controller, a plain Atari joystick and an original Intellivision II controller.

- Pin 5 is ground. Pin 7 carries **no power**, because Intellivision keys 2, 5, 8 and 0 and two of the side-button signals
  would short it to ground.
- The other eight pins are inputs held at 3.3 V.
- The computer grounds pin 8 for a moment to look for an Atari joystick, then releases it to look for an Intellivision
  controller.

The catch is that Atari-style sticks that draw power from the port, such as some rapid-fire ones, won't work.

The main chip has five free pins: GP0, GP6, GP7, GP27 and GP28. Two ports need 16 wires, so most would go through a small
input chip on GP6 and GP7, with pin 9 of each port going straight to GP27 and GP28. [Pins](pins.md) has the full list.

## Proposal: a Nate-bit mode

In this mode the controller stops imitating switches and talks to the computer in messages.

- The disc, all 12 keys and the side buttons can be used at once.
- Information can go **both ways**. The touchscreen needs that.

The controller would send the disc direction (0 for none, or 1 to 16), the keypad keys, the side buttons, any touches and
maybe the battery level. The computer would send anything about the overlay.

### Suggested: use USB

Use the 9-pin port for Intellivision mode, and a USB cable for Nate-bit mode. The controller's Pico already has USB, and
[USB ports for gamepads](roadmap.md) are already planned for the computer.

- It goes both ways and is much faster than a serial wire.
- The controller could also show up as an ordinary gamepad, so simple games need nothing special.
- It uses none of the main chip's few free pins.

What it needs:

- The Nate-bit has to act as a USB host. That isn't built yet.
- The controller's shell needs an opening for the Pico's USB port. Its only opening now is for charging.
- USB joins the controller's ground to the computer's. The 9-pin side stays isolated, but don't plug it into a second machine
  at the same time until someone has checked that.
- USB also brings 5 V into a controller that has its own battery. The design has a diode meant to keep that away from the
  battery, but it hasn't been tested. Check it before plugging in USB with the battery connected.

### Earlier idea: messages on pin 9

The first version of this note put the messages on pin 9, at 115,200 bits a second, with asking and answering sharing the wire.
It doesn't suit the controller as designed:

- **It can't hear the computer.** All eight optocouplers send outwards only. Listening would need another isolated part, and
  probably power from the port.
- **It's probably too fast.** Each bit lasts about 9 microseconds, and the controller's optocouplers (LTV-847) are a slow
  type. Nobody has measured them.

## The touchscreen: what the computer could do with it

From easiest to hardest:

| Idea | What the computer sends | Good for |
| --- | --- | --- |
| 1. Pick a stored overlay | A name, such as `catch` | Pictures already saved on the controller |
| 2. Describe an overlay | A label, colour and maybe a small icon for each key | Any BASIC game, with no image files |
| 3. Send a whole picture | The full image | Custom artwork kept with the game |
| 4. Use it as a second screen | Updates while the game runs | Maps, inventories, scores, drawing with a finger |

Whole pictures are slow over a serial wire, which is one more reason to use USB. As an example, for a 320x240 screen in 16-bit colour:

| Sent | Size | At 115,200 bits/s | At 1,000,000 bits/s |
| --- | --- | --- | --- |
| 12 text labels with colours | about 200 bytes | 0.02 s | 0.002 s |
| 12 icons, 32x32, 256 colours | 12 KB | 1.1 s | 0.12 s |
| Full picture | 154 KB | 13 s | 1.5 s |

The controller's screen is bigger. A full 480x320 picture is about 307 KB, which takes about 27 s or 3 s at those speeds.

These leave out message overhead, and nobody has checked that 1,000,000 bits a second works over a real controller cable.

**Suggested start:** ideas 1 and 2. They're quick to send, and a game could change its labels while running. A picture sent once at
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

11. Do we want the Nate-bit mode at all?
12. Is USB the right connection for it? This note now suggests yes.
13. Should the controller switch modes by itself when USB is plugged in, or only from its own menu?
14. Is it fine that Atari-style sticks needing port power won't work?

**About overlays on the computer**

15. Which of the four touchscreen ideas are worth doing, and which comes first?
16. Should an overlay be a file next to the game, or part of the BASIC program?
17. What happens to the overlay when a game ends or the controller is unplugged?
18. Can two controllers show different overlays?
19. What should the BASIC keywords be called?

Questions 11 and 12 now affect the most, so start there. After that, the next step is an exact message format that both sides
can be built to.

## See also

[Pins](pins.md) · [Roadmap](roadmap.md) · [How it works](how-it-works.md) · [BASIC reference](basic-reference.md) ·
[Nate-bit notes](home.md)

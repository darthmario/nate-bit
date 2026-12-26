# Making games

You can write Nate-bit games today in the emulator, with no hardware. This page builds a small one, a step at a time.
Every keyword is in the [BASIC reference](basic-reference.md).

## Get ready

Build the emulator by following [Desktop prototype and emulator](basic-prototype.md). Then make a file called `dodge.bas` in
any text editor and run it:

```sh
build/natebit-sdl dodge.bas
```

ESC stops the game. The arrow keys and Space are the joystick.

## 1. Move a cat

```basic
x = 152
CLS
SHOW CAT AT x, 200

REPEAT FOREVER
  j = JOY(1)
  IF j AND 4 THEN x = x - 3
  IF j AND 8 THEN x = x + 3
  x = MAX(0, MIN(x, 304))
  MOVE CAT TO x, 200
  FRAME
END REPEAT
```

This is the shape of almost every game: read the joystick, move things, wait for the next picture, repeat.

- `JOY(1) AND 4` checks for left, and `AND 8` for right.
- `MAX` and `MIN` keep the cat on the screen. It's 320 wide and the cat is 16, so 304 is as far right as it can go.
- `FRAME` keeps the game at 60 steps a second. Without it, the game runs as fast as it can.

## 2. Drop a ball

Add this before `REPEAT FOREVER`:

```basic
bx = RND(304): by = 0
SHOW BALL AT bx, by
```

and this just before `FRAME`:

```basic
  by = by + 2
  IF by > 240 THEN by = 0: bx = RND(304)
  MOVE BALL TO bx, by
  IF HIT(CAT, BALL) THEN PLAY SOUND CRASH: EXIT REPEAT
```

`HIT` is true when the two 16 x 16 squares overlap, so it can count a near miss at the corners as a hit.

## 3. The whole game

More balls means more than one sprite with the same picture. `SHOW BALL` only makes one, so this version gives each ball a
number and keeps the positions in arrays.

```basic
' DODGE THE BALLS
' Left and right to move. Last as long as you can.

CONST BALLS = 4
DIM bx(BALLS), by(BALLS), speed(BALLS)

x = 152
score = 0
COLOR 1, 6
CLS
SHOW CAT AT x, 200
FOR i = 1 TO BALLS
  bx(i) = RND(304)
  by(i) = 0 - i * 50
  speed(i) = 1 + RND(2)
  SPRITE 10 + i, bx(i), by(i), BALL
NEXT
PLAY "T140 L8 O4 C E G E F A > C < A", "L4 O2 C C F F"

REPEAT FOREVER
  j = JOY(1)
  IF j AND 4 THEN x = x - 3
  IF j AND 8 THEN x = x + 3
  x = MAX(0, MIN(x, 304))
  MOVE CAT TO x, 200

  crashed = FALSE
  FOR i = 1 TO BALLS
    by(i) = by(i) + speed(i)
    IF by(i) > 240 THEN
      by(i) = -16
      bx(i) = RND(304)
      score = score + 1
      PLAY SOUND COIN
    END IF
    MOVE 10 + i, bx(i), by(i)
    IF HIT(1, 10 + i) THEN crashed = TRUE
  NEXT

  LOCATE 1, 1: PRINT "SCORE:"; score
  IF crashed THEN EXIT REPEAT
  FRAME
END REPEAT

STOPMUSIC
PLAY SOUND CRASH
LOCATE 14, 16: PRINT "GAME OVER"
```

The cat is sprite 1 because it's the first picture named in the program. The balls start at 11, so they never collide
with it.

### Things to try

- Play again when fire is pressed. `BUTTON(1)` is true while it's held.
- Make the balls faster as the score goes up.
- Add a `HEART` that gives an extra life.
- Draw a background with `BOX` and `CIRCLE` after `CLS`. Sprites move over it without damage.
- Show the lives on the front lights with `LIGHTS`.

## What you can and can't do yet

| Can | Can't yet |
| --- | --- |
| 64 sprites, 16 x 16 | Your own sprite pictures from BASIC |
| Five pictures: cat, dog, star, heart, ball | Animated or flipped sprites |
| Background drawings in 256 colours | Scrolling or tile maps |
| Music in 4 parts, plus effects | Recorded sounds |
| Save programs | Save high scores to a file |

The [roadmap](roadmap.md) tracks these. You can draw your own characters with `BOX`, `CIRCLE` and `PLOT` for now.

## Games for young children

- Show pictures instead of instructions, because many players can't read yet.
- Use one joystick direction and one button.
- Let them try again instead of losing. In `catch.bas`, a missed star just falls again.
- Make something happen on every press: a sound, a jump or a light.

## Learn from the demos

They are short, and built into every Nate-bit as the `ROM:` drive:

- [`catch.bas`](../rom-drive/demos/catch.bas): a full game with a joystick, music and a score
- [`hello.bas`](../rom-drive/demos/hello.bas): sprites and drawing
- [`guess.bas`](../rom-drive/demos/guess.bas): the classic style, with line numbers

To ship a finished game with the computer, add it to `rom-drive/demos`. See [Working on the code](working-on-the-code.md).

## Making games with an AI assistant

Give it this repository and ask it to read this page and the [BASIC reference](basic-reference.md) first. Nate-bit BASIC is
its own dialect, so an assistant that guesses from other BASICs will use keywords that don't exist. Ask it to run the game
with `build/natebit-sdl` before calling it done.

Back to [Nate-bit notes](home.md)

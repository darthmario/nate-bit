# BASIC reference

Every Nate-bit BASIC keyword that works today, on one page. For a gentle start, read [Making games](making-games.md).
For what isn't built yet, see the [roadmap](roadmap.md).

Capitals don't matter: `print` and `PRINT` are the same. Things in `[ ]` are optional. Put `:` between statements to fit
several on a line.

## Commands at READY

| Command | What it does |
| --- | --- |
| `RUN` | Runs the program. `RUN "catch"` loads one and runs it |
| `LIST` | Shows the program. `LIST 100-200` shows part of a numbered one |
| `NEW` | Clears the program |
| `SAVE "rocket"` | Saves to the SD card, replacing any old `rocket` |
| `LOAD "rocket"` | Loads from the SD card, or from `ROM:` if it isn't there |
| `DIR` | Lists programs. `FILES` does the same |
| `BYE` | Leaves the emulator |

ESC stops a running program. Type a numbered line to add it to the program, or just the number to delete that line.

## Values and variables

| Example | Meaning |
| --- | --- |
| `score = 10` | A number. `LET` is optional |
| `name$ = "Cat"` | Text. The name ends in `$` |
| `lives% = 3` | A whole number only |
| `DIM map(40, 25)` | An array, numbered from 0. Up to 4 dimensions |
| `CONST SPEED = 3` | A value that can't change |
| `SWAP a, b` | Trades two values |
| `CLEAR` | Forgets every variable |
| `&HFF` | A number in hexadecimal |

**Math:** `+` `-` `*` `/` `^` (power) `\` (whole-number divide) `MOD` (remainder)

**Compare:** `=` `<>` `<` `>` `<=` `>=`

**Combine:** `AND` `OR` `XOR` `NOT`

True is -1 and false is 0, also written `TRUE` and `FALSE`.

## Text

| Statement | What it does |
| --- | --- |
| `PRINT "Hi"; score` | Shows text and numbers. `;` joins, `,` moves to the next column. `?` is short for `PRINT` |
| `PRINT TAB(8); "X"` | Moves to a column. `SPC(3)` prints spaces |
| `INPUT "Name"; n$` | Asks a question and waits |
| `LINE INPUT "Say: "; t$` | Reads a whole line, commas included |
| `CLS` | Clears the text and the drawing, but not sprites. `HOME` does the same |
| `LOCATE row, column` | Moves the text cursor. Rows are 1 to 30, columns 1 to 40. **Row comes first** |
| `COLOR text [, background]` | Sets colours. `COLOUR` works too. The background shows after the next `CLS` |
| `REM note` or `' note` | A note for people |

## Choices and loops

```basic
IF score > 9 THEN PRINT "WOW" ELSE PRINT "KEEP GOING"

IF score > 9 THEN
  PRINT "WOW"
ELSEIF score > 4 THEN
  PRINT "GOOD"
ELSE
  PRINT "KEEP GOING"
END IF

SELECT CASE score
  CASE 0: PRINT "NONE"
  CASE 1 TO 4: PRINT "SOME"
  CASE IS > 4: PRINT "LOTS"
END SELECT
```

| Loop | Ends with | Repeats |
| --- | --- | --- |
| `REPEAT 3 TIMES` | `END REPEAT` | A set number of times |
| `REPEAT FOREVER` | `END REPEAT` | Until `EXIT REPEAT` or ESC |
| `REPEAT` | `UNTIL lives = 0` | Until something is true |
| `FOR i = 1 TO 10 [STEP 2]` | `NEXT` | Counting |
| `WHILE lives > 0` | `WEND` | While something is true |
| `DO [WHILE or UNTIL ...]` | `LOOP [WHILE or UNTIL ...]` | Tested at either end |

`EXIT FOR`, `EXIT WHILE`, `EXIT DO` and `EXIT REPEAT` leave a loop early.

## Making your own words

```basic
hop 3
PRINT double(21)

SUB hop(times)
  LOCAL i
  FOR i = 1 TO times: PRINT "HOP!": NEXT
END SUB

FUNCTION double(n)
  RETURN n * 2
END FUNCTION
```

Variables are shared with the whole program unless they're in the brackets or on a `LOCAL` line. `EXIT SUB` and
`EXIT FUNCTION` leave early. `CALL hop(3)` works too.

The classic ways also work: `GOTO`, `GOSUB` and `RETURN`, `ON n GOTO 100, 200`, `ON n GOSUB 100, 200` and
`DEF FNdouble(x) = x * 2`. Jump to a line number, or to a label written as `start:` on its own line.

`END` finishes the program. `STOP` also stops it, and says on which line.

## Lists of data

`DATA 5, 8, "CAT"` stores values in the program. `READ a, b, c$` takes the next ones. `RESTORE` starts over, and
`RESTORE 100` starts from line 100.

## Drawing

The screen is 320 across (0 to 319) and 240 down (0 to 239). 0, 0 is the top left. Leave out the colour to use the text
colour.

| Statement | What it does |
| --- | --- |
| `PLOT x, y [, colour]` | One dot |
| `LINE x1, y1, x2, y2 [, colour]` | A line |
| `BOX x1, y1, x2, y2 [, colour [, 1]]` | A box between two corners. The final 1 fills it |
| `CIRCLE x, y, size [, colour [, 1]]` | A circle. Size is the distance from the middle to the edge |
| `POINT(x, y)` | The colour drawn at a dot, not counting sprites or text. -1 is off the screen |
| `PALETTE number, red, green, blue` | Changes a colour. Red, green and blue go from 0 to 255 |

### Colours

| Number | Colour | Number | Colour |
| --- | --- | --- | --- |
| 0 | Black | 8 | Orange |
| 1 | White | 9 | Brown |
| 2 | Red | 10 | Light red |
| 3 | Cyan | 11 | Dark grey |
| 4 | Purple | 12 | Grey |
| 5 | Green | 13 | Light green |
| 6 | Blue | 14 | Light blue |
| 7 | Yellow | 15 | Light grey |

Colours 16 to 231 are a colour mixer: `16 + 36 * red + 6 * green + blue`, with each from 0 to 5. Bright pure red is
`16 + 36 * 5`, which is 196. Colours 232 to 255 are greys, dark to light.

Changing colours 0 to 15 with `PALETTE` also changes the built-in sprites that use them.

## Sprites

The built-in pictures are `CAT`, `DOG`, `STAR`, `HEART` and `BALL`, each 16 x 16. Casey drew them. A sprite's
position is its top left corner.

| Plain English | Classic | What it does |
| --- | --- | --- |
| `SHOW CAT AT 100, 50` | `SPRITE 1, 100, 50, CAT` | Puts a sprite on the screen |
| `MOVE CAT TO 110, 50` | `MOVE 1, 110, 50` | Moves it |
| `HIDE CAT` | `HIDE 1` | Hides it |
| `SHOW CAT` | `SHOW 1` | `SHOW CAT` puts it in the middle. `SHOW 1` brings it back where it was |
| `SPRITEX(CAT)`, `SPRITEY(CAT)` | `SPRITEX(1)`, `SPRITEY(1)` | Where it is |
| `HIT(CAT, STAR)` | `HIT(1, 2)` | True if both are showing and their 16 x 16 squares overlap |

Sprites are numbered 1 to 64. A lower number is drawn on top.

> [!IMPORTANT]
> Plain-English names give you one sprite of each picture. They take numbers 1, 2, 3 and so on, in the order the names
> first appear in the program. For two balls, use the classic form with numbers. If you mix both styles, start your own
> numbers at 10 so they don't collide.

## Sound and music

| Statement | What it does |
| --- | --- |
| `PLAY SOUND COIN` or `SFX COIN` | A sound effect: `BOING`, `JUMP`, `COIN`, `ZAP` or `CRASH` |
| `PLAY "C D E" [, ...]` | Plays up to 4 parts together, in the background |
| `SOUND 440, 30` | A tone: pitch in hertz, then length in frames (60 is one second) |
| `BEEP` | A short beep |
| `VOLUME 8` | From 0 (silent) to 15 |
| `STOPMUSIC` | Stops the music |

The letters inside `PLAY`:

| Write | Meaning |
| --- | --- |
| `C D E F G A B` | Notes. Add `#` or `+` for sharp and `-` for flat |
| `C4` `C8` `C2.` | Length: a quarter note, an eighth, and a dotted half |
| `R` | A rest |
| `L8` | Makes eighth notes the usual length |
| `O4` `<` `>` | Octave 4, down one, up one |
| `T120` | Speed, in quarter notes a minute |
| `V12` | Loudness, 0 to 15 |
| `@0` to `@4` | Sound: square, triangle, saw, noise, sine |

Parts start with square, triangle, noise and square sounds, which suit a melody, bass, drums and a second melody. A new
`PLAY "..."` replaces the music that was playing. Sound effects play on top of it.

## Joystick and keys

| Function | What it gives |
| --- | --- |
| `JOY(1)` | 1 up, 2 down, 4 left, 8 right, 16 fire, added together |
| `BUTTON(1)` | True while fire is held |
| `KEY(65)` | True while a key is held. Letters use their capital's code, and 65 is A |
| `INKEY$` | The next key typed, or empty text if there isn't one |

Test one direction with `AND`: `IF JOY(1) AND 4 THEN PRINT "LEFT"`. The arrow keys and Space count as joystick 1. The
other key codes are in [Desktop prototype](basic-prototype.md).

## Time and lights

| Statement | What it does |
| --- | --- |
| `FRAME` | Waits for the next screen picture, 60 times a second. Put one in every game loop |
| `WAIT 1.5` | Waits that many seconds |
| `TIMER` | Seconds since BASIC started, as a value |
| `LIGHTS 170` | Sets the eight program lights, 0 to 255. 128 is the leftmost, then 64, 32, 16, 8, 4, 2 and 1 |

## Number functions

| Function | What it gives |
| --- | --- |
| `RND(6)` | A whole number from 1 to 6. `RND(1)` gives a fraction from 0 up to 1 |
| `RANDOMIZE 42` | Makes the random numbers repeat the same way each time |
| `INT(x)` `FIX(x)` | Rounds down; drops the fraction |
| `ABS(x)` `SGN(x)` | Size without the sign; the sign as -1, 0 or 1 |
| `MIN(a, b)` `MAX(a, b)` | The smaller; the larger |
| `SQR(x)` | Square root |
| `SIN` `COS` `TAN` `ATN` | Trigonometry, in radians. `PI` is built in |
| `LOG` `EXP` | Natural logarithm and its opposite |

## Text functions

| Function | What it gives |
| --- | --- |
| `LEN(a$)` | How many letters |
| `LEFT$(a$, 3)` `RIGHT$(a$, 3)` | The first 3 letters; the last 3 |
| `MID$(a$, 2, 3)` | 3 letters, starting at the second |
| `INSTR(a$, "cat")` | Where `cat` starts, or 0 |
| `UCASE$(a$)` `LCASE$(a$)` | In capitals; in small letters |
| `TRIM$` `LTRIM$` `RTRIM$` | Without spaces at both ends, the left or the right |
| `STR$(5)` `VAL("5")` | A number as text; text as a number |
| `CHR$(65)` `ASC("A")` | A letter from its code; the code of a letter |
| `SPACE$(5)` `STRING$(5, "*")` | 5 spaces; 5 stars |
| `HEX$(255)` | A number in hexadecimal |

Join text with `+`.

## See also

[Making games](making-games.md) · [Desktop prototype and emulator](basic-prototype.md) · [Nate-bit notes](home.md)

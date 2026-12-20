' CATCH THE STARS
' Steer the cat with the joystick or the arrow keys.
' Catch 10 stars to win. Press ESC to stop.

CONST SPEED = 3
score = 0
x = 152: y = 200
sx = RND(300): sy = 0

CLS
PRINT "CATCH THE STARS!"
PLAY "T160 O5 L8 C E G > C4"
SHOW CAT AT x, y
SHOW STAR AT sx, sy

REPEAT FOREVER
  j = JOY(1)
  IF j AND 4 THEN x = x - SPEED
  IF j AND 8 THEN x = x + SPEED
  x = MAX(0, MIN(x, 304))
  MOVE CAT TO x, y

  sy = sy + 2
  IF sy > 240 THEN sy = 0: sx = RND(300)
  MOVE STAR TO sx, sy

  IF HIT(CAT, STAR) THEN
    score = score + 1
    PLAY SOUND COIN
    LOCATE 2, 1: PRINT "STARS:"; score
    sy = 0: sx = RND(300)
    IF score = 10 THEN EXIT REPEAT
  END IF
  FRAME
END REPEAT

PLAY "T140 O4 L8 C E G > C E G > C2"
LOCATE 12, 15: PRINT "YOU WIN!"

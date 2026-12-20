REM one-line IF
x = 5
IF x > 3 THEN PRINT "big" ELSE PRINT "small"
IF x > 9 THEN PRINT "huge" ELSE PRINT "not huge": PRINT "same line"
IF x = 5 THEN PRINT "five": PRINT "still five"
REM block IF with ELSEIF and ELSE IF
FOR n = 1 TO 4
  IF n = 1 THEN
    PRINT "one"
  ELSEIF n = 2 THEN
    PRINT "two"
  ELSE IF n = 3 THEN
    PRINT "three"
  ELSE
    PRINT "many"
  END IF
NEXT n
REM loops
FOR i = 10 TO 1 STEP -3: PRINT i;: NEXT: PRINT
FOR i = 1 TO 0: PRINT "never": NEXT
FOR i = 1 TO 3: FOR j = 1 TO 2: PRINT i * 10 + j;: NEXT j, i: PRINT
k = 0
WHILE k < 3: k = k + 1: WEND: PRINT k
DO WHILE k > 0: k = k - 1: LOOP: PRINT k
DO: k = k + 2: LOOP UNTIL k >= 7: PRINT k
DO
  k = k + 1
  IF k = 10 THEN EXIT DO
LOOP
PRINT k
REPEAT 3 TIMES: PRINT "hip";: END REPEAT: PRINT " hooray"
n = 0
REPEAT
  n = n + 1
UNTIL n = 4
PRINT n
REPEAT FOREVER
  n = n + 1
  IF n > 6 THEN EXIT REPEAT
END REPEAT
PRINT n
FOR i = 1 TO 10
  IF i = 4 THEN EXIT FOR
NEXT
PRINT i
FOR v = 1 TO 6
  SELECT CASE v
    CASE 1
      PRINT "one";
    CASE 2, 3
      PRINT " two-or-three";
    CASE 4 TO 5
      PRINT " four-to-five";
    CASE ELSE
      PRINT " other"
  END SELECT
NEXT
SELECT CASE "dog"
  CASE "cat": PRINT "meow"
  CASE "dog": PRINT "woof"
END SELECT

PRINT 2 + 3 * 4, (2 + 3) * 4
PRINT -2 ^ 2, 2 ^ -1
PRINT 7 / 2, 6 / 2, 7 \ 2, -7 \ 2
PRINT 7 MOD 3, -7 MOD 3
PRINT INT(3.7), INT(-3.7), FIX(-3.7)
PRINT ABS(-5), SGN(-2), SGN(0), SGN(9)
PRINT SQR(16), SQR(2)
PRINT MIN(3, 9), MAX(3, 9)
PRINT 5 > 3, 5 < 3, 5 = 5, 5 <> 5
PRINT 6 AND 3, 6 OR 3, 6 XOR 3, NOT 0
PRINT TRUE, FALSE
PRINT INT(PI * 1000)
PRINT INT(SIN(0)), INT(COS(0))
PRINT INT(LOG(EXP(2)) + 0.5)
PRINT &HFF
x% = 7.9: PRINT x%
x% = -7.9: PRINT x%
RANDOMIZE 42
ok = 1
FOR i = 1 TO 100
  r = RND(1)
  IF r < 0 OR r >= 1 THEN ok = 0
  d = RND(6)
  IF d < 1 OR d > 6 OR d <> INT(d) THEN ok = 0
NEXT
PRINT "RND OK"; ok

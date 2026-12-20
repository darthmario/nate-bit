REM SUBs and FUNCTIONs, defined before or after use
PRINT square(7)
hello "Nova"
hello("Dad")
CALL hello("Mum")
PRINT fib(15)
total = 100
bump
PRINT total
PRINT shout$("hi")
PRINT both(3, 4)
DEF FNdouble(x) = x * 2
PRINT FNdouble(21)
counter
counter

FUNCTION square(n)
  RETURN n * n
END FUNCTION

SUB hello(name$)
  PRINT "Hello, "; name$; "!"
END SUB

FUNCTION fib(n)
  IF n < 2 THEN fib = n: EXIT FUNCTION
  fib = fib(n - 1) + fib(n - 2)
END FUNCTION

SUB bump
  LOCAL i
  FOR i = 1 TO 5
    total = total + 1
  NEXT
END SUB

FUNCTION shout$(s$)
  shout$ = UCASE$(s$) + "!"
END FUNCTION

FUNCTION both(a, b)
  LOCAL total
  total = a + b
  both = total
END FUNCTION

SUB counter
  calls = calls + 1
  PRINT "called"; calls
END SUB

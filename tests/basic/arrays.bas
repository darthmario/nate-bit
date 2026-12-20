DIM scores(5)
FOR i = 0 TO 5: scores(i) = i * i: NEXT
PRINT scores(3), scores(5)
DIM grid(2, 3)
grid(1, 2) = 12
PRINT grid(1, 2), grid(0, 0)
DIM names$(2)
names$(0) = "cat": names$(1) = "dog"
PRINT names$(0); "+"; names$(1); "+["; names$(2); "]"
auto(10) = 1
PRINT auto(10), auto(0)
PRINT "sum"; sum(4)
FUNCTION sum(n)
  LOCAL i, s
  FOR i = 0 TO n
    s = s + scores(i)
  NEXT
  sum = s
END FUNCTION

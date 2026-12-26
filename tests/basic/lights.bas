' the eight program lights: one bit each, 0 to 255
LIGHTS 170
FOR i = 0 TO 7
  LIGHTS 2 ^ i
NEXT
LIGHTS 0
PRINT "ok"
LIGHTS 256

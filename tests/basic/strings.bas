a$ = "Nate-bit"
PRINT LEN(a$), LEFT$(a$, 4), RIGHT$(a$, 3), MID$(a$, 6), MID$(a$, 2, 3)
PRINT UCASE$(a$), LCASE$(a$)
PRINT INSTR(a$, "bit"), INSTR(a$, "x"), INSTR(6, "abcabc", "c")
PRINT ASC("A"), CHR$(66), VAL("42.5") + 1, VAL("junk")
PRINT "["; STR$(5); "]["; STR$(-5); "]["; TRIM$(STR$(5)); "]"
PRINT "["; SPACE$(3); "]", STRING$(5, "*"), HEX$(255)
PRINT "["; LTRIM$("  hi  "); "]["; RTRIM$("  hi  "); "]"
b$ = "cat"
IF b$ = "cat" THEN PRINT "same"
IF "apple" < "banana" THEN PRINT "sorted"
c$ = b$ + "s" + "!"
PRINT c$

# Nate-bit BASIC and ROM design

A short summary. The numbered steps other notes mention are in the [roadmap](roadmap.md), the reasons are in
[decisions](decisions.md), and every page is listed in [Nate-bit notes](home.md).

Key decisions (2026-12-20):

- Name: Nate-bit BASIC
- Structured BASIC, line numbers optional (typed numbers act as labels)
- Microsoft BASIC core compatibility; C64 and Apple II modes as a stretch goal
- Classic keywords plus plain-English forms (`SPRITE 1, 100, 50, CAT` or `SHOW CAT AT 100, 50`)
- Interpreter in C11 on the Pico SDK: tokenized source, compiled to bytecode on `RUN`
- Games: 320x240 in 256 colours; video and sound run on the second RP2350 over an SPI command link
- 16 MB flash with A/B firmware partitions, a read-only `ROM:` drive, and space reserved for a GEOS-style GUI
- Start-up screen chosen in Settings: the kids' game menu or `READY`

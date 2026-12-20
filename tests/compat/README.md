# Compatibility test programs

This folder is for type-in programs from old books, magazines and other BASICs,
used to check that Nate-bit BASIC runs them. There is one folder per mode:

| Folder | Mode |
| --- | --- |
| `ms/` | Plain Microsoft BASIC core, no mode needed |
| `c64/` | Commodore 64 BASIC V2 (`MODE C64`, not built yet) |
| `apple/` | Applesoft BASIC (`MODE APPLE`, not built yet) |

Each program is `NAME.bas` with its expected output in `NAME.out`, and typed
input in `NAME.in` if it asks for any. `tests/run_tests.sh` picks them up.

## Rules for adding a program

Only add a program whose license clearly lets us ship it in a GPL-3.0
repository: public domain, CC0, MIT, BSD, Apache-2.0, GPL-3.0 or similar.
"Freely distributed", "for personal use", an unknown author, or permission
given to someone else is not enough.

Add a line to `SOURCES.md` for every file, saying where it came from, who
wrote it, its license, and what we changed.

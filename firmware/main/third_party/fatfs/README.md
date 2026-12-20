# FatFs

[FatFs](https://elm-chan.org/fsw/ff/) R0.15a by ChaN, a FAT file system for small
computers. Licence: BSD-style, one clause (see `LICENSE.txt`), which is fine to use
in a GPL-3.0 project.

`ff.c`, `ff.h`, `diskio.h` and `ffunicode.c` are unchanged from the release, taken
from the initial import in the `v0.15a` tag of
[tsandmann/fatfs](https://github.com/tsandmann/fatfs). `ffconf.h` is ours: it starts
from the release's `ffconf.h` and its top comment lists what we changed.

The disk functions FatFs needs are `firmware/main/pico/sdcard.c` on the Pico 2 and
`tests/unit/ramdisk.c` in the desktop test.

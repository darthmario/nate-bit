/*
 * Nate-bit desktop builds: files on the host computer
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef NATEBIT_HOST_H
#define NATEBIT_HOST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#include "../firmware/main/drive/drive.h"
#include "../firmware/video/vchip.h"

/* whole file, caller frees; NULL if it can't be read */
char *host_read_file(const char *path, size_t *len);
bool host_write_file(const char *path, const char *data, size_t len);
/* A folder on this computer standing in for the SD card. The folder
 * isn't copied, so the pointer must stay valid. */
NbDisk *host_sd_disk(const char *folder);
bool host_save_ppm(const VChip *v, const char *path);

#endif

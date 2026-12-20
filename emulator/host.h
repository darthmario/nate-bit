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

#include "../firmware/video/vchip.h"

/* whole file, caller frees; NULL if it can't be read */
char *host_read_file(const char *path, size_t *len);
bool host_write_file(const char *path, const char *data, size_t len);
/* print the .bas files in the current folder */
void host_dir(FILE *out);
/* list them into a buffer, one per line; caller frees */
char *host_dir_text(void);
bool host_save_ppm(const VChip *v, const char *path);

#endif

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fails; if (g_fails <= 20) printf("FAIL linea %d: %s\n", __LINE__, #c); } } while (0)
static int Finish(const char* name) {
    printf("%s: %d comprobaciones, %d fallos\n", name, g_checks, g_fails);
    return g_fails ? 1 : 0;
}

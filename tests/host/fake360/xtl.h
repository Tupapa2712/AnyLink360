// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Lo justo del XDK para compilar en el PC un modulo de la consola (con _XBOX definido) y
// moverlo con un kernel de mentira. Lo usa test_mem_cycles.
#include <windows.h>
#include <intrin.h>
#define __lwsync() MemoryBarrier()
#define __sync() MemoryBarrier()
unsigned __int64 FakeTimeBase();
#define __mftb() FakeTimeBase()

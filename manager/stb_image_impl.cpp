// SPDX-License-Identifier: GPL-3.0-or-later
// Implementacion unica de stb_image para el Manager (Xbox 360).
// Solo se usan imagenes desde memoria (dibujos de los mandos: JPEG y PNG).
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_PIC
#define STBI_NO_PNM
#include "stb_image.h"

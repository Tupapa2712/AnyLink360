// Implementacion unica de stb_image para el Manager (Xbox 360).
// Solo se usan imagenes desde memoria (tarjetas de layouts incrustadas).
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_PIC
#define STBI_NO_PNM
#include "stb_image.h"

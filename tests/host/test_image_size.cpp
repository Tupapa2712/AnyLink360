// SPDX-License-Identifier: GPL-3.0-or-later
// scripts\check_image_size.ps1: falla sin sitio o con otra base y avisa con poco margen.
#include "x12a_test.h"
#include <string>

static std::string g_out;
static int Run(const char* dir, unsigned base, unsigned size) {
    unsigned char b[512] = { 'X', 'E', 'X', '2' };
    struct Put { static void U32(unsigned char* p, unsigned v) { p[0] = static_cast<unsigned char>(v >> 24); p[1] = static_cast<unsigned char>(v >> 16); p[2] = static_cast<unsigned char>(v >> 8); p[3] = static_cast<unsigned char>(v); } };
    Put::U32(b + 16, 256u); Put::U32(b + 20, 1u); Put::U32(b + 24, 0x10201u); Put::U32(b + 28, base); Put::U32(b + 260, size);
    const std::string file = std::string(dir) + "\\image.xex";
    FILE* f = fopen(file.c_str(), "wb"); CHECK(f != NULL); if (!f) return -1;
    fwrite(b, 1, sizeof(b), f); fclose(f);
    FILE* p = _popen(("powershell -NoProfile -ExecutionPolicy Bypass -File scripts\\check_image_size.ps1 \"" + file + "\"").c_str(), "r");
    CHECK(p != NULL); if (!p) return -1;
    char line[300]; g_out.clear();
    while (fgets(line, sizeof(line), p)) g_out += line;
    const int code = _pclose(p);
    remove(file.c_str());
    return code;
}
static bool Says(const char* t) { return g_out.find(t) != std::string::npos; }

int main(int argc, char** argv) {
    const char* const dir = argc > 1 ? argv[1] : ".";
    CHECK(Run(dir, 0x91D00000u, 0x1E0000u) == 0 && Says("IMAGE_OK") && Says("margen 131072 bytes") && !Says("IMAGE_LOW"));
    CHECK(Run(dir, 0x91D00000u, 0x1F8000u) == 0 && !Says("IMAGE_LOW"));
    CHECK(Run(dir, 0x91D00000u, 0x1F9000u) == 0 && Says("IMAGE_OK") && Says("IMAGE_LOW"));
    CHECK(Run(dir, 0x91D00000u, 0x200000u) == 1 && Says("IMAGE_FAIL"));
    CHECK(Run(dir, 0x91D00000u, 0x201000u) == 1 && Says("IMAGE_FAIL"));
    CHECK(Run(dir, 0x91C00000u, 0x100000u) == 1 && Says("IMAGE_FAIL"));
    return Finish("test_image_size");
}

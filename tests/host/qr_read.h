// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Lector de QR para las pruebas, escrito desde la norma ISO/IEC 18004 y sin usar nada del
// codificador: busca los tres localizadores en una imagen gris, endereza, comprueba el
// formato (BCH) y todos los bloques (Reed-Solomon, sin corregir: aqui se exige lectura
// limpia) y devuelve el texto en modo byte.

#include <math.h>
#include <string>
#include <vector>

struct GrayImage {
    int w, h;
    std::vector<unsigned char> p;
    GrayImage(int width, int height, unsigned char v) : w(width), h(height), p(static_cast<size_t>(width) * height, v) {}
    unsigned char& at(int x, int y) { return p[static_cast<size_t>(y) * w + x]; }
    double Sample(double x, double y) const {       // bilineal
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        if (x > w - 1.001) x = w - 1.001;
        if (y > h - 1.001) y = h - 1.001;
        const int xi = static_cast<int>(x), yi = static_cast<int>(y);
        const double fx = x - xi, fy = y - yi;
        const unsigned char* a = &p[static_cast<size_t>(yi) * w + xi];
        const unsigned char* b = a + w;
        return (a[0] * (1 - fx) + a[1] * fx) * (1 - fy) + (b[0] * (1 - fx) + b[1] * fx) * fy;
    }
};

namespace qrread {

static const int kEcc[4][40] = {    // codewords de correccion por bloque: L, M, Q, H
    {7,10,15,20,26,18,20,24,30,18,20,24,26,30,22,24,28,30,28,28,28,28,30,30,26,28,30,30,30,30,30,30,30,30,30,30,30,30,30,30},
    {10,16,26,18,24,16,18,22,22,26,30,22,22,24,24,28,28,26,26,26,26,28,28,28,28,28,28,28,28,28,28,28,28,28,28,28,28,28,28,28},
    {13,22,18,26,18,24,18,22,20,24,28,26,24,20,30,24,28,28,26,30,28,30,30,30,30,28,30,30,30,30,30,30,30,30,30,30,30,30,30,30},
    {17,28,22,16,22,28,26,26,24,28,24,28,22,24,24,30,28,28,26,28,30,24,30,30,30,30,30,30,30,30,30,30,30,30,30,30,30,30,30,30}
};
static const int kBlocks[4][40] = {
    {1,1,1,1,1,2,2,2,2,4,4,4,4,4,6,6,6,6,7,8,8,9,9,10,12,12,12,13,14,15,16,17,18,19,19,20,21,22,24,25},
    {1,1,1,2,2,4,4,4,5,5,5,8,9,9,10,10,11,13,14,16,17,17,18,20,21,23,25,26,28,29,31,33,35,37,38,40,43,45,47,49},
    {1,1,2,2,4,4,6,6,8,8,8,10,12,16,12,17,16,18,21,20,23,23,25,27,29,34,34,35,38,40,43,45,48,51,53,56,59,62,65,68},
    {1,1,2,4,4,4,5,6,8,8,11,11,16,16,18,16,19,21,25,25,25,34,30,32,35,37,40,42,45,48,51,54,57,60,63,66,70,74,77,81}
};

struct Center { double x, y, module; int hits; };

struct Grid {
    int size;
    std::vector<char> dark, fixed;
    explicit Grid(int n) : size(n), dark(n * n, 0), fixed(n * n, 0) {}
    void Fix(int x0, int y0, int w, int h) {
        for (int y = y0; y < y0 + h; ++y) for (int x = x0; x < x0 + w; ++x)
            if (x >= 0 && y >= 0 && x < size && y < size) fixed[y * size + x] = 1;
    }
    bool D(int x, int y) const { return dark[y * size + x] != 0; }
};

inline bool Ratio(const int r[5], double& module) {
    const int total = r[0] + r[1] + r[2] + r[3] + r[4];
    module = total / 7.0;
    const double tol = module * 0.6;
    return total >= 14 && fabs(r[0] - module) < tol && fabs(r[1] - module) < tol && fabs(r[2] - 3 * module) < 2 * tol &&
           fabs(r[3] - module) < tol && fabs(r[4] - module) < tol;
}

// Desde el centro candidato, la misma proporcion en vertical.
inline bool CheckColumn(const std::vector<char>& b, int w, int h, int x, int y, double& cy) {
    int r[5] = {0, 0, 0, 0, 0};
    int up = y, down = y + 1;
    while (up >= 0 && b[up * w + x]) { ++r[2]; --up; }
    while (up >= 0 && !b[up * w + x]) { ++r[1]; --up; }
    while (up >= 0 && b[up * w + x]) { ++r[0]; --up; }
    while (down < h && b[down * w + x]) { ++r[2]; ++down; }
    while (down < h && !b[down * w + x]) { ++r[3]; ++down; }
    while (down < h && b[down * w + x]) { ++r[4]; ++down; }
    double m;
    if (!Ratio(r, m)) return false;
    cy = (up + 1 + down) / 2.0;
    return true;
}

inline int GfMul(int a, int b) {
    int r = 0;
    for (; b; b >>= 1) {
        if (b & 1) r ^= a;
        a <<= 1;
        if (a & 0x100) a ^= 0x11D;
    }
    return r;
}

inline bool DecodeGrid(Grid& g, std::string& text, std::string& why) {
    const int n = g.size, version = (n - 17) / 4;
    // Formato: 15 bits junto al localizador de arriba a la izquierda.
    int fmt = 0;
    for (int i = 0; i < 15; ++i) {
        int x = 8, y = 8;
        if (i < 6) y = i;
        else if (i == 6) y = 7;
        else if (i == 8) x = 7;
        else if (i > 8) x = 14 - i;
        if (g.D(x, y)) fmt |= 1 << i;
    }
    fmt ^= 0x5412;
    int rem = fmt;
    for (int i = 14; i >= 10; --i) if (rem & (1 << i)) rem ^= 0x537 << (i - 10);
    if (rem != 0) { why = "formato"; return false; }
    static const int kLevel[4] = {1, 0, 3, 2};      // bits 00 M, 01 L, 10 H, 11 Q
    const int level = kLevel[(fmt >> 13) & 3], mask = (fmt >> 10) & 7;

    g.Fix(0, 0, 9, 9);
    g.Fix(n - 8, 0, 8, 9);
    g.Fix(0, n - 8, 9, 8);
    g.Fix(6, 0, 1, n);
    g.Fix(0, 6, n, 1);
    if (version >= 7) { g.Fix(n - 11, 0, 3, 6); g.Fix(0, n - 11, 6, 3); }
    if (version >= 2) {
        const int num = version / 7 + 2;
        const int step = version == 32 ? 26 : (version * 4 + num * 2 + 1) / (num * 2 - 2) * 2;
        std::vector<int> pos(num, 6);
        for (int i = 1; i < num; ++i) pos[i] = n - 7 - (num - 1 - i) * step;
        for (int i = 0; i < num; ++i) for (int j = 0; j < num; ++j) {
            if ((i == 0 && j == 0) || (i == 0 && j == num - 1) || (i == num - 1 && j == 0)) continue;
            g.Fix(pos[i] - 2, pos[j] - 2, 5, 5);
        }
    }

    std::vector<int> raw;
    int acc = 0, bits = 0;
    bool up = true;
    for (int right = n - 1; right > 0; right -= 2) {
        if (right == 6) right = 5;
        for (int k = 0; k < n; ++k) {
            const int y = up ? n - 1 - k : k;
            for (int c = 0; c < 2; ++c) {
                const int x = right - c;
                if (g.fixed[y * n + x]) continue;
                bool m = false;
                switch (mask) {
                    case 0: m = (x + y) % 2 == 0; break;
                    case 1: m = y % 2 == 0; break;
                    case 2: m = x % 3 == 0; break;
                    case 3: m = (x + y) % 3 == 0; break;
                    case 4: m = (x / 3 + y / 2) % 2 == 0; break;
                    case 5: m = x * y % 2 + x * y % 3 == 0; break;
                    case 6: m = (x * y % 2 + x * y % 3) % 2 == 0; break;
                    default: m = ((x + y) % 2 + x * y % 3) % 2 == 0; break;
                }
                acc = (acc << 1) | ((g.D(x, y) != m) ? 1 : 0);
                if (++bits == 8) { raw.push_back(acc); acc = 0; bits = 0; }
            }
        }
        up = !up;
    }

    const int blocks = kBlocks[level][version - 1], ecc = kEcc[level][version - 1];
    const int total = static_cast<int>(raw.size());
    const int shortLen = total / blocks, longBlocks = total % blocks;
    std::vector<std::vector<int> > b(blocks);
    int at = 0;
    for (int i = 0; i < shortLen - ecc + 1; ++i) for (int j = 0; j < blocks; ++j) {
        if (i == shortLen - ecc && j < blocks - longBlocks) continue;
        b[j].push_back(raw[at++]);
    }
    for (int i = 0; i < ecc; ++i) for (int j = 0; j < blocks; ++j) b[j].push_back(raw[at++]);
    std::vector<int> data;
    for (int j = 0; j < blocks; ++j) {
        int root = 1;
        for (int s = 0; s < ecc; ++s) {
            int v = 0;
            for (size_t i = 0; i < b[j].size(); ++i) v = GfMul(v, root) ^ b[j][i];
            if (v != 0) { why = "Reed-Solomon"; return false; }
            root = GfMul(root, 2);
        }
        data.insert(data.end(), b[j].begin(), b[j].end() - ecc);
    }

    size_t bit = 0;
    struct Reader {
        static int Get(const std::vector<int>& d, size_t& bit, int count) {
            int v = 0;
            for (; count > 0; --count, ++bit) v = (v << 1) | (bit / 8 < d.size() ? (d[bit / 8] >> (7 - bit % 8)) & 1 : 0);
            return v;
        }
    };
    if (Reader::Get(data, bit, 4) != 4) { why = "no es modo byte"; return false; }
    const int len = Reader::Get(data, bit, version < 10 ? 8 : 16);
    if (static_cast<size_t>(len) > data.size()) { why = "largo"; return false; }
    text.clear();
    for (int i = 0; i < len; ++i) text += static_cast<char>(Reader::Get(data, bit, 8));
    return true;
}

} // namespace qrread

inline bool ReadQr(const GrayImage& img, std::string& text, int& version, std::string& why) {
    using namespace qrread;
    // Umbral: a medio camino entre lo mas oscuro y lo mas claro del entorno (bloques de 32).
    std::vector<char> b(img.p.size());
    const int cell = 32, cw = img.w / cell + 1, ch = img.h / cell + 1;
    std::vector<int> lo(cw * ch, 255), hi(cw * ch, 0);
    for (int y = 0; y < img.h; ++y) for (int x = 0; x < img.w; ++x) {
        const int v = img.p[static_cast<size_t>(y) * img.w + x], c = y / cell * cw + x / cell;
        if (v < lo[c]) lo[c] = v;
        if (v > hi[c]) hi[c] = v;
    }
    for (int y = 0; y < img.h; ++y) for (int x = 0; x < img.w; ++x) {
        const int c = y / cell * cw + x / cell;
        const int t = hi[c] - lo[c] > 40 ? (hi[c] + lo[c]) / 2 : 110;
        b[static_cast<size_t>(y) * img.w + x] = img.p[static_cast<size_t>(y) * img.w + x] < t;
    }

    std::vector<Center> found;
    for (int y = 0; y < img.h; ++y) {
        const char* row = &b[static_cast<size_t>(y) * img.w];
        std::vector<int> start;                 // comienzos de cada tramo
        for (int x = 0; x < img.w; ++x) if (x == 0 || row[x] != row[x - 1]) start.push_back(x);
        start.push_back(img.w);
        for (size_t i = 0; i + 5 < start.size(); ++i) {
            if (!row[start[i]]) continue;
            int r[5];
            for (int k = 0; k < 5; ++k) r[k] = start[i + k + 1] - start[i + k];
            double m, cy;
            if (!Ratio(r, m)) continue;
            const double cx = (start[i] + start[i + 5]) / 2.0;
            if (!CheckColumn(b, img.w, img.h, static_cast<int>(cx), y, cy)) continue;
            bool merged = false;
            for (size_t f = 0; f < found.size() && !merged; ++f) {
                Center& c = found[f];
                if (fabs(c.x - cx) < 2 * m && fabs(c.y - cy) < 2 * m) {
                    c.x = (c.x * c.hits + cx) / (c.hits + 1);
                    c.y = (c.y * c.hits + cy) / (c.hits + 1);
                    c.module = (c.module * c.hits + m) / (c.hits + 1);
                    ++c.hits;
                    merged = true;
                }
            }
            if (!merged) { const Center c = {cx, cy, m, 1}; found.push_back(c); }
        }
    }
    if (found.size() < 3) { why = "localizadores"; return false; }
    for (int i = 0; i < 3; ++i) for (size_t j = i + 1; j < found.size(); ++j)
        if (found[j].hits > found[i].hits) std::swap(found[i], found[j]);
    // El de la esquina es el que queda frente al lado mas largo.
    int corner = 0;
    double longest = 0;
    for (int i = 0; i < 3; ++i) {
        const Center& a = found[(i + 1) % 3];
        const Center& c = found[(i + 2) % 3];
        const double d = (a.x - c.x) * (a.x - c.x) + (a.y - c.y) * (a.y - c.y);
        if (d > longest) { longest = d; corner = i; }
    }
    const Center o = found[corner];
    Center r = found[(corner + 1) % 3], d = found[(corner + 2) % 3];
    if ((r.x - o.x) * (d.y - o.y) - (r.y - o.y) * (d.x - o.x) < 0) std::swap(r, d);
    const double module = (o.module + r.module + d.module) / 3;
    const double dist = (sqrt((r.x - o.x) * (r.x - o.x) + (r.y - o.y) * (r.y - o.y)) +
                         sqrt((d.x - o.x) * (d.x - o.x) + (d.y - o.y) * (d.y - o.y))) / 2;
    const int guess = static_cast<int>(floor((dist / module + 7 - 17) / 4 + 0.5));
    for (int k = 0; k < 7; ++k) {
        version = guess + (k % 2 ? (k + 1) / 2 : -k / 2);
        if (version < 1 || version > 40) continue;
        Grid g(17 + 4 * version);
        const double span = g.size - 7;
        for (int y = 0; y < g.size; ++y) for (int x = 0; x < g.size; ++x) {
            const double u = (x - 3) / span, v = (y - 3) / span;
            const double sx = o.x + u * (r.x - o.x) + v * (d.x - o.x) - 0.5;
            const double sy = o.y + u * (r.y - o.y) + v * (d.y - o.y) - 0.5;
            const int cx = static_cast<int>(sx) / cell, cy = static_cast<int>(sy) / cell;
            const int c = (cy < 0 ? 0 : cy >= ch ? ch - 1 : cy) * cw + (cx < 0 ? 0 : cx >= cw ? cw - 1 : cx);
            const int t = hi[c] - lo[c] > 40 ? (hi[c] + lo[c]) / 2 : 110;
            g.dark[y * g.size + x] = img.Sample(sx, sy) < t;
        }
        if (DecodeGrid(g, text, why)) return true;
    }
    return false;
}

#include "ppm.hpp"

#include <cstdio>
#include <cstring>

namespace e3d::headless {

bool save_ppm(const char* path, const Color* px, int w, int h) {
    std::FILE* f = std::fopen(path, "wb");
    if (!f) return false;

    std::fprintf(f, "P6\n%d %d\n255\n", w, h);

    std::vector<std::uint8_t> row(static_cast<std::size_t>(w) * 3);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            std::uint8_t r, g, b;
            to_rgb888(px[static_cast<std::size_t>(y * w + x)], r, g, b);
            row[static_cast<std::size_t>(x) * 3 + 0] = r;
            row[static_cast<std::size_t>(x) * 3 + 1] = g;
            row[static_cast<std::size_t>(x) * 3 + 2] = b;
        }
        if (std::fwrite(row.data(), 1, row.size(), f) != row.size()) {
            std::fclose(f);
            return false;
        }
    }
    return std::fclose(f) == 0;
}

namespace {

// Pula espaços em branco e comentários (# até fim de linha), como manda o formato.
bool skip_ws(std::FILE* f) {
    int c;
    for (;;) {
        c = std::fgetc(f);
        if (c == EOF) return false;
        if (c == '#') {
            while (c != '\n' && c != EOF) c = std::fgetc(f);
            continue;
        }
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
            std::ungetc(c, f);
            return true;
        }
    }
}

bool read_int(std::FILE* f, int& out) {
    if (!skip_ws(f)) return false;
    return std::fscanf(f, "%d", &out) == 1;
}

}  // namespace

bool load_ppm(const char* path, std::vector<Color>& out, int& w, int& h) {
    std::FILE* f = std::fopen(path, "rb");
    if (!f) return false;

    char magic[3] = {0, 0, 0};
    if (std::fread(magic, 1, 2, f) != 2 || std::strcmp(magic, "P6") != 0) {
        std::fclose(f);
        return false;
    }

    int maxval = 0;
    if (!read_int(f, w) || !read_int(f, h) || !read_int(f, maxval) || maxval != 255) {
        std::fclose(f);
        return false;
    }
    // Exatamente um caractere de espaço separa o cabeçalho dos dados binários.
    std::fgetc(f);

    const std::size_t n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    std::vector<std::uint8_t> raw(n * 3);
    if (std::fread(raw.data(), 1, raw.size(), f) != raw.size()) {
        std::fclose(f);
        return false;
    }
    std::fclose(f);

    out.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        out[i] = rgb(raw[i * 3 + 0], raw[i * 3 + 1], raw[i * 3 + 2]);
    }
    return true;
}

}  // namespace e3d::headless

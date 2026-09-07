#include "headless_display.hpp"

#include <cstring>

#include "ppm.hpp"

namespace e3d::headless {

void HeadlessDisplay::present(const Color* px, std::int16_t y0, std::int16_t h) noexcept {
    if (y0 < 0 || h <= 0 || y0 + h > h_) return;  // banda fora da tela: ignora
    std::memcpy(buf_.data() + static_cast<std::size_t>(y0) * static_cast<std::size_t>(w_), px,
                static_cast<std::size_t>(w_) * static_cast<std::size_t>(h) * sizeof(Color));
    ++bands_this_frame_;
}

bool HeadlessDisplay::save_ppm(const char* path) const {
    return e3d::headless::save_ppm(path, buf_.data(), w_, h_);
}

}  // namespace e3d::headless

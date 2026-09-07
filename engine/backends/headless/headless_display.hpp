// backends/headless/headless_display.hpp — display que acumula em memória.
//
// É o backend dos testes golden: renderiza sem janela, sem hardware e sem
// relógio, e o resultado é comparável bit a bit. Também é o que permite rodar a
// suíte no CI.
//
// Host apenas.
#pragma once

#include <cstdint>
#include <vector>

#include "e3d/core/color.hpp"
#include "e3d/hal/display.hpp"

namespace e3d::headless {

class HeadlessDisplay final : public hal::IDisplay {
public:
    HeadlessDisplay(std::int16_t w, std::int16_t h)
        : w_(w), h_(h), buf_(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0) {}

    hal::DisplayInfo info() const noexcept override { return {w_, h_}; }

    void begin_frame() noexcept override { bands_this_frame_ = 0; }

    void present(const Color* px, std::int16_t y0, std::int16_t h) noexcept override;

    void end_frame() noexcept override { ++frames_; }

    const Color* pixels() const noexcept { return buf_.data(); }
    std::size_t  pixel_count() const noexcept { return buf_.size(); }
    int          frames() const noexcept { return frames_; }
    int          bands_last_frame() const noexcept { return bands_this_frame_; }

    bool save_ppm(const char* path) const;

private:
    std::int16_t       w_;
    std::int16_t       h_;
    std::vector<Color> buf_;
    int                frames_ = 0;
    int                bands_this_frame_ = 0;
};

}  // namespace e3d::headless

// backends/sdl2/sdl_clock.hpp — relógio monotônico do host.
//
// SDL_GetPerformanceCounter e não SDL_GetTicks: ticks tem resolução de 1 ms,
// e um quadro inteiro cabe em 33 ms. Medir com resolução de 1 ms daria dois
// dígitos significativos, insuficiente para separar variantes.
#pragma once

#include "e3d/hal/clock.hpp"

namespace e3d::sdl2 {

class SdlClock final : public hal::IClock {
public:
    std::uint64_t micros() const noexcept override;
};

}  // namespace e3d::sdl2

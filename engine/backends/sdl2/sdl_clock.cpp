#include "sdl_clock.hpp"

#include <SDL.h>

namespace e3d::sdl2 {

std::uint64_t SdlClock::micros() const noexcept {
    const std::uint64_t freq = SDL_GetPerformanceFrequency();
    if (freq == 0) return 0;
    // Uma única leitura: partir a conta em segundos + resto exige que as duas
    // metades venham do mesmo instante, senão o relógio pode andar para trás.
    const std::uint64_t c = SDL_GetPerformanceCounter();
    // Separar em quociente e resto evita o overflow que c * 1000000 causaria
    // após ~5 h com um contador de 1 GHz, sem perder a parte fracionária.
    return (c / freq) * 1000000ULL + ((c % freq) * 1000000ULL) / freq;
}

}  // namespace e3d::sdl2

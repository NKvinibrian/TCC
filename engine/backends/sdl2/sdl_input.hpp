// backends/sdl2/sdl_input.hpp — teclado do viewer de desenvolvimento.
//
// Só existe no host. Nas cenas-teste do experimento a câmera segue uma
// trajetória determinística por número de quadro (R8), então o alvo usa
// hal::NullInput.
#pragma once

#include "e3d/hal/input.hpp"

namespace e3d::sdl2 {

class SdlInput final : public hal::IInput {
public:
    // Setas orbitam, +/- aproximam, espaço pausa, ESC ou fechar janela encerram.
    void poll(hal::InputState& out) noexcept override;
};

}  // namespace e3d::sdl2

// e3d/hal/input.hpp — entrada do usuário, só para o viewer de desenvolvimento.
//
// O ESP32 não tem entrada nas cenas-teste: a trajetória da câmera é
// determinística por número de quadro (R8), justamente para que execuções
// diferentes sejam comparáveis. O backend do alvo implementa isto como no-op.
#pragma once

namespace e3d::hal {

struct InputState {
    bool quit  = false;
    bool pause = false;
    // Eixos em [-1, 1], para orbitar a câmera no viewer.
    float axis_x = 0.0f;
    float axis_y = 0.0f;
    float zoom   = 0.0f;
};

class IInput {
public:
    virtual ~IInput() = default;
    virtual void poll(InputState& out) noexcept = 0;
};

// Usado no alvo e nos testes: nunca reporta nada.
class NullInput final : public IInput {
public:
    void poll(InputState& out) noexcept override { out = InputState{}; }
};

}  // namespace e3d::hal

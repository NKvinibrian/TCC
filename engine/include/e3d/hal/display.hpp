// e3d/hal/display.hpp — a única fronteira que conhece a plataforma.
//
// Custo da indireção: `present` é chamado uma vez por banda, ou seja entre 1 e
// ~6 vezes por quadro. A ~30 fps isso são algumas centenas de chamadas virtuais
// por segundo — irrelevante. Compare com os 2,3 M de escritas de pixel por
// segundo, que vão direto no Framebuffer sem indireção nenhuma.
//
// O ciclo é sempre begin_frame -> present(banda)* -> end_frame, e cada backend
// mapeia isso no que faz sentido:
//   sdl2      copia a banda para o staging; end_frame sobe a textura e apresenta
//   headless  copia a banda para a imagem; end_frame não faz nada
//   esp32     enfileira o DMA da banda; end_frame espera o último terminar
#pragma once

#include <cstdint>

#include "e3d/core/color.hpp"

namespace e3d::hal {

struct DisplayInfo {
    std::int16_t w = 0;
    std::int16_t h = 0;
};

class IDisplay {
public:
    virtual ~IDisplay() = default;

    virtual DisplayInfo info() const noexcept = 0;

    // Abre um quadro. Backends que enfileiram DMA usam para trocar de buffer.
    virtual void begin_frame() noexcept {}

    // Entrega a banda [y0, y0+h) já rasterizada, w*h pixels em RGB565,
    // linha-por-linha. O ponteiro pode ser reaproveitado pelo chamador assim
    // que a função retornar, salvo se o backend fizer DMA assíncrono — daí ele
    // é responsável por sinalizar via end_frame().
    virtual void present(const Color* px, std::int16_t y0, std::int16_t h) noexcept = 0;

    // Fecha o quadro: sobe para a tela e espera o que estiver pendente.
    virtual void end_frame() noexcept {}
};

}  // namespace e3d::hal

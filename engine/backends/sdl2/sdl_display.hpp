// backends/sdl2/sdl_display.hpp — janela de desenvolvimento (macOS/Linux/Windows).
//
// A textura é criada em SDL_PIXELFORMAT_RGB565, o mesmo formato do painel
// ILI9341. Não há conversão de cor em lugar nenhum do caminho: o que a engine
// escreve no Framebuffer é o que o SDL sobe para a GPU e o que o DMA do ESP32
// mandaria pelo SPI. Se houvesse conversão só no host, o custo de escrita
// medido aqui não teria relação com o do alvo.
//
// `scale` só amplia a janela na apresentação (vizinho mais próximo). A engine
// continua renderizando 320x240 — a ampliação é da GPU do host e não entra em
// nenhuma medição.
#pragma once

#include <cstdint>
#include <vector>

#include "e3d/core/color.hpp"
#include "e3d/hal/display.hpp"

struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;

namespace e3d::sdl2 {

class SdlDisplay final : public hal::IDisplay {
public:
    SdlDisplay() = default;
    ~SdlDisplay() override;

    SdlDisplay(const SdlDisplay&)            = delete;
    SdlDisplay& operator=(const SdlDisplay&) = delete;

    // Devolve false e preenche `error()` se o SDL não puder abrir a janela.
    bool open(std::int16_t w, std::int16_t h, int scale, const char* title);
    void close();

    hal::DisplayInfo info() const noexcept override { return {w_, h_}; }
    void present(const Color* px, std::int16_t y0, std::int16_t h) noexcept override;
    void end_frame() noexcept override;

    void        set_title(const char* t);
    const char* error() const noexcept { return error_; }

private:
    SDL_Window*        win_  = nullptr;
    SDL_Renderer*      ren_  = nullptr;
    SDL_Texture*       tex_  = nullptr;
    std::int16_t       w_    = 0;
    std::int16_t       h_    = 0;
    std::vector<Color> staging_;
    const char*        error_ = "";
};

}  // namespace e3d::sdl2

#include "sdl_display.hpp"

#include <SDL.h>

#include <cstring>

namespace e3d::sdl2 {

SdlDisplay::~SdlDisplay() { close(); }

bool SdlDisplay::open(std::int16_t w, std::int16_t h, int scale, const char* title) {
    if (scale < 1) scale = 1;

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        error_ = SDL_GetError();
        return false;
    }

    // Vizinho mais próximo: a ampliação não deve inventar pixels que a engine
    // não desenhou — o viewer precisa mostrar exatamente o que iria para o painel.
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");

    win_ = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w * scale,
                            h * scale, SDL_WINDOW_SHOWN);
    if (!win_) {
        error_ = SDL_GetError();
        return false;
    }

    ren_ = SDL_CreateRenderer(win_, -1, SDL_RENDERER_ACCELERATED);
    if (!ren_) {
        // Máquinas sem aceleração (CI, VM) ainda devem conseguir abrir.
        ren_ = SDL_CreateRenderer(win_, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!ren_) {
        error_ = SDL_GetError();
        return false;
    }
    SDL_RenderSetLogicalSize(ren_, w, h);

    tex_ = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, w, h);
    if (!tex_) {
        error_ = SDL_GetError();
        return false;
    }

    w_ = w;
    h_ = h;
    staging_.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0);
    return true;
}

void SdlDisplay::close() {
    if (tex_) SDL_DestroyTexture(tex_);
    if (ren_) SDL_DestroyRenderer(ren_);
    if (win_) SDL_DestroyWindow(win_);
    tex_ = nullptr;
    ren_ = nullptr;
    win_ = nullptr;
    if (SDL_WasInit(SDL_INIT_VIDEO)) SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

void SdlDisplay::present(const Color* px, std::int16_t y0, std::int16_t h) noexcept {
    if (!tex_ || y0 < 0 || h <= 0 || y0 + h > h_) return;
    // Acumula as bandas; a subida para a GPU acontece uma vez, em end_frame.
    std::memcpy(staging_.data() + static_cast<std::size_t>(y0) * static_cast<std::size_t>(w_), px,
                static_cast<std::size_t>(w_) * static_cast<std::size_t>(h) * sizeof(Color));
}

void SdlDisplay::end_frame() noexcept {
    if (!tex_ || !ren_) return;
    SDL_UpdateTexture(tex_, nullptr, staging_.data(), w_ * static_cast<int>(sizeof(Color)));
    SDL_RenderClear(ren_);
    SDL_RenderCopy(ren_, tex_, nullptr, nullptr);
    SDL_RenderPresent(ren_);
}

void SdlDisplay::set_title(const char* t) {
    if (win_) SDL_SetWindowTitle(win_, t);
}

}  // namespace e3d::sdl2

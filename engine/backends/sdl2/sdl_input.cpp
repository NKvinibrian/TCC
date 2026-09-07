#include "sdl_input.hpp"

#include <SDL.h>

namespace e3d::sdl2 {

void SdlInput::poll(hal::InputState& out) noexcept {
    out.pause = false;

    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT) {
            out.quit = true;
        } else if (ev.type == SDL_KEYDOWN && ev.key.repeat == 0) {
            if (ev.key.keysym.sym == SDLK_ESCAPE || ev.key.keysym.sym == SDLK_q) out.quit = true;
            if (ev.key.keysym.sym == SDLK_SPACE) out.pause = true;
        }
    }

    // Eixos lidos do estado do teclado, não dos eventos: enquanto a tecla estiver
    // pressionada o movimento é contínuo, independente da taxa de repetição do SO.
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    out.axis_x = static_cast<float>(k[SDL_SCANCODE_RIGHT] - k[SDL_SCANCODE_LEFT]);
    out.axis_y = static_cast<float>(k[SDL_SCANCODE_DOWN] - k[SDL_SCANCODE_UP]);
    out.zoom   = static_cast<float>(k[SDL_SCANCODE_EQUALS] - k[SDL_SCANCODE_MINUS]);
}

}  // namespace e3d::sdl2

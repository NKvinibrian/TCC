// backends/headless/ppm.hpp — leitura e escrita de PPM (P6) para testes golden.
//
// PPM binário porque é trivial de escrever sem dependências e abre em qualquer
// visualizador — quando um teste golden falha, dá para simplesmente olhar a
// imagem. A conversão 565 -> 888 é a de core/color.hpp, e só ela, para que
// gravar e comparar nunca divirjam.
//
// Host apenas. Nada disto vai para o ESP32.
#pragma once

#include <cstdint>
#include <vector>

#include "e3d/core/color.hpp"

namespace e3d::headless {

bool save_ppm(const char* path, const Color* px, int w, int h);

// Devolve false se o arquivo não existir ou não for um P6 válido.
// `out` recebe w*h pixels já convertidos de volta para RGB565.
bool load_ppm(const char* path, std::vector<Color>& out, int& w, int& h);

}  // namespace e3d::headless

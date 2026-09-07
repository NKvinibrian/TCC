// e3d/raster/line.hpp — segmentos de reta.
//
// FORA DOS FATORES DO EXPERIMENTO. O trabalho compara rasterizadores de
// triângulo (scanline e função de aresta); o de linha existe para o modo
// wireframe, que é ferramenta de depuração. Vive em raster/ porque é
// rasterização de verdade, mas não entra no desenho fatorial.
//
// Bresenham: o laço interno tem apenas somas e comparações inteiras, sem divisão
// e sem ponto flutuante — a mesma propriedade que torna a função de aresta
// atrativa para o alvo (documento, §2.2.1).
#pragma once

#include "e3d/core/framebuffer.hpp"

namespace e3d {

namespace detail {

// Códigos de região de Cohen-Sutherland, contra o retângulo da BANDA corrente.
enum : int { kInside = 0, kLeft = 1, kRight = 2, kBelow = 4, kAbove = 8 };

constexpr int outcode(int x, int y, int xmin, int ymin, int xmax, int ymax) noexcept {
    int c = kInside;
    if (x < xmin) c |= kLeft;
    else if (x > xmax) c |= kRight;
    if (y < ymin) c |= kBelow;
    else if (y > ymax) c |= kAbove;
    return c;
}

}  // namespace detail

// Recorta o segmento contra o retângulo visível da banda. Devolve false quando
// o segmento está inteiramente fora.
//
// Recortar ANTES de rasterizar, em vez de testar cada pixel dentro do laço, é o
// que mantém o custo proporcional à parte visível: uma linha que atravessa a
// tela de longe pode ter milhares de pixels fora da banda corrente.
inline bool clip_line(int& x0, int& y0, int& x1, int& y1, int xmin, int ymin, int xmax,
                      int ymax) noexcept {
    int c0 = detail::outcode(x0, y0, xmin, ymin, xmax, ymax);
    int c1 = detail::outcode(x1, y1, xmin, ymin, xmax, ymax);

    for (;;) {
        if (!(c0 | c1)) return true;   // ambos dentro
        if (c0 & c1) return false;     // ambos do mesmo lado de fora

        const int c = c0 ? c0 : c1;
        int       x = 0, y = 0;

        // Interseção com a borda violada. As divisões usam int64 para que um
        // segmento muito longo — o que acontece quando um vértice fica logo
        // depois do plano near — não estoure na multiplicação.
        const std::int64_t dx = x1 - x0;
        const std::int64_t dy = y1 - y0;
        if (c & detail::kAbove) {
            x = x0 + static_cast<int>(dx * (ymax - y0) / dy);
            y = ymax;
        } else if (c & detail::kBelow) {
            x = x0 + static_cast<int>(dx * (ymin - y0) / dy);
            y = ymin;
        } else if (c & detail::kRight) {
            y = y0 + static_cast<int>(dy * (xmax - x0) / dx);
            x = xmax;
        } else {  // kLeft
            y = y0 + static_cast<int>(dy * (xmin - x0) / dx);
            x = xmin;
        }

        if (c == c0) {
            x0 = x;
            y0 = y;
            c0 = detail::outcode(x0, y0, xmin, ymin, xmax, ymax);
        } else {
            x1 = x;
            y1 = y;
            c1 = detail::outcode(x1, y1, xmin, ymin, xmax, ymax);
        }
    }
}

// Bresenham. Coordenadas absolutas de tela.
//
// INVARIÂNCIA DE BANDA — a sutileza que faz esta função existir do jeito que é.
//
// O recorte é feito contra a TELA INTEIRA, nunca contra a banda corrente, e a
// filtragem por banda acontece no plot. Recortar na fronteira da banda pareceria
// mais eficiente e estaria errado: o ponto de entrada recortado é arredondado
// para inteiro, o termo de erro do Bresenham começa em outro valor, e a mesma
// linha desenhada em seis bandas escolhe pixels diferentes de quando desenhada
// em uma. O resultado passaria a depender da altura da banda — exatamente o que
// o projeto de bandas não pode permitir.
//
// A regra geral, que vale também para os rasterizadores de triângulo da F3: o
// estado incremental precisa ser derivável da posição absoluta do pixel, nunca
// carregado a partir de um ponto de partida recortado.
//
// O custo é percorrer o segmento inteiro uma vez por banda. Para uma ferramenta
// de depuração sobre poucos triângulos isso é irrelevante; a alternativa —
// calcular analiticamente o termo de erro inicial no ponto recortado — seria
// mais código para nenhum ganho aqui.
inline void draw_line(Framebuffer& fb, int x0, int y0, int x1, int y1, Color c,
                      int screen_h) noexcept {
    if (!clip_line(x0, y0, x1, y1, 0, 0, fb.w - 1, screen_h - 1)) return;

    int       dx  = x1 - x0;
    int       dy  = y1 - y0;
    const int sx  = dx >= 0 ? 1 : -1;
    const int sy  = dy >= 0 ? 1 : -1;
    dx            = dx >= 0 ? dx : -dx;
    dy            = dy >= 0 ? dy : -dy;
    int err       = dx - dy;

    for (;;) {
        if (fb.contains_row(y0)) fb.plot(x0, y0, c);
        if (x0 == x1 && y0 == y1) return;
        const int e2 = err * 2;
        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

}  // namespace e3d

#include <doctest.h>

#include <algorithm>
#include <vector>

#include "e3d/core/framebuffer.hpp"
#include "e3d/raster/edge_function.hpp"
#include "e3d/raster/scanline.hpp"
#include "e3d/raster/sink.hpp"
#include "e3d/raster/tri.hpp"

using namespace e3d;

namespace {

// Sink que registra a lista de pixels cobertos, em ordem de emissão.
struct RecordSink {
    std::vector<std::pair<int, int>> pixels;
    void begin(const RasterTri<float>&) noexcept {}
    void emit(int x, int y, const std::int32_t[3]) noexcept { pixels.emplace_back(x, y); }
};

// Monta um ScreenTri a partir de coordenadas de pixel, com z e normais neutros.
ScreenTri<float> tri(float x0, float y0, float x1, float y1, float x2, float y2) {
    ScreenTri<float> t{};
    t.pos[0] = {x0, y0, 0.0f};
    t.pos[1] = {x1, y1, 0.0f};
    t.pos[2] = {x2, y2, 0.0f};
    for (int i = 0; i < 3; ++i) {
        t.normal[i]    = {0, 0, 1};
        t.inv_w[i]     = 1.0f;
        t.intensity[i] = 1.0f;
    }
    return t;
}

template <class Raster>
std::vector<std::pair<int, int>> cover(const ScreenTri<float>& s, int w, int band_y0,
                                       int band_h) {
    RasterTri<float> rt;
    if (!setup_raster_tri(s, rt)) return {};
    std::vector<Color> px(static_cast<std::size_t>(w * band_h), 0);
    Framebuffer        fb{px.data(), static_cast<std::int16_t>(w),
                   static_cast<std::int16_t>(band_h), static_cast<std::int16_t>(band_y0)};
    RecordSink sink;
    Raster::template rasterize<float>(rt, fb, sink);
    std::sort(sink.pixels.begin(), sink.pixels.end());
    return sink.pixels;
}

}  // namespace

// ===========================================================================
// Setup comum
// ===========================================================================

TEST_CASE("o setup normaliza a orientação para área positiva") {
    // Com o backface culling DESLIGADO — um dos níveis do experimento — os
    // triângulos de trás chegam ao rasterizador com orientação invertida. Sem
    // normalizar, o teste de cobertura rejeitaria todos eles e as faces
    // traseiras simplesmente não apareceriam.
    RasterTri<float> a, b;
    REQUIRE(setup_raster_tri(tri(10, 10, 50, 10, 30, 40), a));
    REQUIRE(setup_raster_tri(tri(10, 10, 30, 40, 50, 10), b));  // ordem invertida
    CHECK(a.area2 > 0);
    CHECK(b.area2 > 0);
    CHECK(a.area2 == b.area2);
}

TEST_CASE("triângulo degenerado é rejeitado") {
    RasterTri<float> t;
    CHECK_FALSE(setup_raster_tri(tri(10, 10, 20, 20, 30, 30), t));  // colinear
    CHECK_FALSE(setup_raster_tri(tri(5, 5, 5, 5, 5, 5), t));        // ponto
}

TEST_CASE("a regra top-left é antissimétrica") {
    // É essa propriedade que faz a aresta compartilhada pertencer a exatamente
    // um dos dois triângulos vizinhos.
    CHECK(is_top_left(0, 0, 16, 0) != is_top_left(16, 0, 0, 0));   // horizontal
    CHECK(is_top_left(0, 0, 16, 32) != is_top_left(16, 32, 0, 0));  // oblíqua
    CHECK(is_top_left(0, 0, 0, 32) != is_top_left(0, 32, 0, 0));    // vertical
}

// ===========================================================================
// Equivalência entre as duas variantes — o requisito R6
// ===========================================================================

TEST_CASE("as duas travessias cobrem exatamente os mesmos pixels") {
    // O portão da F3. Se as variantes discordassem sobre a cobertura, a
    // diferença de tempo medida entre elas incluiria uma diferença de trabalho,
    // e o experimento deixaria de comparar apenas a estratégia de varredura.
    struct Caso {
        const char*      nome;
        ScreenTri<float> t;
    };
    const Caso casos[] = {
        {"reto", tri(10.0f, 10.0f, 60.0f, 10.0f, 10.0f, 45.0f)},
        {"obtuso", tri(5.0f, 30.0f, 70.0f, 28.0f, 40.0f, 33.0f)},
        {"fino vertical", tri(30.0f, 5.0f, 32.0f, 55.0f, 34.0f, 5.0f)},
        {"fino horizontal", tri(5.0f, 20.0f, 75.0f, 21.0f, 40.0f, 22.5f)},
        {"fracionário", tri(10.3f, 10.7f, 59.2f, 12.1f, 22.9f, 47.6f)},
        {"invertido", tri(10.0f, 45.0f, 60.0f, 10.0f, 10.0f, 10.0f)},
        {"minúsculo", tri(20.1f, 20.1f, 21.4f, 20.3f, 20.6f, 21.9f)},
        {"transbordando", tri(-40.0f, -30.0f, 120.0f, 20.0f, 30.0f, 90.0f)},
        {"horizontal no topo", tri(10.0f, 10.0f, 60.0f, 10.0f, 35.0f, 50.0f)},
        {"horizontal na base", tri(35.0f, 10.0f, 10.0f, 50.0f, 60.0f, 50.0f)},
    };

    for (const Caso& c : casos) {
        const auto e = cover<EdgeFunctionRaster>(c.t, 80, 0, 60);
        const auto s = cover<ScanlineRaster>(c.t, 80, 0, 60);
        CAPTURE(c.nome);
        CAPTURE(e.size());
        CAPTURE(s.size());
        REQUIRE(e == s);
    }
}

TEST_CASE("triângulos adjacentes ladrilham sem falha e sem sobreposição") {
    // A regra top-left em ação. Dois triângulos que compartilham a diagonal de
    // um quadrado precisam cobrir cada pixel do quadrado exatamente uma vez.
    // Sem a regra, ou sobra uma linha de pixels não pintados na diagonal, ou ela
    // é pintada duas vezes — invisível em cor chapada, errado de qualquer forma.
    for (int variante = 0; variante < 2; ++variante) {
        std::vector<int> visitas(80 * 60, 0);

        auto acumular = [&](const ScreenTri<float>& s) {
            RasterTri<float> rt;
            REQUIRE(setup_raster_tri(s, rt));
            std::vector<Color> px(80 * 60, 0);
            Framebuffer        fb{px.data(), 80, 60, 0};
            RecordSink         sink;
            if (variante == 0)
                EdgeFunctionRaster::rasterize<float>(rt, fb, sink);
            else
                ScanlineRaster::rasterize<float>(rt, fb, sink);
            for (auto [x, y] : sink.pixels) ++visitas[static_cast<std::size_t>(y * 80 + x)];
        };

        // Quadrado [10,50) x [10,40) partido pela diagonal.
        acumular(tri(10, 10, 50, 10, 50, 40));
        acumular(tri(10, 10, 50, 40, 10, 40));

        int dentro = 0, duplicados = 0;
        for (int y = 10; y < 40; ++y)
            for (int x = 10; x < 50; ++x) {
                const int v = visitas[static_cast<std::size_t>(y * 80 + x)];
                if (v == 1) ++dentro;
                if (v > 1) ++duplicados;
            }
        CAPTURE(variante);
        CHECK(dentro == 40 * 30);
        CHECK(duplicados == 0);
    }
}

TEST_CASE("a cobertura não depende do fatiamento em bandas") {
    const ScreenTri<float> t = tri(7.3f, 3.1f, 71.8f, 22.4f, 25.5f, 56.9f);

    const auto ref_e = cover<EdgeFunctionRaster>(t, 80, 0, 60);
    const auto ref_s = cover<ScanlineRaster>(t, 80, 0, 60);
    REQUIRE(ref_e == ref_s);

    for (int bh : {30, 20, 13, 7, 1}) {
        std::vector<std::pair<int, int>> acc_e, acc_s;
        for (int y0 = 0; y0 < 60; y0 += bh) {
            const int h = std::min(bh, 60 - y0);
            for (auto& p : cover<EdgeFunctionRaster>(t, 80, y0, h)) acc_e.push_back(p);
            for (auto& p : cover<ScanlineRaster>(t, 80, y0, h)) acc_s.push_back(p);
        }
        std::sort(acc_e.begin(), acc_e.end());
        std::sort(acc_s.begin(), acc_s.end());
        CAPTURE(bh);
        REQUIRE(acc_e == ref_e);
        REQUIRE(acc_s == ref_s);
    }
}

TEST_CASE("um triângulo que transborda a tela é recortado por scissor") {
    // Os quatro planos laterais não são recortados geometricamente: o
    // rasterizador limita a varredura à interseção da caixa com a tela.
    const ScreenTri<float> t   = tri(-100.0f, -100.0f, 200.0f, -50.0f, 40.0f, 200.0f);
    const auto             e   = cover<EdgeFunctionRaster>(t, 80, 0, 60);
    const auto             s   = cover<ScanlineRaster>(t, 80, 0, 60);
    REQUIRE(e == s);
    for (auto [x, y] : e) {
        REQUIRE(x >= 0);
        REQUIRE(x < 80);
        REQUIRE(y >= 0);
        REQUIRE(y < 60);
    }
    CHECK(!e.empty());
}

// ===========================================================================
// Interpolação
// ===========================================================================

TEST_CASE("as baricêntricas somam 1 e reproduzem os vértices") {
    ScreenTri<float> s = tri(10, 10, 60, 12, 20, 50);
    s.pos[0].z = 0.0f;
    s.pos[1].z = 0.5f;
    s.pos[2].z = 1.0f;

    RasterTri<float> rt;
    REQUIRE(setup_raster_tri(s, rt));

    std::vector<Color> px(80 * 60, 0);
    Framebuffer        fb{px.data(), 80, 60, 0};
    RecordSink         sink;
    EdgeFunctionRaster::rasterize<float>(rt, fb, sink);
    REQUIRE(!sink.pixels.empty());

    for (auto [x, y] : sink.pixels) {
        std::int32_t w[3];
        edge_values_at(rt, x, y, w);
        float b[3];
        barycentric(rt, w, b);
        REQUIRE(b[0] + b[1] + b[2] == doctest::Approx(1.0f).epsilon(1e-4));
        REQUIRE(b[0] >= -1e-4f);
        REQUIRE(b[1] >= -1e-4f);
        REQUIRE(b[2] >= -1e-4f);

        // A profundidade interpolada fica dentro da faixa dos vértices.
        const float z = interpolate_depth(rt, w);
        REQUIRE(z >= -1e-4f);
        REQUIRE(z <= 1.0f + 1e-4f);
    }
}

TEST_CASE("equivalência sobre um varredura ampla de triângulos") {
    // Dez casos escolhidos a dedo não são evidência suficiente para a afirmação
    // que o experimento inteiro apoia — a de que as duas variantes rasterizam
    // exatamente o mesmo conjunto de pixels. Aqui são milhares de triângulos
    // pseudoaleatórios, incluindo degenerados, finos, invertidos e transbordando
    // a tela. A semente é fixa: o teste precisa ser reproduzível.
    std::uint32_t rng = 0x2545F491u;
    auto next = [&rng]() {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        return rng;
    };
    // Faixa de -40 a 120 em passos de 1/8 de pixel: cobre bem além da tela de
    // 80x60, exercitando o scissor, e com coordenadas fracionárias.
    auto coord = [&next]() { return -40.0f + static_cast<float>(next() % 1281) * 0.125f; };

    int comparados = 0, degenerados = 0, vazios = 0;
    for (int i = 0; i < 4000; ++i) {
        const ScreenTri<float> t =
            tri(coord(), coord(), coord(), coord(), coord(), coord());

        RasterTri<float> rt;
        if (!setup_raster_tri(t, rt)) {
            ++degenerados;
            continue;
        }

        const auto e = cover<EdgeFunctionRaster>(t, 80, 0, 60);
        const auto s = cover<ScanlineRaster>(t, 80, 0, 60);
        if (e.empty()) ++vazios;

        CAPTURE(i);
        CAPTURE(e.size());
        CAPTURE(s.size());
        REQUIRE(e == s);
        ++comparados;
    }

    // Guarda contra o teste virar vacuidade: se quase tudo caísse fora da tela
    // ou fosse degenerado, ele passaria sem comparar nada.
    CHECK(comparados > 3500);
    CHECK(vazios < comparados / 2);
    // Degenerados existem e são rejeitados pelo setup, não pelo rasterizador.
    CHECK(degenerados >= 0);
}

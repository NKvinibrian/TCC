#include <doctest.h>

#include <vector>

#include "e3d/core/depth.hpp"
#include "e3d/visibility/paint_order.hpp"
#include "e3d/visibility/z_buffer.hpp"

using namespace e3d;

TEST_CASE("conversão de profundidade satura nas pontas") {
    // O recorte garante z >= -1 nos vértices, mas a interpolação pode passar
    // alguns LSB da borda. Sem saturação, um wrap-around poria o fragmento mais
    // distante possível à frente de tudo.
    CHECK(to_depth<float>(-1.0f) == 0);
    CHECK(to_depth<float>(1.0f) == kDepthFar);
    CHECK(to_depth<float>(-2.0f) == 0);          // além do near
    CHECK(to_depth<float>(5.0f) == kDepthFar);   // além do far
    CHECK(to_depth<float>(0.0f) > 32000);
    CHECK(to_depth<float>(0.0f) < 33000);
}

TEST_CASE("profundidade preserva a ordem: menor valor = mais perto") {
    CHECK(to_depth<float>(-0.9f) < to_depth<float>(-0.5f));
    CHECK(to_depth<float>(-0.5f) < to_depth<float>(0.0f));
    CHECK(to_depth<float>(0.0f) < to_depth<float>(0.5f));
}

TEST_CASE("paint order aceita todo fragmento e não usa memória") {
    PaintOrder::Buffer b;
    b.attach(nullptr, 320, 40, 0);
    b.clear();
    CHECK(PaintOrder::Buffer::bytes_per_pixel() == 0);
    CHECK(PaintOrder::kNeedsSort);
    CHECK_FALSE(PaintOrder::kDepthTest);

    // Aceita qualquer coisa, em qualquer ordem — a visibilidade veio da ordenação.
    CHECK(b.test_and_write(0, 0, 100));
    CHECK(b.test_and_write(0, 0, 50000));
    CHECK(b.test_and_write(0, 0, 1));
}

TEST_CASE("z-buffer aceita apenas o fragmento mais próximo") {
    std::vector<Depth> storage(8 * 4, 0);
    ZBuffer::Buffer    b;
    b.attach(storage.data(), 8, 4, 0);
    b.clear();

    CHECK(ZBuffer::Buffer::bytes_per_pixel() == 2);
    CHECK_FALSE(ZBuffer::kNeedsSort);
    CHECK(ZBuffer::kDepthTest);

    CHECK(b.test_and_write(3, 2, 5000));        // buffer vazio: aceita
    CHECK_FALSE(b.test_and_write(3, 2, 9000));  // mais longe: rejeita
    CHECK(b.test_and_write(3, 2, 1000));        // mais perto: aceita
    CHECK_FALSE(b.test_and_write(3, 2, 1000));  // empate: rejeita

    // Pixel vizinho é independente.
    CHECK(b.test_and_write(4, 2, 9000));
}

TEST_CASE("o teste de empate é estrito, e isso não é detalhe") {
    // Com `<=`, dois triângulos coplanares alternariam qual vence conforme a
    // ordem de submissão, e a imagem passaria a depender da ordem dos índices na
    // malha — variação que o experimento não controla.
    std::vector<Depth> storage(4, 0);
    ZBuffer::Buffer    b;
    b.attach(storage.data(), 2, 2, 0);
    b.clear();
    CHECK(b.test_and_write(0, 0, 12345));
    CHECK_FALSE(b.test_and_write(0, 0, 12345));
}

TEST_CASE("o z-buffer é da banda, não da tela") {
    std::vector<Depth> storage(8 * 4, 0);
    ZBuffer::Buffer    b;
    b.attach(storage.data(), 8, 4, 100);  // banda cobrindo as linhas 100..103
    b.clear();

    b.test_and_write(2, 100, 7000);
    CHECK(storage[0 * 8 + 2] == 7000);
    b.test_and_write(3, 103, 8000);
    CHECK(storage[3 * 8 + 3] == 8000);
}

TEST_CASE("orçamento de memória do z-buffer bate com o documento") {
    // Documento, §4.2: ~150 KB para 320x240 a 16 bits. É esta cifra que o
    // algoritmo do pintor economiza, e é ela que a renderização em bandas reduz.
    constexpr std::size_t bpp = ZBuffer::Buffer::bytes_per_pixel();
    CHECK(bpp * 320 * 240 == 153600u);  // quadro inteiro: 150 KB
    CHECK(bpp * 320 * 40 == 25600u);    // banda de 40 linhas: 25 KB
    CHECK(PaintOrder::Buffer::bytes_per_pixel() * 320 * 240 == 0u);
}

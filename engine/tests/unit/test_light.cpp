#include <doctest.h>

#include "e3d/core/color.hpp"
#include "e3d/shade/light.hpp"

using namespace e3d;
using V3 = Vec3<float>;

TEST_CASE("modulate: identidade em 256, preto em 0") {
    const Color c = rgb(200, 100, 50);
    CHECK(modulate(c, 256) == c);
    CHECK(modulate(c, 0) == 0);
    CHECK(modulate(color::kWhite, 256) == color::kWhite);
    CHECK(modulate(color::kBlack, 256) == 0);
}

TEST_CASE("modulate satura por canal em vez de estourar") {
    // É essa saturação que permite ao modelo de iluminação devolver valores
    // acima de 1: um realce especular satura o canal, não dá a volta.
    CHECK(modulate(color::kWhite, 1024) == color::kWhite);
    CHECK(modulate(rgb(255, 0, 0), 2000) == rgb(255, 0, 0));
    // E intensidade negativa vira preto, não lixo.
    CHECK(modulate(color::kWhite, -50) == 0);
}

TEST_CASE("modulate escurece monotonicamente") {
    const Color c = color::kWhite;
    Color anterior = modulate(c, 256);
    for (int q = 240; q >= 0; q -= 16) {
        const Color agora = modulate(c, q);
        REQUIRE(agora <= anterior);
        anterior = agora;
    }
}

TEST_CASE("ambiente sozinho ilumina uniformemente") {
    Lighting<float> l{};
    l.ambient = 0.3f;
    l.count   = 0;
    // Sem fontes, a normal e a posição não importam.
    CHECK(illuminate(l, V3{0, 0, -5}, V3{0, 0, 1}) == doctest::Approx(0.3f));
    CHECK(illuminate(l, V3{3, 2, -9}, V3{1, 0, 0}) == doctest::Approx(0.3f));
}

TEST_CASE("a componente difusa segue o cosseno do ângulo") {
    Lighting<float> l{};
    l.ambient   = 0.0f;
    l.count     = 1;
    l.shininess = 0;
    l.lights[0] = {V3{0, 0, 1}, 1.0f};  // luz vinda de +Z

    const V3 p{0, 0, -5};
    // Normal apontando para a luz: cos 0 = 1.
    CHECK(illuminate(l, p, V3{0, 0, 1}) == doctest::Approx(1.0f));
    // 60 graus: cos 60 = 0,5.
    CHECK(illuminate(l, p, normalize(V3{0.8660254f, 0, 0.5f})) == doctest::Approx(0.5f));
    // 90 graus: rasante, contribuição nula.
    CHECK(illuminate(l, p, V3{1, 0, 0}) == doctest::Approx(0.0f));
}

TEST_CASE("max(0, .) descarta fontes atrás da superfície") {
    // Documento, §2.3.1: produtos escalares negativos correspondem a ângulos
    // maiores que 90 graus. Ignorá-los evita contribuições sem sentido físico —
    // sem o clamp, uma luz por trás ESCURECERIA a superfície abaixo do ambiente.
    Lighting<float> l{};
    l.ambient   = 0.2f;
    l.count     = 1;
    l.shininess = 0;
    l.lights[0] = {V3{0, 0, 1}, 1.0f};

    const float atras = illuminate(l, V3{0, 0, -5}, V3{0, 0, -1});
    CHECK(atras == doctest::Approx(0.2f));  // só o ambiente
    CHECK(atras >= 0.2f);
}

TEST_CASE("o especular concentra o realce conforme o expoente") {
    Lighting<float> l{};
    l.ambient   = 0.0f;
    l.count     = 1;
    l.lights[0] = {V3{0, 0, 1}, 1.0f};

    const V3 p{0, 0, -5};   // observador na origem, olhando -Z
    const V3 n{0, 0, 1};    // normal para a câmera: reflexo alinhado com a visão

    l.shininess = 0;
    const float sem = illuminate(l, p, n);
    l.shininess = 16;
    const float com = illuminate(l, p, n);
    // No alinhamento perfeito o especular vale 1 e soma à difusa.
    CHECK(com == doctest::Approx(sem + 1.0f));

    // Fora do alinhamento, expoente maior estreita o realce.
    const V3    obliqua = normalize(V3{0.5f, 0, 0.866f});
    l.shininess         = 4;
    const float largo   = illuminate(l, p, obliqua);
    l.shininess         = 64;
    const float estreito = illuminate(l, p, obliqua);
    CHECK(estreito < largo);
}

TEST_CASE("ipow bate com multiplicação repetida") {
    // Exponenciação binária: log2(n) multiplicações. Um erro aqui produziria
    // realces com formato errado, difícil de atribuir à causa.
    for (int n : {0, 1, 2, 3, 4, 5, 8, 16, 17, 64}) {
        float ref = 1.0f;
        for (int i = 0; i < n; ++i) ref *= 0.75f;
        CAPTURE(n);
        REQUIRE(detail::ipow(0.75f, n) == doctest::Approx(ref).epsilon(1e-5));
    }
}

TEST_CASE("iluminação neutra é identidade") {
    // Usada pelos testes de geometria e visibilidade, que não querem a
    // iluminação como variável.
    const Lighting<float> l = neutral_lighting<float>();
    CHECK(illuminate(l, V3{1, 2, -7}, V3{0, 1, 0}) == doctest::Approx(1.0f));
    CHECK(modulate(rgb(180, 90, 40), 256) == rgb(180, 90, 40));
}

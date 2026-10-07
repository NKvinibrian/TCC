// app do ALVO — a mesma engine, no ESP32.
//
// Compare com apps/demo/main.cpp: a diferença é o backend e o laço externo.
// Geometria, rasterização, visibilidade, sombreamento e aritmética são
// literalmente o mesmo código, compilado para outra arquitetura.
//
// DOIS MODOS, um binário:
//
//   padrão      renderiza indefinidamente e reporta por segundo. É o modo de
//               inspeção visual, usado para conferir que a configuração desenha
//               o que deveria antes de medi-la.
//   -D E3D_BENCH  executa o protocolo do documento (§4.7) e emite CSV pela
//               serial: aquecimento descartado, uma volta completa de órbita
//               medida, uma linha por quadro, e para. Reinicializar a placa
//               repete a medição — que é o que o §4.7 pede entre repetições.
//   -D E3D_CHECKSUM  imprime o CRC-32 dos primeiros quadros e para. Os mesmos
//               números têm de sair de `e3d_demo --crc N` no host: é a
//               verificação de que a engine produz o MESMO quadro nas duas
//               plataformas. Não convive com E3D_BENCH — o cálculo custaria
//               77 mil bytes de varredura por quadro dentro da região medida.
#include <Arduino.h>

#include <esp_heap_caps.h>

#include "e3d/config.hpp"
#include "e3d/core/band_renderer.hpp"
#include "e3d/math/fixed.hpp"
#include "e3d/dev/checksum.hpp"
#include "e3d/pipeline/renderer.hpp"
#include "e3d/scenes/registry.hpp"
#include "e3d/shade/light.hpp"
#include "esp32/esp_clock.hpp"
#include "esp32/tft_display.hpp"

using S    = e3d::Config::Scalar;
using Cena = e3d::scenes::Scene<S, e3d::scenes::kSelected>;

namespace {

constexpr std::int16_t kW    = 320;
constexpr std::int16_t kH    = 240;
constexpr std::int16_t kBand = e3d::Config::kBandHeight;

// O z-buffer só existe quando a política de visibilidade o exige.
//
// NÃO É MICRO-OTIMIZAÇÃO: o pico de SRAM é métrica do experimento (§4.5.2), e
// os 25 KB do buffer de profundidade são justamente a diferença que o fator
// "Visibilidade" deve mostrar. Se o binário do paint order reservasse o buffer
// mesmo sem usá-lo, a métrica de memória seria idêntica nas duas variantes e a
// comparação central do trabalho não mediria nada.
constexpr bool        kUsaZ    = e3d::Config::Visibility::kDepthTest;
constexpr std::size_t kDepthN  = kUsaZ ? static_cast<std::size_t>(kW) * kBand : 1;

// Dois buffers de banda: enquanto um viaja pelo barramento por DMA, o outro é
// rasterizado. Custa 25 KB e vale quase o dobro de quadros por segundo.
#if defined(E3D_SEM_DMA)
constexpr bool kUsaDma = false;
#else
constexpr bool kUsaDma = true;
#endif

// Todos os buffers ESTÁTICOS: com arrays estáticos o custo é conhecido em tempo
// de compilação e auditável no mapa de memória, em vez de depender do estado do
// heap (R4, e §2.6 sobre alocação dinâmica em embarcados).
e3d::Color g_band_a[static_cast<std::size_t>(kW) * kBand];
#if !defined(E3D_SEM_DMA)
e3d::Color g_band_b[static_cast<std::size_t>(kW) * kBand];
#endif
e3d::Depth           g_depth[kDepthN];
e3d::CameraVertex<S> g_verts[Cena::kVertices];

// Intensidade por vértice: só o sombreamento de Gouraud a guarda, entre o
// estágio de vértices e a montagem dos triângulos. Pela mesma razão do z-buffer,
// o binário do sombreamento plano não a reserva — os bytes por vértice são parte
// do custo de memória que o fator "Sombreamento" deve mostrar.
constexpr bool        kPorVertice = e3d::Config::Shader::kPerVertex;
constexpr std::size_t kIntenN     = kPorVertice ? static_cast<std::size_t>(Cena::kVertices) : 1;
S                     g_inten[kIntenN];

// CAPACIDADE DO BUFFER DE TRIÂNGULOS: exatamente a contagem da malha.
//
// O recorte pode, em geral, transformar um triângulo em até seis, e reservar
// para o pior caso custaria 381 KB na cena-modelo — mais do que a SRAM inteira
// do chip. A trajetória do experimento, porém, é fixa e conhecida (§4.6), e
// varrer a órbita completa das quatro cenas no host, nas duas aritméticas e com
// culling ligado e desligado, mostra que NENHUM triângulo chega a ser dividido:
// o pico de emitidos é sempre igual ao de sobreviventes. A câmera nunca se
// aproxima do plano near e a banda de guarda absorve o recorte lateral.
//
// O contador de estouro vai no CSV de toda medição: se a suposição falhar em
// alguma configuração, a linha correspondente denuncia, em vez de a imagem
// mudar em silêncio.
e3d::ScreenTri<S> g_tris[Cena::kTriangles];

// Orçamento estático (F6). O limite NÃO é uma estimativa: o segmento
// dram0_0_seg do ESP32 tem 0x2c200 - 0xdb5c = 124.580 B (memory.ld do
// framework), e o runtime do Arduino mais o TFT_eSPI ocupam 22.180 B de .bss —
// medido, compilando a cena mínima. Restam 102.400 B para os buffers da engine.
//
// O teto abaixo é esse número. Ele é aferido em tempo de COMPILAÇÃO: uma
// configuração que não caiba falha o static_assert com uma mensagem, em vez de
// falhar no linker com "region dram0_0_seg overflowed", que foi como o problema
// apareceu da primeira vez. O heap não entra na conta: ele vive acima da marca
// de 176 KB da DRAM, fora deste segmento.
constexpr std::size_t kEstatico = sizeof(g_band_a) +
#if !defined(E3D_SEM_DMA)
                                  sizeof(g_band_b) +
#endif
                                  (kUsaZ ? sizeof(g_depth) : 0) + sizeof(g_verts) +
                                  (kPorVertice ? sizeof(g_inten) : 0) + sizeof(g_tris);
constexpr std::size_t kOrcamento = 102400;
static_assert(kEstatico <= kOrcamento,
              "orçamento estático de SRAM estourado — reduza E3D_BAND_H ou a cena");

e3d::esp32::TftDisplay g_display;
e3d::esp32::EspClock   g_clock;

// --- protocolo de medição (§4.7) --------------------------------------------
//
// Contado em QUADROS, não em segundos, e a diferença é deliberada. O documento
// especifica 5 s de aquecimento e 30 s de coleta; com janelas de tempo, uma
// configuração rápida percorreria mais órbitas que uma lenta e as duas seriam
// medidas sobre trechos diferentes da trajetória — exatamente o que o §4.6
// proíbe ao exigir trajetória idêntica. Em quadros, toda configuração renderiza
// o MESMO conjunto de quadros; o que varia é o tempo, que é o que se mede.
constexpr int kAquecimento = 128;                        // 1/4 de volta, descartado
constexpr int kColeta      = e3d::scenes::kOrbitFrames;  // uma volta completa

#if defined(E3D_CHECKSUM)
constexpr int kQuadrosCrc = 8;
#endif

long          g_frame     = 0;
std::uint64_t g_t_geo     = 0;
std::uint64_t g_t_draw    = 0;
std::uint64_t g_t_present = 0;
long          g_win       = 0;
std::uint64_t g_t_report  = 0;
unsigned      g_heap_ini  = 0;
bool          g_fim       = false;

void cabecalho() {
    Serial.println();
    Serial.println("#e3d-inicio");
    Serial.printf("#cfg escalar=%s raster=%s vis=%s shade=%s cull=%d banda=%d cena=%s dma=%d\n",
                  e3d::Config::scalar_name(), e3d::Config::raster_name(),
                  e3d::Config::visibility_name(),
                  e3d::Config::shader_name(), static_cast<int>(e3d::Config::kBackfaceCull),
                  static_cast<int>(kBand), Cena::name(), static_cast<int>(kUsaDma));
    Serial.printf("#cena vertices=%d triangulos=%d\n", Cena::kVertices, Cena::kTriangles);
    Serial.printf("#mem estatico=%u bandas=%u z=%u vertices=%u intensidade=%u triangulos=%u "
                  "heap_livre=%u\n",
                  static_cast<unsigned>(kEstatico),
#if defined(E3D_SEM_DMA)
                  static_cast<unsigned>(sizeof(g_band_a)),
#else
                  static_cast<unsigned>(sizeof(g_band_a) + sizeof(g_band_b)),
#endif
                  static_cast<unsigned>(kUsaZ ? sizeof(g_depth) : 0),
                  static_cast<unsigned>(sizeof(g_verts)),
                  static_cast<unsigned>(kPorVertice ? sizeof(g_inten) : 0),
                  static_cast<unsigned>(sizeof(g_tris)),
                  g_heap_ini);
}

}  // namespace

void setup() {
    Serial.begin(115200);
    delay(300);

    g_heap_ini = static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_8BIT));
    g_display.open(kW, kH, kUsaDma);

    cabecalho();
#if defined(E3D_CHECKSUM)
    Serial.printf("#crc escalar=%s raster=%s vis=%s shade=%s cull=%d banda=%d\n",
                  e3d::Config::scalar_name(), e3d::Config::raster_name(),
                  e3d::Config::visibility_name(), e3d::Config::shader_name(),
                  static_cast<int>(e3d::Config::kBackfaceCull), static_cast<int>(kBand));
#elif defined(E3D_BENCH)
    Serial.printf("#protocolo aquecimento=%d coleta=%d\n", kAquecimento, kColeta);
    Serial.println("#csv quadro,geometria_us,desenho_us,apresentacao_us,submetidos,cortados,"
                   "rasterizados,estouro");
#else
    Serial.println("#modo visual — reinicie com -D E3D_BENCH para medir");
#endif
    g_t_report = g_clock.micros();
}

void loop() {
    if (g_fim) {
        delay(1000);
        return;
    }

    // Trajetória determinística pelo NÚMERO DO QUADRO, nunca pelo relógio (R8):
    // duas execuções precisam ver exatamente a mesma cena.
#if defined(E3D_QUADRO_FIXO)
    const int f = E3D_QUADRO_FIXO;  // diagnóstico: cena congelada
#else
    const int f = static_cast<int>(g_frame);
#endif
    // TERCEIRA PARCELA DO QUADRO: o estágio geométrico. Câmera, transformação,
    // iluminação, recorte, backface culling e — com o algoritmo do pintor — a
    // ordenação rodam uma vez por quadro, em begin_frame, ANTES do laço de
    // faixas, e por isso fora do FrameStats que render_banded preenche. Sem esta
    // medição, o custo próprio do pintor, a iluminação por vértice do Gouraud e
    // a transformação em ponto fixo não entrariam em métrica nenhuma.
    const std::uint64_t t_geo0 = g_clock.micros();

    const S aspecto = e3d::ScalarTraits<S>::from_float(static_cast<float>(kW) / kH);
    const e3d::Camera<S> cam = e3d::scenes::camera<S, e3d::scenes::kSelected>(f, aspecto);
    const e3d::Mat4<S>   modelo = e3d::scenes::model<S, e3d::scenes::kSelected>(f);

    typename e3d::Renderer<e3d::Config>::Buffers b;
    b.vertices     = g_verts;
    b.triangles    = g_tris;
    b.tri_capacity = static_cast<int>(sizeof(g_tris) / sizeof(g_tris[0]));
    b.depth        = kUsaZ ? g_depth : nullptr;
    b.intensity    = kPorVertice ? g_inten : nullptr;

    e3d::Renderer<e3d::Config> renderer(b);
    e3d::RenderStats           stats;
    e3d::FrameStats            fs;

    renderer.begin_frame(Cena::mesh(), cam.view() * modelo, cam.projection(), kW, kH,
                         e3d::default_lighting<S>(), stats);
    const std::uint64_t geo_us = g_clock.micros() - t_geo0;

#if defined(E3D_SEM_DMA)
    const e3d::BandBuffers bufs{g_band_a};
#else
    const e3d::BandBuffers bufs{g_band_a, g_band_b};
#endif
#if defined(E3D_CHECKSUM)
    e3d::dev::Crc32 crc;
#endif
    e3d::render_banded(
        g_display, bufs, kBand,
        [&](e3d::Framebuffer& fb) {
            fb.clear(e3d::rgb(12, 14, 20));
            // MEDIÇÃO DE CONTROLE (-D E3D_SO_LIMPEZA): pula a rasterização, e o
            // tempo de desenho passa a ser só o que é constante entre as 32
            // configurações — a limpeza das faixas e o laço de bandas. A
            // geometria não entra aqui: ela roda antes do laço e tem parcela
            // própria (geo_us). Subtraia este tempo do de desenho de uma
            // configuração completa para obter o custo de rasterização,
            // visibilidade e sombreamento.
#if !defined(E3D_SO_LIMPEZA)
            renderer.draw_band(fb, stats,
                               [](e3d::Config::Shader& sh, const e3d::ScreenTri<S>& st) {
                                   sh.base = Cena::color(st.face);
                               });
#endif
#if defined(E3D_CHECKSUM)
            // As bandas saem em ordem de y, então concatená-las dá exatamente a
            // mesma sequência de bytes que o quadro inteiro do host.
            crc.update(fb.px, static_cast<std::size_t>(fb.w) * fb.h);
#endif
        },
        g_clock, fs);

    ++g_frame;

#if defined(E3D_CHECKSUM)
    (void)geo_us;  // o modo de verificação não mede tempo
    Serial.printf("%ld %08X\n", g_frame - 1, static_cast<unsigned>(crc.value()));
    if (g_frame >= kQuadrosCrc) {
        Serial.println("#e3d-fim");
        Serial.flush();
        g_fim = true;
    }
    return;
#endif

#if defined(E3D_BENCH)
    // A impressão fica FORA da região cronometrada. As duas parcelas do quadro
    // já foram medidas pelo relógio interno antes desta linha, então o custo da
    // serial não entra em nenhuma métrica — e a taxa de quadros do §4.5.2 é
    // derivada do tempo por quadro, não do relógio de parede.
    if (g_frame > kAquecimento) {
        Serial.printf("%ld,%lu,%lu,%lu,%d,%d,%d,%d\n", g_frame - kAquecimento - 1,
                      static_cast<unsigned long>(geo_us), static_cast<unsigned long>(fs.draw_us),
                      static_cast<unsigned long>(fs.present_us), stats.geometry.submitted,
                      stats.geometry.culled, stats.rasterized, stats.overflow);
    }
    if (g_frame >= kAquecimento + kColeta) {
        // Pico de SRAM = estático + o que o heap chegou a ceder. O monitor de
        // heap do ESP-IDF (§4.3) responde só pela segunda parcela; numa engine
        // que não aloca, é a primeira que domina — e é por isso que ela é
        // reportada aqui e não deduzida.
        const unsigned heap_min =
            static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT));
        Serial.printf("#fim quadros=%d estatico=%u heap_min=%u heap_pico_uso=%u\n", kColeta,
                      static_cast<unsigned>(kEstatico), heap_min,
                      g_heap_ini > heap_min ? g_heap_ini - heap_min : 0u);
        Serial.println("#e3d-fim");
        Serial.flush();
        g_fim = true;
    }
#else
    g_t_geo += geo_us;
    g_t_draw += fs.draw_us;
    g_t_present += fs.present_us;
    ++g_win;

    // Relatório a cada segundo. As parcelas do orçamento de 33 ms saem
    // SEPARADAS — no alvo, a de apresentação é a transferência SPI, e somá-las
    // esconderia o risco 1 exatamente onde ele importa.
    const std::uint64_t agora = g_clock.micros();
    if (agora - g_t_report >= 1000000ULL) {
        const double n = static_cast<double>(g_win);
        Serial.printf("%ld fps | geometria %.2f ms | desenho %.2f ms | apresentacao %.2f ms | "
                      "tri %d/%d | heap min %u\n",
                      g_win, g_t_geo / (n * 1000.0), g_t_draw / (n * 1000.0),
                      g_t_present / (n * 1000.0), stats.rasterized, stats.geometry.submitted,
                      (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT));
        g_t_report  = agora;
        g_t_geo     = 0;
        g_t_draw    = 0;
        g_t_present = 0;
        g_win       = 0;
    }
#endif
}

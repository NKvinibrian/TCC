// apps do ALVO — a mesma engine, no ESP32.
//
// Compare com apps/demo/main.cpp: a diferença é o backend e o laço externo.
// Geometria, rasterização, visibilidade, sombreamento e aritmética são
// literalmente o mesmo código, compilado para outra arquitetura.
#include <Arduino.h>

#include <esp_heap_caps.h>

#include "e3d/config.hpp"
#include "e3d/core/band_renderer.hpp"
#include "e3d/core/camera.hpp"
#include "e3d/dev/shapes.hpp"
#include "e3d/math/fixed.hpp"
#include "e3d/pipeline/renderer.hpp"
#include "e3d/shade/light.hpp"
#include "esp32/esp_clock.hpp"
#include "esp32/tft_display.hpp"

using S = e3d::Config::Scalar;

namespace {

constexpr std::int16_t kW    = 320;
constexpr std::int16_t kH    = 240;
constexpr std::int16_t kBand = e3d::Config::kBandHeight;

// Malha em .rodata: no ESP32 isso é flash mapeada, zero SRAM.
constexpr auto           kCubeData = e3d::dev::make_cube<S>(e3d::ScalarTraits<S>::one());
const e3d::MeshView<S>   kCube     = e3d::dev::view_of(kCubeData);

// Todos os buffers ESTÁTICOS. O documento pede o pico de SRAM como métrica
// (§4.5.2) e alocação dinâmica deve ser evitada em embarcados (§2.6); com
// arrays estáticos o custo é conhecido em tempo de compilação e auditável no
// mapa de memória, em vez de depender do estado do heap.
// Dois buffers de banda quando o DMA está ligado: enquanto um viaja pelo
// barramento, o outro é rasterizado. Custa 25 KB a mais e vale quase o dobro de
// quadros por segundo.
#if defined(E3D_SEM_DMA)
constexpr bool kUsaDma = false;
e3d::Color     g_band_a[kW * kBand];
#else
constexpr bool kUsaDma = true;
e3d::Color     g_band_a[kW * kBand];
e3d::Color     g_band_b[kW * kBand];
#endif
e3d::Depth              g_depth[kW * kBand];
e3d::CameraVertex<S>    g_verts[24];
e3d::ScreenTri<S>       g_tris[12 * e3d::kMaxTrisPerInput];

e3d::esp32::TftDisplay g_display;
e3d::esp32::EspClock   g_clock;

e3d::Color face_color(int face) noexcept {
    static constexpr e3d::Color kPal[6] = {
        e3d::rgb(220, 80, 70),  e3d::rgb(90, 190, 120), e3d::rgb(80, 130, 220),
        e3d::rgb(230, 180, 70), e3d::rgb(180, 100, 210), e3d::rgb(70, 200, 200)};
    return kPal[(face / 2) % 6];
}

long          g_frame     = 0;
std::uint64_t g_t_draw    = 0;
std::uint64_t g_t_present = 0;
long          g_win       = 0;
std::uint64_t g_t_report  = 0;

}  // namespace

void setup() {
    Serial.begin(115200);
    delay(300);

    g_display.open(kW, kH, kUsaDma);

    Serial.println();
    Serial.println("e3d — engine 3D por rasterizacao em software");
    Serial.printf("config: escalar=%s raster=%s vis=%s shade=%s cull=%d banda=%d\n",
                  e3d::Config::scalar_name(), e3d::Config::raster_name(),
                  e3d::Config::visibility_name(), e3d::Config::shader_name(),
                  static_cast<int>(e3d::Config::kBackfaceCull), kBand);

    // Orçamento de memória, estático e auditável (R4).
#if defined(E3D_SEM_DMA)
    const unsigned bandas_b = 0;
#else
    const unsigned bandas_b = (unsigned)sizeof(g_band_b);
#endif
    Serial.printf("dma=%d\n", (int)kUsaDma);
    Serial.printf("estatico: banda=%u+%u B  z=%u B  vertices=%u B  triangulos=%u B  total=%u B\n",
                  (unsigned)sizeof(g_band_a), bandas_b, (unsigned)sizeof(g_depth),
                  (unsigned)sizeof(g_verts), (unsigned)sizeof(g_tris),
                  (unsigned)(sizeof(g_band_a) + bandas_b + sizeof(g_depth) + sizeof(g_verts) +
                             sizeof(g_tris)));
    Serial.printf("heap: livre=%u B  maior bloco=%u B  minimo historico=%u B\n",
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT),
                  (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT));

    Serial.print("paleta:");
    for (int i = 0; i < 12; i += 2) Serial.printf(" f%d=%04X", i / 2, face_color(i));
    Serial.println();

    g_t_report = g_clock.micros();
}

void loop() {
    // Trajetória determinística pelo NÚMERO DO QUADRO, nunca pelo relógio (R8):
    // duas execuções precisam ver exatamente a mesma cena.
#if defined(E3D_QUADRO_FIXO)
    const int f = E3D_QUADRO_FIXO;  // diagnóstico: cena congelada
#else
    const int f = static_cast<int>(g_frame);
#endif
    const e3d::Camera<S> cam = e3d::orbit_camera<S>(
        f, e3d::ScalarTraits<S>::from_float(5.0f),
        e3d::ScalarTraits<S>::from_float(1.8f), e3d::angle_from_degrees(0.7),
        e3d::ScalarTraits<S>::from_float(static_cast<float>(kW) / kH));

    using T = e3d::ScalarTraits<S>;
    const e3d::Vec3<S> zero3{T::zero(), T::zero(), T::zero()};
    const e3d::Vec3<S> um3{T::one(), T::one(), T::one()};
    const e3d::Mat4<S> model = e3d::model_matrix<S>(
        zero3, static_cast<e3d::Angle>(f * 137), static_cast<e3d::Angle>(f * 211), 0, um3);

    typename e3d::Renderer<e3d::Config>::Buffers b;
    b.vertices     = g_verts;
    b.triangles    = g_tris;
    b.tri_capacity = static_cast<int>(sizeof(g_tris) / sizeof(g_tris[0]));
    b.depth        = g_depth;

    e3d::Renderer<e3d::Config> renderer(b);
    e3d::RenderStats           stats;
    e3d::FrameStats            fs;

    renderer.begin_frame(kCube, cam.view() * model, cam.projection(), kW, kH,
                         e3d::default_lighting<S>(), stats);

#if defined(E3D_SEM_DMA)
    const e3d::BandBuffers bufs{g_band_a};
#else
    const e3d::BandBuffers bufs{g_band_a, g_band_b};
#endif
    e3d::render_banded(
        g_display, bufs, kBand,
        [&](e3d::Framebuffer& fb) {
            fb.clear(e3d::rgb(12, 14, 20));
            renderer.draw_band(fb, stats,
                               [](e3d::Config::Shader& sh, const e3d::ScreenTri<S>& st) {
                                   sh.base = face_color(st.face);
                               });
        },
        g_clock, fs);

    g_t_draw += fs.draw_us;
    g_t_present += fs.present_us;
    ++g_frame;
    ++g_win;

    // Relatório a cada segundo. As duas parcelas do orçamento de 33 ms saem
    // SEPARADAS — no alvo, a de apresentação é a transferência SPI, e somá-las
    // esconderia o risco 1 exatamente onde ele importa.
    const std::uint64_t agora = g_clock.micros();
    if (agora - g_t_report >= 1000000ULL) {
        const double n = static_cast<double>(g_win);
        Serial.printf("%ld fps | desenho %.2f ms | apresentacao %.2f ms | tri %d/%d | heap min %u\n",
                      g_win, g_t_draw / (n * 1000.0), g_t_present / (n * 1000.0),
                      stats.rasterized, stats.geometry.submitted,
                      (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT));
        g_t_report  = agora;
        g_t_draw    = 0;
        g_t_present = 0;
        g_win       = 0;
    }
}

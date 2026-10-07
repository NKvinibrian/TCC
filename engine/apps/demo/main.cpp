// apps/demo — viewer de desenvolvimento.
//
// O mesmo laço de quadro que o alvo vai rodar: begin_frame uma vez por quadro,
// draw_band por faixa, sobre um hal::IDisplay. Trocar SdlDisplay por
// Esp32Display é a única diferença entre rodar aqui e rodar no microcontrolador
// — nada abaixo desta linha sabe qual dos dois está em uso.
//
// Os fatores do experimento são escolhidos por LINHA DE COMANDO aqui, o que é
// conveniência de desenvolvimento. No binário de medição (F8) eles vêm de macro
// de compilação, uma combinação por binário (documento, §4.7), e o despacho
// abaixo simplesmente não existe.
//
// Uso:
//   e3d_demo [opções]
//     --scene   cube | sphere | model | composite | cycle | interp | wire | pattern
//     --raster  edge | scanline
//     --vis     zbuffer | paint
//     --shade   flat | gouraud
//     --no-cull   desliga o backface culling
//     --band H    altura da banda em linhas (padrão 240 = quadro inteiro)
//     --scale N   ampliação da janela (não afeta a renderização)
//     --frames N  encerra após N quadros e reporta os tempos
//     --dump F    grava o último quadro em PPM
//     --crc N     imprime o CRC-32 de N quadros e sai (sem janela). É a
//                 verificação de portabilidade: o mesmo comando no alvo, com
//                 -D E3D_CHECKSUM, tem de imprimir os mesmos números.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "e3d/core/band_renderer.hpp"
#include "e3d/core/camera.hpp"
#include "e3d/core/framebuffer.hpp"
#include "e3d/math/fixed.hpp"
#include "e3d/dev/shapes.hpp"
#include "e3d/dev/testpattern.hpp"
#include "e3d/dev/checksum.hpp"
#include "e3d/dev/wireframe.hpp"
#include "e3d/scenes/registry.hpp"
#include "e3d/pipeline/renderer.hpp"
#include "e3d/raster/edge_function.hpp"
#include "e3d/raster/scanline.hpp"
#include "e3d/shade/flat.hpp"
#include "e3d/shade/gouraud.hpp"
#include "e3d/shade/light.hpp"
#include "e3d/visibility/paint_order.hpp"
#include "e3d/visibility/z_buffer.hpp"
#include "headless/headless_display.hpp"
#include "sdl2/sdl_clock.hpp"
#include "sdl2/sdl_display.hpp"
#include "sdl2/sdl_input.hpp"

namespace {

// Fator "aritmética". Escolhido em tempo de COMPILAÇÃO, não por linha de
// comando: é assim que o binário de medição funciona (documento, §4.7), e o
// viewer usa o mesmo mecanismo para que o que se vê aqui seja o que se mede lá.
//   cmake -DE3D_DEMO_FIXED=ON  ->  Q16.16
#if defined(E3D_DEMO_FIXED)
using S = e3d::fx16;
#else
using S = float;
#endif

constexpr std::int16_t kWidth  = 320;  // resolução do ILI9341, variável de
constexpr std::int16_t kHeight = 240;  // controle do experimento

enum class Cena { Cubo, Esfera, Modelo, Composta, Ciclo, Interp, Arame, Padrao };

// As quatro primeiras são as cenas-teste do experimento (documento, §4.6) e
// vêm do registro — malha, trajetória e paleta idênticas às do alvo. As demais
// são ferramentas de depuração, definidas só aqui.
bool oficial(Cena c) noexcept { return c <= Cena::Composta; }

e3d::scenes::Id identidade(Cena c) noexcept {
    switch (c) {
        case Cena::Esfera:   return e3d::scenes::Id::kEsfera;
        case Cena::Modelo:   return e3d::scenes::Id::kModelo;
        case Cena::Composta: return e3d::scenes::Id::kComposta;
        default:             return e3d::scenes::Id::kCubo;
    }
}

struct Options {
    Cena        cena     = Cena::Cubo;
    int         band     = kHeight;
    int         scale    = 3;
    long        frames   = -1;
    long        crc      = 0;
    const char* dump     = nullptr;
    bool        cull     = true;
    bool        scanline = false;
    bool        paint    = false;
    bool        gouraud  = false;
};

// Malhas de depuração. As oficiais vivem no registro. constexpr: nascem em
// .rodata, que no ESP32 é flash mapeada.
constexpr auto kCycleData  = e3d::dev::make_occlusion_cycle<S>();
constexpr auto kInterpData = e3d::dev::make_interpenetration<S>();

e3d::MeshView<S> malha(Cena c) {
    switch (c) {
        case Cena::Ciclo:  return e3d::dev::view_of(kCycleData);
        case Cena::Interp: return e3d::dev::view_of(kInterpData);
        default:           return e3d::scenes::mesh_of<S>(identidade(c));
    }
}

e3d::Color cor_da_face(Cena c, int face) noexcept {
    return oficial(c) ? e3d::scenes::color_of<S>(identidade(c), face)
                      : e3d::scenes::palette(face / 2);
}

// Matrizes do quadro, parametrizadas pelo NÚMERO DO QUADRO e nunca pelo relógio
// (R8): duas execuções precisam ver exatamente a mesma trajetória.
struct QuadroMat {
    e3d::Mat4<S> modelview;
    e3d::Mat4<S> projection;
};

QuadroMat matrizes(Cena cena, int frame) {
    using T             = e3d::ScalarTraits<S>;
    const S aspecto     = T::from_float(static_cast<float>(kWidth) / kHeight);

    // Cenas oficiais: trajetória do registro, byte a byte a mesma do alvo.
    if (oficial(cena)) {
        const e3d::scenes::Id id = identidade(cena);
        const e3d::Camera<S>  cam = e3d::scenes::camera_of<S>(id, frame, aspecto);
        return {cam.view() * e3d::scenes::model_of<S>(id, frame), cam.projection()};
    }

    // Depuração: o ciclo de oclusão só é legível de frente; a interpenetração
    // orbita.
    const bool  estatica = (cena == Cena::Ciclo);
    const float d_f      = estatica ? 9.0f : 8.0f;
    const S     dist     = T::from_float(d_f);

    e3d::Camera<S> cam;
    if (estatica) {
        cam.eye    = {T::zero(), T::zero(), dist};
        cam.center = {T::zero(), T::zero(), T::zero()};
        cam.up     = {T::zero(), T::one(), T::zero()};
        cam.aspect = aspecto;
    } else {
        cam = e3d::orbit_camera<S>(frame, dist, T::from_float(d_f * 0.35f),
                                   e3d::angle_from_degrees(0.7), aspecto);
    }

    const e3d::Vec3<S> sem_translacao{T::zero(), T::zero(), T::zero()};
    const e3d::Vec3<S> escala_um{T::one(), T::one(), T::one()};
    return {cam.view() * e3d::model_matrix<S>(sem_translacao, 0, 0, 0, escala_um),
            cam.projection()};
}

// Uma configuração do desenho fatorial. No binário de medição isto é e3d::Config,
// vindo das macros; aqui é montado para permitir o despacho por linha de comando.
template <class Vis, class Rast, class Shad, bool kCull>
struct DemoCfg {
    using Scalar     = S;
    using Raster     = Rast;
    using Visibility = Vis;
    using Shader     = Shad;
    static constexpr bool kBackfaceCull = kCull;
};

// Buffers do renderizador, alocados uma vez (R4 — nada é alocado no laço).
struct Recursos {
    std::vector<e3d::CameraVertex<S>> vertices;
    std::vector<S>                    intensidade;  // por vértice (Gouraud)
    std::vector<e3d::ScreenTri<S>>    triangulos;
    std::vector<e3d::Depth>           profundidade;
};

template <class Cfg>
void render_frame(e3d::hal::IDisplay& display, const e3d::MeshView<S>& mesh, const QuadroMat& m,
                  Recursos& r, std::int16_t band_h, e3d::RenderStats& stats, e3d::Color* band,
                  const e3d::hal::IClock* clock, e3d::FrameStats* fstats, Cena cena) {
    typename e3d::Renderer<Cfg>::Buffers b;
    b.vertices     = r.vertices.data();
    b.triangles    = r.triangulos.data();
    b.tri_capacity = static_cast<int>(r.triangulos.size());
    b.depth        = r.profundidade.data();
    b.intensity    = r.intensidade.data();

    e3d::Renderer<Cfg> renderer(b);
    stats.reset();
    renderer.begin_frame(mesh, m.modelview, m.projection, kWidth, kHeight,
                         e3d::default_lighting<S>(), stats);

    auto banda = [&](e3d::Framebuffer& fb) {
        fb.clear(e3d::rgb(12, 14, 20));
        renderer.draw_band(fb, stats,
                           [cena](typename Cfg::Shader& sh, const e3d::ScreenTri<S>& st) {
                               sh.base = cor_da_face(cena, st.face);
                           });
    };

    if (clock && fstats) e3d::render_banded(display, band, band_h, banda, *clock, *fstats);
    else                 e3d::render_banded(display, band, band_h, banda);
}

// Despacho dos três fatores selecionáveis: 2 x 2 x 2 = 8 instanciações. Verboso
// de propósito — cada combinação é um caminho de código distinto, que é
// exatamente o que o experimento mede.
template <class Vis, class Rast, class Shad>
void despacho_cull(bool cull, e3d::hal::IDisplay& d, const e3d::MeshView<S>& mesh,
                   const QuadroMat& m, Recursos& r, std::int16_t bh, e3d::RenderStats& st,
                   e3d::Color* band, const e3d::hal::IClock* clk, e3d::FrameStats* fs, Cena c) {
    if (cull) render_frame<DemoCfg<Vis, Rast, Shad, true>>(d, mesh, m, r, bh, st, band, clk, fs, c);
    else      render_frame<DemoCfg<Vis, Rast, Shad, false>>(d, mesh, m, r, bh, st, band, clk, fs, c);
}

template <class Vis, class Rast>
void despacho_shade(const Options& o, e3d::hal::IDisplay& d, const e3d::MeshView<S>& mesh,
                    const QuadroMat& m, Recursos& r, e3d::RenderStats& st, e3d::Color* band,
                    const e3d::hal::IClock* clk, e3d::FrameStats* fs) {
    const std::int16_t bh = static_cast<std::int16_t>(o.band);
    if (o.gouraud)
        despacho_cull<Vis, Rast, e3d::GouraudShader<S>>(o.cull, d, mesh, m, r, bh, st, band, clk,
                                                        fs, o.cena);
    else
        despacho_cull<Vis, Rast, e3d::FlatShader<S>>(o.cull, d, mesh, m, r, bh, st, band, clk,
                                                     fs, o.cena);
}

template <class Vis>
void despacho_raster(const Options& o, e3d::hal::IDisplay& d, const e3d::MeshView<S>& mesh,
                     const QuadroMat& m, Recursos& r, e3d::RenderStats& st, e3d::Color* band,
                     const e3d::hal::IClock* clk, e3d::FrameStats* fs) {
    if (o.scanline)
        despacho_shade<Vis, e3d::ScanlineRaster>(o, d, mesh, m, r, st, band, clk, fs);
    else
        despacho_shade<Vis, e3d::EdgeFunctionRaster>(o, d, mesh, m, r, st, band, clk, fs);
}

void desenhar(const Options& o, e3d::hal::IDisplay& d, const e3d::MeshView<S>& mesh, int frame,
              Recursos& r, e3d::RenderStats& st, e3d::Color* band, const e3d::hal::IClock* clk,
              e3d::FrameStats* fs) {
    const QuadroMat m = matrizes(o.cena, frame);
    if (o.paint) despacho_raster<e3d::PaintOrder>(o, d, mesh, m, r, st, band, clk, fs);
    else         despacho_raster<e3d::ZBuffer>(o, d, mesh, m, r, st, band, clk, fs);
}

// Cenas que não passam pelo renderizador: ferramentas de depuração da F0 e F2.
void desenhar_legado(const Options& o, e3d::hal::IDisplay& d, const e3d::MeshView<S>& mesh,
                     int frame, Recursos& r, e3d::RenderStats& st, e3d::Color* band,
                     const e3d::hal::IClock* clk, e3d::FrameStats* fs) {
    const QuadroMat    m  = matrizes(o.cena, frame);
    const std::int16_t bh = static_cast<std::int16_t>(o.band);
    auto               fn = [&](e3d::Framebuffer& fb) {
        if (o.cena == Cena::Padrao) {
            e3d::dev::draw_test_pattern(fb, kWidth, kHeight, frame);
            return;
        }
        fb.clear(e3d::rgb(12, 14, 20));
        if (o.cull)
            e3d::dev::draw_wireframe<S, true>(fb, mesh, m.modelview, m.projection, kWidth,
                                              kHeight, r.vertices.data(),
                                              e3d::rgb(120, 230, 170), st.geometry);
        else
            e3d::dev::draw_wireframe<S, false>(fb, mesh, m.modelview, m.projection, kWidth,
                                               kHeight, r.vertices.data(),
                                               e3d::rgb(120, 230, 170), st.geometry);
    };
    st.reset();
    if (clk && fs) e3d::render_banded(d, band, bh, fn, *clk, *fs);
    else           e3d::render_banded(d, band, bh, fn);
}

bool parse_args(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        const bool  tem = (i + 1 < argc);
        const char* a   = argv[i];
        if (!std::strcmp(a, "--band") && tem) {
            o.band = std::atoi(argv[++i]);
        } else if (!std::strcmp(a, "--scale") && tem) {
            o.scale = std::atoi(argv[++i]);
        } else if (!std::strcmp(a, "--frames") && tem) {
            o.frames = std::atol(argv[++i]);
        } else if (!std::strcmp(a, "--dump") && tem) {
            o.dump = argv[++i];
        } else if (!std::strcmp(a, "--scene") && tem) {
            const char* s = argv[++i];
            if (!std::strcmp(s, "sphere")) o.cena = Cena::Esfera;
            else if (!std::strcmp(s, "model")) o.cena = Cena::Modelo;
            else if (!std::strcmp(s, "composite")) o.cena = Cena::Composta;
            else if (!std::strcmp(s, "cycle")) o.cena = Cena::Ciclo;
            else if (!std::strcmp(s, "interp")) o.cena = Cena::Interp;
            else if (!std::strcmp(s, "wire")) o.cena = Cena::Arame;
            else if (!std::strcmp(s, "pattern")) o.cena = Cena::Padrao;
            else o.cena = Cena::Cubo;
        } else if (!std::strcmp(a, "--raster") && tem) {
            o.scanline = !std::strcmp(argv[++i], "scanline");
        } else if (!std::strcmp(a, "--vis") && tem) {
            o.paint = !std::strcmp(argv[++i], "paint");
        } else if (!std::strcmp(a, "--shade") && tem) {
            o.gouraud = !std::strcmp(argv[++i], "gouraud");
        } else if (!std::strcmp(a, "--crc") && tem) {
            o.crc = std::atol(argv[++i]);
        } else if (!std::strcmp(a, "--no-cull")) {
            o.cull = false;
        } else {
            std::fprintf(stderr, "argumento desconhecido: %s\n", a);
            return false;
        }
    }
    if (o.band < 1 || o.band > kHeight) {
        std::fprintf(stderr, "--band precisa estar entre 1 e %d\n", kHeight);
        return false;
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    Options opt;
    if (!parse_args(argc, argv, opt)) return 2;

    // Modo de verificação de portabilidade: sem janela, sem relógio, só os
    // números. Precisa vir antes do SDL para poder rodar onde não há display.
    if (opt.crc > 0) {
        const e3d::MeshView<S> mesh = malha(opt.cena);
        Recursos               r;
        r.vertices.resize(mesh.vertex_count);
        r.intensidade.resize(mesh.vertex_count);
        r.triangulos.resize(static_cast<std::size_t>(mesh.triangle_count) *
                            e3d::kMaxTrisPerInput);
        r.profundidade.resize(static_cast<std::size_t>(kWidth) *
                              static_cast<std::size_t>(opt.band));
        std::vector<e3d::Color> band(static_cast<std::size_t>(kWidth) *
                                     static_cast<std::size_t>(opt.band));
        e3d::RenderStats st;
        std::printf("#crc escalar=%s raster=%s vis=%s shade=%s cull=%d banda=%d\n",
                    e3d::ScalarTraits<S>::name(),
                    opt.scanline ? e3d::ScanlineRaster::name() : e3d::EdgeFunctionRaster::name(),
                    opt.paint ? e3d::PaintOrder::name() : e3d::ZBuffer::name(),
                    opt.gouraud ? e3d::GouraudShader<S>::name() : e3d::FlatShader<S>::name(),
                    opt.cull ? 1 : 0, opt.band);
        for (long f = 0; f < opt.crc; ++f) {
            e3d::headless::HeadlessDisplay hd(kWidth, kHeight);
            desenhar(opt, hd, mesh, static_cast<int>(f), r, st, band.data(), nullptr, nullptr);
            e3d::dev::Crc32 crc;
            crc.update(hd.pixels(), hd.pixel_count());
            std::printf("%ld %08X\n", f, crc.value());
        }
        return 0;
    }

    e3d::sdl2::SdlDisplay display;
    if (!display.open(kWidth, kHeight, opt.scale, "e3d")) {
        std::fprintf(stderr, "não foi possível abrir a janela SDL: %s\n", display.error());
        return 1;
    }
    e3d::sdl2::SdlClock clock;
    e3d::sdl2::SdlInput input;

    const e3d::MeshView<S> mesh   = malha(opt.cena);
    const bool             legado = (opt.cena == Cena::Arame || opt.cena == Cena::Padrao);

    // Toda a memória alocada uma vez, antes do laço (R4).
    Recursos r;
    r.vertices.resize(mesh.vertex_count);
    r.intensidade.resize(mesh.vertex_count);
    r.triangulos.resize(static_cast<std::size_t>(mesh.triangle_count) * e3d::kMaxTrisPerInput);
    r.profundidade.resize(static_cast<std::size_t>(kWidth) * static_cast<std::size_t>(opt.band));
    std::vector<e3d::Color> band(static_cast<std::size_t>(kWidth) *
                                 static_cast<std::size_t>(opt.band));

    std::printf(
        "e3d — %dx%d · banda %d (%d/quadro, %zu B) · escalar=%s · raster=%s · vis=%s · "
        "shade=%s · cull=%s · z=%zu B\n",
        kWidth, kHeight, opt.band, e3d::band_count(kHeight, opt.band),
        e3d::band_storage_bytes(kWidth, opt.band), e3d::ScalarTraits<S>::name(),
        opt.scanline ? e3d::ScanlineRaster::name() : e3d::EdgeFunctionRaster::name(),
        opt.paint ? e3d::PaintOrder::name() : e3d::ZBuffer::name(),
        opt.gouraud ? e3d::GouraudShader<S>::name() : e3d::FlatShader<S>::name(),
        opt.cull ? "on" : "off",
        opt.paint ? std::size_t{0} : r.profundidade.size() * sizeof(e3d::Depth));

    e3d::hal::InputState in;
    e3d::RenderStats     st;
    e3d::FrameStats      fs;
    long                 frame = 0, frames_win = 0;
    std::uint64_t        t_draw = 0, t_present = 0, t_draw_win = 0;
    std::uint64_t        t_report = clock.micros();

    while (!in.quit) {
        input.poll(in);
        if (opt.frames >= 0 && frame >= opt.frames) break;

        if (legado)
            desenhar_legado(opt, display, mesh, static_cast<int>(frame), r, st, band.data(),
                            &clock, &fs);
        else
            desenhar(opt, display, mesh, static_cast<int>(frame), r, st, band.data(), &clock,
                     &fs);

        t_draw += fs.draw_us;
        t_present += fs.present_us;
        t_draw_win += fs.draw_us;
        ++frame;
        ++frames_win;

        const std::uint64_t agora = clock.micros();
        if (agora - t_report >= 1000000ULL) {
            char titulo[128];
            std::snprintf(titulo, sizeof(titulo), "e3d — %ld fps · %.2f ms de desenho",
                          frames_win,
                          static_cast<double>(t_draw_win) /
                              (static_cast<double>(frames_win) * 1000.0));
            display.set_title(titulo);
            t_report   = agora;
            t_draw_win = 0;
            frames_win = 0;
        }
    }

    const e3d::RenderStats st_ultimo = st;

    if (opt.dump) {
        e3d::headless::HeadlessDisplay hd(kWidth, kHeight);
        const int                      f = static_cast<int>(frame > 0 ? frame - 1 : 0);
        if (legado) desenhar_legado(opt, hd, mesh, f, r, st, band.data(), nullptr, nullptr);
        else        desenhar(opt, hd, mesh, f, r, st, band.data(), nullptr, nullptr);
        if (!hd.save_ppm(opt.dump)) {
            std::fprintf(stderr, "falha ao gravar %s\n", opt.dump);
            return 1;
        }
        std::printf("quadro %d gravado em %s\n", f, opt.dump);
    }

    if (frame > 0) {
        const double n    = static_cast<double>(frame);
        const double draw = static_cast<double>(t_draw) / (n * 1000.0);
        std::printf("%ld quadros · desenho %.3f ms · apresentacao %.3f ms · %.0f fps de desenho\n",
                    frame, draw, static_cast<double>(t_present) / (n * 1000.0),
                    draw > 0.0 ? 1000.0 / draw : 0.0);
        if (!legado)
            std::printf("ultimo quadro: %d triangulos · %d por culling · %d pelo recorte · "
                        "%d rasterizados · %d degenerados · %d setups\n",
                        st_ultimo.geometry.submitted, st_ultimo.geometry.culled,
                        st_ultimo.geometry.clipped, st_ultimo.rasterized, st_ultimo.degenerate,
                        st_ultimo.setups);
    }
    return 0;
}

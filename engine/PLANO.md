# Plano de Desenvolvimento — Engine 3D por Rasterização em Software

**Projeto de Graduação II** · Vinicius Maestrelli Wiggers · UTP
Documento de engenharia. A fonte de verdade dos requisitos é `../main.tex`, Cap. 4 (Proposta e Metodologia).

---

## 1. O que o TCC exige do código

O Capítulo 4 não descreve "um programa que desenha um cubo". Descreve um **instrumento de medição**. Isso muda tudo no projeto do software. Extraindo os requisitos verificáveis:

| # | Requisito (origem) | Consequência de projeto |
|---|---|---|
| R1 | 5 fatores × 2 níveis = **32 configurações** (§4.5.1) | Cada variante precisa ser trocável sem tocar no resto do código |
| R2 | "cada combinação corresponde a um **binário distinto**" (§4.7) | Seleção em **tempo de compilação**, não em runtime. Sem `if` de variante no laço interno |
| R3 | Métrica: **tamanho do binário** (§4.5.2) | Nada de código morto das outras variantes ligado no binário. Sem RTTI, sem exceções, sem STL no núcleo |
| R4 | Métrica: **pico de SRAM** (§4.5.2) | Orçamento de memória estático e auditável. Zero alocação dinâmica após a inicialização |
| R5 | Orçamento de **33 ms/quadro** (Cap. 1) | ~104 ciclos de CPU por pixel a 240 MHz e 320×240@30fps. Ver §3.1 |
| R6 | "diferenças atribuíveis à variante e não a fatores externos" (§4.2) | As duas variantes de cada fator precisam compartilhar o mesmo esqueleto. Caso contrário mede-se qualidade de implementação, não algoritmo |
| R7 | Cenas em **OBJ embarcado no binário** (§4.3) | Conversor OBJ → header C na etapa de build |
| R8 | Trajetória de câmera **idêntica** entre execuções (§4.6) | Animação determinística por número de quadro, nunca por tempo de relógio |
| R9 | Código e scripts **versionados** (§4.3) | Este diretório vive no mesmo repositório do documento |

**R6 é o requisito mais fácil de violar e o mais caro.** Se o rasterizador *scanline* for escrito com carinho e o de função de aresta às pressas, o experimento mede o programador. A arquitetura da §4 existe principalmente para tornar isso estruturalmente difícil.

---

## 2. Portabilidade: onde fica a fronteira

O pedido é: *a engine não sabe se está num MacBook ou num ESP32*. Concordo integralmente com o objetivo. Mas a fronteira **não pode ser o pixel**.

### 2.1 Por que `drawPixel()` virtual não funciona aqui

A 320×240 e 30 fps são 2.304.000 pixels por segundo. O ESP32 a 240 MHz dá **104 ciclos por pixel para o pipeline inteiro** — transformar, cortar, rasterizar, iluminar, escrever. Uma chamada virtual custa carregar a vtable, carregar o ponteiro, salto indireto, e — o pior — impede o compilador de inlinar e de manter o endereço do framebuffer em registrador ao longo da varredura. São dezenas de ciclos por pixel, num orçamento de 104. A abstração consumiria o quadro sozinha.

### 2.2 A fronteira correta

Três níveis, com custo decrescente de indireção:

```
┌─ App (demo / bench)  ──────────────────────────── escolhe backend
├─ HAL (IDisplay, IClock, ILog)  ────────────────── virtual, ~30–240 chamadas/s
├─ Framebuffer  ────────────────────────────────── struct concreto, plot() inline
└─ Core da engine  ─────────────────────────────── só toca no Framebuffer
```

- `Framebuffer::plot(x, y, cor)` **existe** e é exatamente a função que a engine chama — só que é um método `inline` de um `struct` concreto, sem herança. Compila para um `store`. É a abstração que você pediu, com custo zero.
- O que é virtual é `IDisplay::present(pixels, y0, altura)` — chamado uma vez por banda, uma a seis vezes por quadro. Aí a indireção é irrelevante.
- O núcleo da engine **nunca** inclui um header de plataforma. Não sabe o que é SDL, não sabe o que é SPI, não sabe o que é `esp_lcd`.

```cpp
// include/e3d/hal/display.hpp — a única fronteira que conhece a plataforma
namespace e3d::hal {

struct DisplayInfo { uint16_t w, h; };

class IDisplay {
public:
    virtual ~IDisplay() = default;
    virtual DisplayInfo info() const = 0;
    // Entrega uma banda [y0, y0+h) já rasterizada, em RGB565.
    virtual void present(const uint16_t* px, uint16_t y0, uint16_t h) = 0;
    // Bloqueia até o DMA da entrega anterior terminar (no-op em SDL).
    virtual void wait_present() = 0;
};

} // namespace e3d::hal
```

```cpp
// include/e3d/core/framebuffer.hpp — sem herança, sem virtual
struct Framebuffer {
    uint16_t* px;
    int16_t   w, h;
    int16_t   y0;          // origem da banda no espaço da tela

    inline void plot(int x, int y, uint16_t c) noexcept {
        px[(y - y0) * w + x] = c;
    }
    inline uint16_t* row(int y) noexcept { return px + (y - y0) * w; }
};
```

### 2.3 Backends previstos

| Backend | Alvo | Papel |
|---|---|---|
| `sdl2` | macOS / Linux / Windows | Desenvolvimento diário, viewer interativo |
| `headless` | qualquer host | Escreve PPM. **Base dos testes golden** |
| `esp32` | ESP32 + ILI9341 SPI | Alvo do experimento. `esp_lcd` + DMA |

O mesmo `apps/bench/main.cpp` compila para os três. É o que garante que o número medido no ESP32 venha do mesmo código exercitado no host.

---

## 3. Riscos técnicos identificados na leitura

Três coisas que o documento não trata e que podem custar o experimento inteiro. Levantadas agora porque todas têm mitigação barata **se** entrarem na arquitetura desde o início, e cara depois.

### 3.1 A banda do display pode ser o gargalo, não a engine

320 × 240 × 16 bits = 153.600 bytes = 1.228.800 bits por quadro sobre SPI.

| Clock SPI | Tempo de transferência | Teto de FPS só da transferência |
|---|---|---|
| 40 MHz | **30,7 ms** | ~32 fps |
| 80 MHz | **15,4 ms** | ~65 fps |

A 40 MHz a transferência sozinha consome 93% do orçamento de 33 ms. **Nenhuma escolha de algoritmo salvaria o quadro** — e o experimento mediria ruído sobre um piso fixo.

Mitigações, todas incorporadas ao plano:
1. Rodar o SPI a 80 MHz (o ESP32 suporta; validar com o painel específico).
2. Renderizar em **bandas** e transferir a banda *n* por DMA enquanto se rasteriza a banda *n+1*. Sobrepõe transferência e cômputo.
3. **Medir `t_render` e `t_present` separadamente** e reportar os dois.

> **Sugestão para o texto do TCC (§4.5.2):** desdobrar a métrica 1 em tempo de rasterização e tempo de transferência. Sem isso, um resultado "todas as configurações dão ~31 fps" seria indistinguível de "todas as configurações são limitadas pelo SPI" — e a segunda leitura é a verdadeira. Vale conversar com o orientador.

### 3.2 O z-buffer de quadro inteiro provavelmente não cabe

O documento estima o z-buffer em ~150 KB e o compara com os 520 KB de SRAM. Mas:

- Framebuffer completo: 150 KB. Z-buffer completo: 150 KB. **Juntos: 300 KB.**
- Dos 520 KB de SRAM do ESP32, boa parte é IRAM. Com o ESP-IDF carregado, sobra tipicamente algo em torno de 290–300 KB de heap — e o **maior bloco contíguo com capacidade de DMA** costuma ficar bem abaixo disso. *(A confirmar por medição no F7 — é a primeira coisa a instrumentar no alvo.)*

Se o z-buffer não couber, o fator "Visibilidade" perde um nível e o desenho fatorial cai de 32 para 16 configurações. Seria uma perda séria.

**Mitigação — renderização em bandas.** Com banda de 320×40:

| Estrutura | Quadro inteiro | Banda 320×40 |
|---|---|---|
| Framebuffer | 150,0 KB | 25,0 KB (50,0 KB com duplo buffer p/ DMA) |
| Z-buffer | 150,0 KB | 25,0 KB |
| **Total** | **300,0 KB** | **75,0 KB** |

Isso torna o z-buffer confortavelmente viável e resolve simultaneamente o §3.1. O custo é uma etapa de *binning* (associar triângulos às bandas que tocam) e o retrabalho de setup para triângulos que cruzam bandas — custo real, e que aliás vale medir.

Projeto: `kBandHeight` é constante de compilação. `kBandHeight == altura da tela` recai no caso de quadro inteiro, que é o que o backend SDL usa. **Mesmo código, os dois modos.**

### 3.3 Ponto fixo vs. float no ESP32 não é o resultado óbvio

O ESP32 **tem FPU** por núcleo (o próprio Quadro 5 do TCC registra isso). Soma e multiplicação em `float` são rápidas. Já a divisão e a raiz quadrada em float são caras, e o inteiro tem divisor por hardware. O resultado não é previsível de antemão — o que é ótimo: é exatamente o que justifica medir. Mas exige que os dois caminhos sejam igualmente bem escritos (R6).

Armadilhas concretas do Q16.16 a tratar no projeto:

- **Faixa: ±32768, resolução ≈1,5 × 10⁻⁵.** Coordenadas de câmera cabem. Produtos intermediários na multiplicação de matrizes e o `w` da projeção **não necessariamente**. Acumular em `int64_t` e normalizar a escala das cenas.
- **Um Q não serve para tudo.** Espaço de tela usa **Q28.4** (subpixel de 1/16), padrão dos rasterizadores clássicos: coordenadas até 5120, produtos da função de aresta até ~26 × 10⁶, folga de ~80× dentro de `int32`. Misturar Q16.16 com espaço de tela é a receita de overflow silencioso.
- **`1/w`** (divisão perspectiva) precisa de recíproco rápido: divisor de hardware, ou Newton-Raphson com semente por LUT.
- **`sin`/`cos`** por LUT em **ambos** os caminhos (float e fixo). São por quadro, não por pixel; padronizá-los remove uma variável espúria do experimento.

---

## 4. Arquitetura

### 4.1 Modularidade por *policies* em tempo de compilação

Templates C++ com parâmetros de política. Motivo: satisfaz R2 (binário por combinação), R3 (nada de código morto) e R5 (tudo inlinado, zero indireção no laço interno) de uma vez. Interfaces virtuais dariam a mesma modularidade conceitual e destruiriam os três requisitos.

```cpp
// include/e3d/config.hpp — as macros vêm do CMake, uma por configuração
struct Config {
    using Scalar     = E3D_SCALAR;       // float | fx16
    using Visibility = E3D_VISIBILITY;   // PaintOrder | ZBuffer
    using Raster     = E3D_RASTER;       // Scanline | EdgeFunction
    using Shader     = E3D_SHADER;       // Flat | Gouraud
    static constexpr bool kCull       = E3D_CULL;
    static constexpr int  kBandHeight = E3D_BAND_H;
};
```

### 4.2 O padrão central: *fragment sink*

A decisão de projeto mais importante da engine. O rasterizador não sabe o que é z-buffer nem o que é sombreamento — ele emite fragmentos para um *sink*, que combina visibilidade e cor. Como tudo é template, o compilador funde as três camadas em um único laço:

```cpp
// O sink combina Visibilidade + Sombreamento. Ambos inlinados.
template<class Cfg>
struct FragmentSink {
    typename Cfg::Visibility vis;
    typename Cfg::Shader     shader;
    Framebuffer&             fb;

    inline void emit(int x, int y, Depth z, const Varyings& v) noexcept {
        if (!vis.test_and_write(x, y, z)) return;   // ZBuffer: compara. PaintOrder: sempre true
        fb.plot(x, y, shader.shade(v));             // Flat: cor pronta. Gouraud: interpola
    }
};

// O rasterizador só conhece o conceito de sink.
template<class Cfg, class Sink>
void EdgeFunction::rasterize(const ScreenTri<Cfg>& t, Sink& sink) noexcept;
```

Com `PaintOrder`, `test_and_write` é `return true;` e some inteiramente com `-O2`. O binário do paint order não paga nada pela existência do z-buffer — que é precisamente o que R3 exige.

Esse mesmo padrão é o que garante R6: `Scanline` e `EdgeFunction` recebem o mesmo `Sink` e o mesmo `ScreenTri`. Diferem só na travessia. Não há como uma variante "ganhar" por acidente de implementação em outra etapa.

### 4.3 Camadas

```
apps/          demo (SDL, interativo) · bench (medição, roda nos 3 backends)
  │
backends/      sdl2 · headless · esp32          ← implementam hal::IDisplay
  │
core/          renderer · binning · framebuffer · scene · camera · arena
  ├─ pipeline/   vertex_stage · clip · cull
  ├─ raster/     scanline · edge_function       ← fator "Rasterização"
  ├─ shade/      flat · gouraud · light         ← fator "Sombreamento"
  ├─ visibility/ paint_order · z_buffer         ← fator "Visibilidade"
  └─ math/       fixed · scalar · vec · mat     ← fator "Aritmética"
```

Regras invioláveis do núcleo:
- Nenhum `#include` de plataforma. Nenhum `<vector>`, `<string>`, `<iostream>`.
- Compilado com `-fno-exceptions -fno-rtti` (R3).
- Zero `new`/`malloc` depois da inicialização (R4). Arena linear dimensionada em tempo de compilação.
- Dados de malha em `const` — no ESP32 ficam em flash mapeada, sem custo de RAM.

### 4.4 Layout do repositório

```
engine/
├── CMakeLists.txt                 build host: demo + bench + testes
├── PLANO.md                       este documento
├── include/e3d/
│   ├── config.hpp
│   ├── hal/         display.hpp · clock.hpp · input.hpp · log.hpp
│   ├── core/        framebuffer.hpp · mesh.hpp · scene.hpp · camera.hpp · arena.hpp
│   ├── math/        fixed.hpp · scalar.hpp · vec.hpp · mat.hpp · transform.hpp
│   ├── pipeline/    renderer.hpp · vertex_stage.hpp · clip.hpp · cull.hpp · binning.hpp
│   ├── raster/      scanline.hpp · edge_function.hpp
│   ├── shade/       flat.hpp · gouraud.hpp · light.hpp
│   └── visibility/  paint_order.hpp · z_buffer.hpp
├── backends/        sdl2/ · headless/ · esp32/
├── apps/            demo/ · bench/
├── tests/           unit/ (doctest) · golden/ (imagens de referência)
├── assets/obj/      cubo · esfera · teapot · cena_composta
├── tools/           obj2header.py · run_experiments.py · analyze.py
└── esp32/           projeto ESP-IDF que consome ../ como componente
```

Um `CMakeLists.txt` para o host; o ESP-IDF também é CMake, então `engine/esp32/` só registra as mesmas fontes como componente. **Nenhum arquivo de código duplicado entre os alvos.**

---

## 5. Testes

Sem isso, R6 é indefensável: não há como afirmar que duas variantes produzem o mesmo resultado.

| Camada | O que verifica | Ferramenta |
|---|---|---|
| **Unitário** | Álgebra: `M·M⁻¹ = I`, normalização, `lookAt` ortonormal, arestas do clipping | doctest (header único, vendorizado) |
| **Ponto fixo** | Conversão ida-e-volta dentro da resolução; overflow detectado em build de debug | doctest |
| **Diferencial** | `fx16` vs `float` no mesmo pipeline: erro máximo por pixel limitado | headless + comparador |
| **Golden image** | Cada uma das 32 configurações vs. imagem de referência, câmera fixa | headless → PPM |
| **Orçamento** | `static_assert` sobre o total de SRAM por configuração | compilação |
| **Fumaça no alvo** | Cubo gira no display físico | manual, por fase |

**O teste diferencial vale mais do que parece.** Ele produz, de graça, um número objetivo para a "qualidade visual" que a Introdução hoje define qualitativamente ("ausência de artefatos que descaracterizem as formas"). Percentual de pixels divergentes contra a configuração de referência (`float` + z-buffer + scanline) é mensurável, reprodutível e defensável em banca.

> **Segunda sugestão para o texto:** promover isso a sexta métrica em §4.5.2. Fecha um flanco fraco da metodologia sem custo de implementação — o harness já vai gerar as imagens.

CI no GitHub Actions (o repositório já está em `NKvinibrian/TCC`): build host + testes a cada push. Sustenta a alegação de reprodutibilidade da §4.3.

---

## 6. Harness experimental

```
tools/run_experiments.py
  para cada uma das 32 configurações × 4 cenas:
    1. cmake -DE3D_SCALAR=... -DE3D_VISIBILITY=...      → binário
    2. idf.py flash                                     → grava
    3. lê UART: aquecimento 5 s descartado, 30 s de coleta
    4. anexa CSV: config, cena, quadro, t_render_us, t_present_us,
                  sram_pico, tam_binario, tris_enviados, tris_cortados
    5. repete N ≥ 3 (reset entre repetições; regravação só ao trocar config)

tools/analyze.py
  descritivas · Shapiro-Wilk · ANOVA fatorial (ou Kruskal-Wallis) ·
  gráficos de interação · tabelas prontas em LaTeX para o Cap. 5
```

Segue o protocolo da §4.7 ao pé da letra. `analyze.py` emitindo LaTeX direto para o documento elimina transcrição manual de números — e transcrição manual é onde erros de banca aparecem.

O mesmo `bench` roda no host: não gera números para o TCC (plataforma errada), mas detecta regressão algorítmica em segundos, sem gravar nada.

---

## 7. Roadmap

**Situação de calendário.** O cronograma do TCC (Quadro 8) coloca *setup + driver de display + framebuffer* na quinzena 1–2 de ago/2026 e a *aritmética* na 3–4. Hoje é 29/08 e o código começa agora — fim dessa janela. As fases abaixo comprimem F0–F2 para recuperar. A estratégia host-first que você propôs ajuda: F1–F6 não dependem de hardware, então o atraso de aquisição do display não bloqueia nada.

**Ação imediata, hoje:** encomendar o display (ILI9341 2,4" SPI 320×240) e o DevKitC v4. Prazo de entrega é o único item do cronograma que não se recupera programando mais rápido, e o F7 depende dele.

| Fase | Entrega | Portão de aceite | Alvo |
|---|---|---|---|
| **F0** ✅ | CMake, doctest, HAL, `Framebuffer`, backends `sdl2` + `headless`, laço de bandas | Janela SDL abre; 18 testes passam; imagem idêntica entre 1 e 240 bandas | concluída 29/08 |
| **F0b** ✅ | Dispensada: o hardware já estava validado por um projeto anterior do autor | — | absorvida pela F7 |
| **F1** ✅ | `Vec`/`Mat` templates, ângulos binários, transformações, câmera, projeção — **`float` primeiro** | 52 testes passam; cubo projetado bate com o cálculo à mão | concluída 29/08 |
| **F1b** ✅ | `fx16` (Q16.16) como segundo `Scalar`; operações de faixa segura | Cubo bit a bit idêntico em 3 de 4 quadros; 139 testes | concluída 30/08 |
| **F2** ✅ | Estágio de vértices, recorte no near, backface culling, viewport | Cubo em arame girando no SDL; 77 testes | concluída 29/08 |
| **F3** ✅ | `EdgeFunction` e `Scanline` sob o mesmo sink; baricêntricas e profundidade | Cubo sólido; imagem idêntica em ~4.000 triângulos aleatórios | concluída 29/08 |
| **F4** ✅ | `PaintOrder` e `ZBuffer` sob o mesmo `Sink`; renderizador com políticas; `Config` | Ciclo de oclusão e interpenetração reproduzidos e quantificados; 104 testes | concluída 29/08 |
| **F5** ✅ | Modelo de iluminação (eq. 2), `Flat`, `Gouraud`, esfera | Esfera sem facetas, medido; 118 testes | concluída 30/08 |
| **F6** ✅ | Contabilidade estática de memória; banda de 16; *binning* avaliado e **descartado** | `static_assert` de orçamento passa nas 128 combinações | concluída 07/09 |
| **F7** ✅ | Backend ESP32 (TFT_eSPI/ST7789) + DMA com banda dupla | Cubo gira no display físico a 46 fps. **Marco de "validação mínima" da §4.8** | concluída 30/08 |
| **F8** ✅ | Cenas de OBJ, modo *bench*, CSV por serial, `run_experiments.py`, `analyze.py` | Uma configuração roda ponta a ponta e produz CSV | concluída 07/09 |
| **F9** | Execução dos 32 × 4 × 3 experimentos | Dados coletados | pronta para rodar |
| **F10** | Capítulos de desenvolvimento, resultados e conclusão | Documento fechado | 10/11 – 20/11 |

Ordem escolhida por uma razão: **F3 antes de F4 e F5.** Rasterizar é o núcleo. Um rasterizador correto com cor chapada já permite validar visibilidade e sombreamento; o contrário não é verdade. E `EdgeFunction` vem antes de `Scanline` por ser mais robusta a casos degenerados — serve de referência para depurar a outra.

### F0 — o que ficou pronto

Entregue além do previsto, porque as duas coisas condicionam o resto:

- **Laço de bandas (`render_banded`)** já no lugar, antes de existir 3D. Adiar isso
  significaria reescrever o rasterizador depois. Um teste exige imagem idêntica
  renderizando em 1, 17, 32, 40, 120 e 240 linhas por banda — o erro de recorte
  na fronteira, que só apareceria no ESP32, é pego aqui.
- **Instrumentação com desenho e apresentação separados** (`FrameStats`), pelo mesmo
  motivo: medir os dois somados esconderia o risco 1 justamente onde ele importa.

Primeira medição no host, 400 quadros a 320×240:

| | Desenho | Apresentação |
|---|---|---|
| Quadro inteiro (150 KB) | 0,055 ms | 16,4 ms |
| Banda de 40 linhas (25 KB) | 0,055 ms | 16,4 ms |

A apresentação domina em ~300×, aqui por vsync do compositor. No ESP32 será o SPI,
com a mesma forma. A altura da banda não muda o custo de desenho, que é o que a
decisão de projeto precisava mostrar. A dispersão entre repetições (0,055 a 0,351 ms)
é ruído de escalonamento do macOS e aparece nas duas configurações — ilustração
concreta de por que o protocolo exige N ≥ 3 repetições.

### F1 — o que ficou pronto

Toda a matemática é template em `S`; trocar `float` por `fx16` na F1b não altera
uma linha de `Vec`, `Mat` ou das transformações. Cada função de `transform.hpp`
referencia a equação correspondente do documento pelo número e pelo `\label`.

**Ângulos binários (BAM).** Um ângulo é `uint16_t` com a volta valendo 65536. O
wrap é o do próprio inteiro, e a indexação da tabela trigonométrica é um shift —
portanto **idêntica** em `float` e em ponto fixo. Se o caminho `float` chamasse
`sinf()` da libm e o de ponto fixo usasse tabela, a comparação entre as duas
variantes de aritmética carregaria uma diferença de precisão trigonométrica que
não tem nada a ver com o fator sob teste. Isto é R6 aplicado antes de existir o
segundo caminho.

**Dois erros encontrados pelos testes**, ambos do tipo que não apareceria numa
inspeção visual:

1. O espelhamento dos quadrantes 1 e 3 da tabela de seno era feito sobre o índice
   já truncado (`1024 - (p >> 4)`) em vez da posição fina (`(16384 - p) >> 4`).
   Erra em uma entrada sempre que `p` não é múltiplo de 16 e quebra
   `sin(-a) == -sin(a)`. Não apareceria como erro numérico visível: apareceria
   como um objeto girando de forma ligeiramente diferente para cada lado.
2. Sem interpolação, o erro da tabela era 1,5e-3 — cinquenta vezes pior que a
   resolução de Q1.15, o que faria da tabela o elo fraco da aritmética em vez do
   formato numérico. Com interpolação linear caiu para 6,2e-5 (~2 LSB), e metade
   disso é sistemático: em Q1.15 o valor 1,0 não é representável.

O orçamento de erro completo está documentado em `math/angle.hpp`.

**Decisão adiada, registrada onde importa.** A multiplicação de matrizes acumula
com o `operator+` de `S`; em Q16.16 isso trunca cada produto antes de somar,
acumulando até 4 LSB por elemento. Se a cadeia projeção·view·model mostrar deriva
na F1b, o conserto é acumular em `int64` e truncar uma vez — e fica contido em
`mat.hpp`, sem afetar nenhum ponto de chamada. Não vale antecipar sem medir.

### F2 — o que ficou pronto

O estágio geométrico completo: `transform_vertices` (modelo → câmera, uma vez por
vértice), backface culling, recorte no plano near, projeção, divisão perspectiva
e viewport. Gate atingido — o cubo gira no viewer, com perspectiva correta e as
faces de trás descartadas.

**Onde o culling foi colocado, e por quê.** Em espaço de câmera, *antes* da
projeção. Feito depois, economizaria só a rasterização; feito aqui, economiza
também projeção e recorte. É o critério `N · V` da eq. 15 do documento — com a
câmera na origem, `V = -a`, então o teste vira `N · a >= 0`. `kCull` é parâmetro
de template: na variante desligada o teste some do binário (R2, R3).

**Só o plano near é recortado geometricamente.** Os outros cinco são resolvidos
por scissor no rasterizador, o que custa uma comparação por triângulo em vez de
gerar vértices. O near é diferente em espécie: vértices atrás da câmera têm
`w <= 0`, e dividir por isso não produz um triângulo grande demais — produz um
triângulo espelhado do outro lado da tela, sem conserto possível depois.

**O bug que o teste de invariância de banda pegou.** O Bresenham carrega estado.
Recortando o segmento na fronteira da banda, o ponto de entrada é arredondado
para inteiro, o termo de erro começa em outro valor, e a mesma linha desenhada em
seis bandas escolhe pixels diferentes de quando desenhada em uma — a imagem
passava a depender da altura da banda. O conserto foi recortar contra a tela
inteira e filtrar por banda no `plot`.

> **Regra que vale para a F3.** O estado incremental precisa ser derivável da
> posição absoluta do pixel, nunca carregado a partir de um ponto de partida
> recortado. Vale para o `scanline` (calcular `x_esq`/`x_dir` a partir dos
> vértices originais, não incrementando de uma linha recortada) e é gratuito na
> função de aresta, onde cada pixel é testado independentemente. Mais um ponto a
> favor da travessia de Pineda no alvo.

**Uma expectativa minha estava errada, não o código.** Os primeiros testes
exigiam que o culling removesse exatamente metade dos triângulos de um cubo. Ele
remove 10 de 12 quando a câmera está sobre um eixo, porque as faces laterais
ficam de perfil e são corretamente descartadas. "Metade" é o comportamento de uma
direção genérica, não uma identidade. O que vale sempre para um sólido convexo —
e é o que os testes afirmam agora — é que nunca mais que metade das faces é
visível.

**Custo do fatiamento, medido.** Cubo em arame, 500 quadros: 0,011 ms de desenho
em quadro inteiro contra 0,039 ms em seis bandas. O fator ~3,5× é o preço de
percorrer cada segmento uma vez por banda, consequência direta do conserto acima.
Para o rasterizador de triângulos da F3 o custo será outro — o *bounding box*
intersectado com a banda não tem esse retrabalho —, mas o número fica registrado
como base de comparação.

### F3 — o que ficou pronto

O primeiro fator do experimento de pé: as duas variantes de rasterização, sob o
mesmo `FragmentSink`, produzindo **imagem idêntica**.

**O contrato compartilhado é o que dá validade ao experimento.** Ambas partem de
`raster/tri.hpp`: subpixel Q28.4, amostragem no centro do pixel, regra top-left.
Se uma pintasse meio pixel a mais na borda, a diferença de tempo medida incluiria
uma diferença de trabalho, e o fator deixaria de medir o que declara medir (R6).
As duas diferem apenas em **como varrem**: caixa envolvente contra intervalo por
linha.

**Duas adaptações no scanline, ambas deliberadas.** O intervalo de cada linha sai
de resolver as mesmas funções de aresta, não de interpolar x ao longo das
arestas — é o que garante cobertura idêntica. E é calculado a partir da linha
absoluta, não incrementado do topo do triângulo — é a regra de invariância de
banda aprendida na F2. Custo: três avaliações de aresta por linha, não por pixel.

**A banda de guarda foi a decisão não-óbvia.** Os quatro planos laterais poderiam
ser resolvidos só por scissor, que é mais barato. Mas um vértice logo à frente do
plano near projeta em coordenadas de tela enormes, e a função de aresta
multiplica diferenças dessas coordenadas: sem limite, estoura `int32` em silêncio.
Com `k = 3` em NDC o orçamento fecha com folga de 6,7× — a conta está no topo de
`pipeline/clip.hpp`. É essa conta que autoriza o laço interno a ser `int32` puro,
sem `int64` e sem saturação, no processador de 32 bits do alvo.

**Evidência de equivalência.** Dez casos escolhidos a dedo não sustentam a
afirmação sobre a qual o experimento inteiro se apoia. O teste roda ~4.000
triângulos pseudoaleatórios de semente fixa — finos, invertidos, degenerados,
transbordando a tela — e exige conjunto de pixels idêntico em todos. Mais o teste
de ladrilhamento: dois triângulos que compartilham uma diagonal cobrem cada pixel
exatamente uma vez, sem falha e sem sobreposição, nas duas variantes.

**Primeira medição comparativa** (host arm64, cubo, 800 quadros, 3 repetições):

| Variante | Tempo de desenho |
|---|---|
| `scanline` | 0,036 · 0,039 · 0,036 ms |
| função de aresta | 0,053 · 0,052 · 0,061 ms |

O scanline sai ~1,5× à frente, consistente com a teoria: os triângulos do cubo
ocupam cerca de metade da própria caixa envolvente, e a função de aresta avalia a
caixa toda. **Não extrapolar para o ESP32.** O host é um núcleo superescalar fora
de ordem; o laço da função de aresta é mais regular e mais amigável a cache, e o
scanline paga três avaliações de aresta por linha. Além disso a cena tem 6
triângulos — o resultado que conta virá das cenas do §4.6 sobre o alvo.

### F4 — o que ficou pronto

Segundo fator de pé, e com ele o **renderizador de verdade**: `Renderer<Cfg>` com
`begin_frame` (geometria da cena inteira, uma vez, mais ordenação global) e
`draw_band` (rasterização por faixa). O provisório da F3 rodava a geometria
dentro do laço de bandas — seis bandas eram seis transformações da malha
inteira. E o algoritmo do pintor precisa de ordenação **global**: ordenar dentro
de cada banda daria uma ordem por faixa, que não é a mesma coisa.

O `Config` também está montado: os cinco fatores como parâmetros de template,
alimentados por macro do CMake. Uma combinação, um binário (R2, R3).

**As duas variantes não são simétricas, e é isso que o experimento compara:**

| | custo por quadro | custo por pixel | memória |
|---|---|---|---|
| paint order | ordenação O(n log n) | nenhum | 0 |
| z-buffer | limpar o buffer | leitura, comparação, escrita | 2 B/pixel |

Heapsort e não ordenação por raia: O(n log n) é a complexidade que o documento
(§2.2.2) usa na comparação com o z-buffer, e trocá-la por O(n) silenciosamente
mudaria o que está sendo comparado. Fica como discussão para o Cap. 6.

**As duas cenas de falha do algoritmo do pintor, produzidas sob demanda.** O
documento lista duas, e elas são distintas — eu tinha construído a primeira e
chamado de segunda:

- **Interpenetração**: triângulos que se atravessam. Nenhuma ordem por triângulo
  inteiro acerta, porque parte do triângulo está à frente do vizinho e parte
  atrás.
- **Ciclo de oclusão** (Figura 6): três lâminas que *não* se atravessam — em cada
  canto estão separadas em profundidade — mas cuja relação "está à frente de" é
  cíclica. A construção torna a impossibilidade aritmética: cada lâmina vai de
  z = 0 a z = 1, então **todas têm o mesmo z de centróide**. O critério de
  ordenação não tem sequer como desempatá-las.

Ambas produzem divergência mensurável contra o z-buffer, e as imagens são
gravadas em `build/test-artifacts/` a cada execução da suíte — material direto
para o Cap. 5.

**Achado inesperado, e ele contradiz uma leitura literal do documento.** O §2.7.3
diz que o backface culling não tem "impacto perceptível na qualidade visual
final". Com z-buffer, ligar e desligar o culling deveria dar imagem idêntica.
Dá — exceto por **um pixel em 76.800**, sobre a aresta em que duas faces do cubo
se encontram. Ali as duas faces têm profundidades que arredondam para o mesmo
valor de 16 bits; em empate o teste estrito `<` dá o pixel a quem chegou
primeiro, e o culling muda a ordem de submissão. A palavra "perceptível" está
correta, a igualdade estrita não — e o efeito vem da quantização do z-buffer, não
do culling. Vale uma linha no Cap. 5.

**Primeira medição de dois fatores cruzados** (host arm64, cena composta, 48
triângulos, 400 quadros, banda de 40):

| | função de aresta | scanline |
|---|---|---|
| z-buffer | 0,171 ms | 0,157 ms |
| paint order | 0,094 ms | 0,082 ms |

Paint order sai ~1,9× à frente: com 48 triângulos a ordenação é trivial e o teste
de profundidade por pixel é o que domina. Com 1.000 triângulos a conta inverte de
lado — é exatamente a interação que o desenho fatorial existe para capturar. Note
também que a vantagem do scanline encolhe de 15% (paint) para 9% (z-buffer): o
custo do teste de profundidade dilui a diferença de travessia. Interação entre
fatores, visível já com dois deles.

**Memória confirmada**: z-buffer de quadro inteiro 153.600 B; em banda de 40
linhas, 25.600 B. Paint order, zero.

### F5 — o que ficou pronto

**Os cinco fatores do desenho fatorial estão de pé.** Modelo de iluminação da
eq. 2 — ambiente, difusa e especular com expoente inteiro — mais os dois níveis
de sombreamento e a esfera de 396 triângulos que os distingue.

**Onde a iluminação é avaliada, e por quê.** No estágio de vértices, nunca por
pixel: plano avalia uma vez no centróide com a normal da face; Gouraud, três
vezes nos vértices com as normais dos vértices. O que varia por pixel é apenas a
interpolação. Avaliar por pixel seria Phong, fora do escopo (§4.2).

A intensidade viaja como **atributo do `ClipVertex`**, interpolada pelo recorte
junto com a normal. Sem isso, um triângulo cortado pelo plano near mostraria
descontinuidade de iluminação na aresta de corte.

**Interpola-se a intensidade, não a cor.** Três componentes de cor custariam o
triplo por pixel e dariam o mesmo resultado, já que todas escalam pelo mesmo
fator — o material é constante no triângulo. E `modulate()` opera direto em
RGB565, sem desempacotar para 888: metade das operações.

**O erro que a métrica de facetamento revelou.** A primeira versão contava
"quantos pares de pixels vizinhos mudam de cor", supondo que facetado = muitas
mudanças. É o **contrário**. Medido na esfera:

| | pares idênticos | saltos > 32 | salto máximo |
|---|---|---|---|
| plano | 92,3% | 4,0% | 241 |
| Gouraud | 66,9% | 0,4% | 99 |

O sombreamento plano produz **regiões constantes** — quase todo vizinho é
idêntico — separadas por poucos saltos grandes. O gradiente de Gouraud muda quase
todo pixel, mas suavemente. Facetado é *poucas* mudanças, *grandes*. O teste usa
os dois critérios juntos, que apontam em direções opostas: um sozinho seria
satisfeito por uma imagem chapada.

**Duas afirmações do documento, verificadas.** O §2.3.2 diz que em modelos de
faces planas mantém-se a normal por triângulo — e de fato, num cubo com especular
desligado, Gouraud produz imagem **bit a bit idêntica** ao plano. Com especular
ligado divergem, porque ele depende do vetor de visão, que varia ao longo da
face: o plano o avalia no centróide, Gouraud nos vértices. Os dois casos estão
testados.

**Medição do fator sombreamento** (esfera, 396 triângulos, 600 quadros, 5
repetições, mediana):

| | função de aresta | scanline |
|---|---|---|
| plano | 0,137 ms | 0,109 ms |
| Gouraud | 0,154 ms | 0,145 ms |

Gouraud custa ~33% a mais que o plano. E de novo a vantagem do scanline encolhe
quando o custo por pixel sobe — de 20% (plano) para 6% (Gouraud).

> **Aviso metodológico, aprendido na prática.** Uma execução única desta bateria
> mostrou a função de aresta *à frente* do scanline na esfera, invertendo o
> resultado do cubo. Parecia um achado — interação entre tamanho de triângulo e
> estratégia de travessia. Com 5 repetições **não se replicou**: a dispersão no
> host chega a ±30% por escalonamento do sistema operacional. Nenhum número de
> host deste plano deve ser lido como resultado; servem para detectar regressão e
> ordem de grandeza. É exatamente o que o §4.7 previne ao exigir N ≥ 3.

### F1b — o que ficou pronto

**O quinto fator fechado: a engine está completa.** As 32 configurações do
desenho fatorial existem.

**O trabalho real não foi o tipo, foi a auditoria de faixa.** Q16.16 representa
±32768; três lugares do pipeline convertiam inteiros grandes para escalar e
estourariam em silêncio — em `float` nenhum deles dá sinal:

| Local | Conta | Valor |
|---|---|---|
| `depth.hpp` | `from_int(65535)` | 4,29 × 10⁹ |
| `sink.hpp` | `from_int(area2)` | até 3,1 × 10⁸ |
| `clip.hpp` | `di * recip(di − dj)` | ilimitado se o denominador é pequeno |

Nos três casos o **resultado** é pequeno — uma baricêntrica em [0,1], um t de
recorte em [0,1], uma profundidade em [0,65535]. O que estourava era o caminho
até ele. A correção foi dar às traits três operações — `ratio(int,int)`,
`div(S,S)` e `to_unit16(S)` — que calculam o valor final sem passar por nenhum
intermediário fora da faixa. Elas melhoram o caminho `float` também, por
precisão.

**Um bug de linguagem que o compilador pegou.** `x << n` com `x` negativo é
**comportamento indefinido** em C++17 — só virou definido em C++20. Estava em
quatro pontos do `fixed.hpp`, incluindo `from_q15`, que recebe senos negativos a
cada quadrante. Trocado por multiplicação: mesmo código gerado, semântica
definida. (O deslocamento à *direita* de negativo é implementation-defined, não
indefinido, e é mantido de propósito: é o arredondamento para baixo que o ponto
fixo espera.)

**Precisão medida — o resultado surpreende para melhor:**

| Cena | Pixels divergentes | Delta máximo |
|---|---|---|
| Cubo, quadros 40 / 137 / 300 | **0% — bit a bit idêntico** | 0 |
| Cubo, quadro 0 | 5,5% | 4 |
| Esfera, Gouraud, 396 triângulos | 0,20% | 9 |

Delta 4 é **um LSB do canal verde de 6 bits** — a menor diferença não-nula
representável em RGB565. E 0% dos pixels divergentes são isolados: todos têm
vizinho divergente, ou seja a divergência é de quantização de iluminação em faces
inteiras, não de geometria deslocada. Q16.16 é visualmente indistinguível de
`float` nestas cenas.

> **O critério do teste é o delta máximo, não o percentual.** O percentual mede
> quantos pixels tocaram o degrau de quantização vizinho, não o quanto a imagem
> mudou — travá-lo seria travar um detalhe de arredondamento. O delta é que
> sustenta a afirmação que interessa: nenhum pixel é visivelmente diferente.

**Desempenho no host** (5 repetições, mediana):

| Cena | `float` | Q16.16 |
|---|---|---|
| Cubo, 12 triângulos | 0,089 ms | 0,157 ms (**1,8× mais lento**) |
| Esfera, 396 tri., Gouraud | 0,168 ms | 0,230 ms (**1,4× mais lento**) |

Esperado num arm64: a FPU faz multiplicação e soma em um ciclo, enquanto Q16.16
paga um produto de 64 bits e um deslocamento a cada multiplicação. **Não
extrapolar para o ESP32** — mas o resultado reforça o risco 3 deste plano: a
premissa de que ponto fixo é mais rápido vale para MCUs *sem* FPU, e o ESP32 tem
uma. O documento (§2.5.4) enuncia a técnica exatamente nesse contexto ("em
microcontroladores sem FPU"), então não há contradição com o texto — mas a
possibilidade de o ponto fixo perder no alvo precisa estar prevista na análise do
Cap. 5, e não ser tratada como anomalia.

### F7 — a engine no alvo

**Marco de validação mínima do §4.8 atingido.** O cubo gira no ESP32 físico.

**Hardware, identificado e não suposto.** `esptool` reporta **ESP32-D0WD-V3 rev
3.1**, dual core 240 MHz, 4 MB flash, sem PSRAM. Esse é o chip do **WROOM-32** —
o PICO-D4 se identificaria como tal. Ou seja, a variável de controle do documento
(§4.5.3, "DevKitC v4 com módulo ESP-WROOM-32") **está correta**; o que estava
errado era o perfil `board = pico32` herdado do projeto anterior, trocado por
`esp32dev`. Painel ST7789 240×320, SPI a 80 MHz.

**Desvio do documento, declarado.** O §4.3 diz "C/C++ sobre o ESP-IDF"; a
implementação usa **Arduino-ESP32 + TFT_eSPI**, que é um componente do ESP-IDF —
mesmo GCC, mesmo `esptool`, e `esp_timer_get_time()` e `heap_caps_get_info()`
(as duas fontes de instrumentação que o §4.3 e o §4.5.2 citam) funcionam
idênticas. A escolha foi de risco: este painel, nestes pinos, a esta frequência,
já estava comprovadamente funcionando com esta biblioteca. O custo é o runtime do
Arduino somado ao binário, o que afeta o valor **absoluto** da métrica 4 mas não
as comparações entre configurações. Um segundo backend sobre `esp_lcd` entra sem
tocar no núcleo, se a medição justificar.

**Risco 1 confirmado, quantificado e mitigado.** Primeira medição, transferência
bloqueante:

| | Desenho | Apresentação | Resultado |
|---|---|---|---|
| SPI bloqueante | 15,8 ms | **18,0 ms** | 30 fps |
| SPI com DMA, banda dupla | 15,5 ms | **6,5 ms** | **46 fps** |

Os 18,03 ms de apresentação eram absolutamente constantes — é a transferência do
barramento, não variação de cena. Contra 15,4 ms teóricos a 80 MHz; a diferença
é o `setAddrWindow` por banda. **54% do orçamento de quadro era barramento.**

Se as duas parcelas estivessem somadas num número só, a leitura seria "33 ms, no
limite do orçamento, engine no gargalo" — quando a engine usava 15 e o barramento
18. A separação das métricas, proposta no primeiro dia deste plano, é o que
tornou o diagnóstico possível **e** apontou a correção: sobrepor as duas com DMA
levou o quadro de `desenho + transferência` para `max(desenho, transferência)`,
e 30 fps viraram 46.

**Risco 2 confirmado com número exato.** O maior bloco contíguo livre no heap é
**110.580 bytes**. Um framebuffer de quadro inteiro custa **153.600**. Ele
simplesmente **não alocaria** — e o z-buffer de quadro inteiro, muito menos. A
renderização em bandas não era otimização, era condição de existência.
Curiosamente, o projeto anterior do autor já usava faixas de 8 linhas: a mesma
conclusão, alcançada empiricamente antes de ser deduzida aqui.

Orçamento estático medido no alvo, banda de 40 linhas:

| | Bytes |
|---|---|
| Banda (×2, para o DMA) | 51.200 |
| Z-buffer | 25.600 |
| Vértices + triângulos | 7.776 |
| **Total estático** | **84.576** |

**Uma armadilha de toolchain que vale registrar.** O Arduino-ESP32 impõe
`-std=gnu++11`, e sob C++11 uma função `constexpr` precisa ter corpo de um único
`return` — o que quebra metade da engine, e ainda faz `Framebuffer` deixar de ser
agregado (inicializadores de membro só são permitidos em agregados a partir do
C++14). Acrescentar `-std=gnu++17` em `build_flags` não resolve: o flag do
framework vem depois e vence. É preciso `build_unflags = -std=gnu++11`.

**Artefato conhecido: tearing.** As cores parecem piscar no painel. Diagnosticado
congelando o quadro: com a cena estática a imagem fica perfeitamente estável e as
cores corretas — logo o render é determinístico e o RGB565 está na ordem certa. O
piscar é o painel exibindo um quadro parcialmente atualizado, consequência de não
haver duplo buffer de tela inteira (que não cabe, ver risco 2). O DMA reduziu a
janela pela metade. **Não afeta o experimento**: as métricas de qualidade visual
são verificadas headless, com comparação exata de imagem, no host.

> **Observação metodológica para o Cap. 5.** Dos ~15,5 ms de desenho, uma parcela
> considerável é a limpeza das bandas: 320×240 escritas por quadro, iguais em
> todas as 32 configurações. Sendo constante, ela **comprime as diferenças
> relativas** entre configurações. Vale medi-la em separado antes da campanha,
> para que os percentuais reportados sejam sobre o trabalho que de fato varia.

### F6 — a memória, contada em vez de estimada

O portão desta fase era um `static_assert` de orçamento que passasse nas 32
configurações. Ele passa — e o caminho até ele mudou três decisões.

**O limite real não era o que o F7 mediu.** O F7 registrou "maior bloco livre de
heap: 110.580 B" e daí se deduziu um teto de ~195 KB. Errado, e a cena-modelo
revelou: o linker recusou com `region dram0_0_seg overflowed by 50592 bytes`. O
que limita não é o heap, é o **segmento estático**, cujo tamanho está escrito no
`memory.ld` do framework:

    dram0_0_seg = 0x2c200 - 0xdb5c = 124.580 B
    runtime do Arduino + TFT_eSPI    22.180 B  (medido, compilando a cena mínima)
    disponível para a engine        102.400 B

O heap vive **acima** da marca de 176 KB da DRAM, fora deste segmento — por isso
os 110 KB livres não contradiziam nada. O `static_assert` agora usa 102.400 B, e
uma configuração que não caiba falha com mensagem em vez de falhar no linker.

**48% do `ScreenTri` era código morto.** É o único array que cresce com a cena —
um por triângulo visível, 992 na cena-modelo. Ele carregava dois campos que
nenhuma das 32 configurações lê:

| Campo | Por que existia | Por que saiu |
|---|---|---|
| `normal[3]` | sombreamento de Phong | Phong está fora do escopo (§4.2); flat e Gouraud avaliam a eq. 2 no estágio de vértices e interpolam **intensidade** |
| `inv_w[3]` | correção perspectiva de atributos | é exigência da texturização (§2.4.2), também fora do escopo (§4.2) |

100 B → 52 B por triângulo. Na cena-modelo, 99.200 B → 51.584 B: **47 KB**, a
diferença entre caber e não caber. As imagens golden saíram bit a bit idênticas
depois da remoção, que é a prova de que os campos eram mesmo mortos.

**A altura da banda caiu de 40 para 16, e a medição diz que sai barato.** Mesmo
com o `ScreenTri` enxuto, a cena-modelo com z-buffer só cabe com banda ≤ 19.
Medido no host sobre uma órbita completa (512 quadros):

| Banda | Bandas/quadro | Setups/quadro | Desenho | Relativo |
|---|---|---|---|---|
| 240 (quadro inteiro) | 1 | 459 | 0,170 ms | 1,00× |
| 40 | 6 | 525 | 0,106 ms | 0,62× |
| 16 | 15 | 625 | 0,113 ms | **0,66×** |
| 8 | 30 | 781 | 0,121 ms | 0,71× |

Duas leituras, e a primeira é contraintuitiva: **o quadro inteiro é o pior caso,
não o melhor** — a banda cabe na cache e um framebuffer de 150 KB não. A segunda:
descer de 40 para 16 custa 6,6% de desenho e devolve 38 KB de SRAM.

**O *binning* foi medido e descartado.** A proposta era listas de triângulos por
banda, para que `draw_band` não varresse a cena inteira 15 vezes. Os números:
992 triângulos × 15 bandas = 14.880 rejeições baratas por quadro, das quais 625
viram setup de verdade. A rejeição usa só `min_y`/`max_y`, já calculados. O custo
estimado é de fração de milissegundo, contra ~12 KB de SRAM para as listas — na
cena onde a SRAM é justamente o recurso escasso. **Fica registrado como avaliado
e rejeitado com medição**, não como pendência, e vira nota do Cap. 6.

**O z-buffer só existe quando a política o exige.** O `main` do alvo declarava
`g_depth` incondicionalmente. Isso não é desperdício: é **erro de medição**. O
pico de SRAM é a métrica 3 do §4.5.2, e os 10 KB do buffer de profundidade são
exatamente a diferença que o fator "Visibilidade" deve mostrar. Reservado nos
dois casos, a métrica seria idêntica nas duas variantes e a comparação central do
trabalho não mediria nada. Confirmado no alvo: cena-modelo com z-buffer 117.180 B
de RAM contra 106.936 B com paint order.

### F8 — as quatro cenas e o aparato de medição

**A cena-modelo é o bule de Newell, tesselado a partir dos retalhos originais.**
O §4.6 pede ~1.000 triângulos; as malhas de bule que circulam prontas têm de
6.000 a 12.000, e reduzi-las exigiria simplificação por métrica de erro — um
algoritmo a mais para justificar. Mas o bule **não é originalmente uma malha**:
Newell o publicou em 1975 como 32 retalhos de Bézier bicúbicos, e toda malha de
bule é uma tesselação deles. `tools/teapot2obj.py` tessela no nível pedido:

    nível 4  ->  529 vértices, 992 triângulos

Normais **analíticas**, do produto vetorial das derivadas parciais — não a média
das faces vizinhas. Importa porque o fator "Sombreamento" compara flat contra
Gouraud: com normais aproximadas, parte da diferença medida viria do erro da
aproximação, e não da técnica (R6).

**Um erro que só a verificação pegou.** A primeira versão orientou os triângulos
pela normal analítica, e o resultado saiu **invertido** — o sinal de
`dP/du × dP/dv` depende de qual parâmetro o dado original chama de *u*, uma
convenção arbitrária. A engine não teria quebrado: desenharia o **interior** do
bule, em silêncio, e o backface culling descartaria exatamente as faces erradas.
Pego por dois testes: a normal no ápice da tampa, que só pode ser (0, +1, 0), e
saiu (0, −1, 0); e o **volume com sinal** da malha, que é positivo se e somente se
as faces estão anti-horárias vistas de fora — critério que não depende de
parametrização nenhuma, e que é o que o conversor usa agora.

O teste golden fecha a porta em definitivo: **numa superfície fechada, ligar o
backface culling não pode mudar a imagem**. Medido: 17 pixels em 76.800 (0,02%),
que são as aberturas reais do bule — a ponta do bico e a junção da tampa. Com a
orientação invertida, a divergência seria a silhueta inteira.

**As quatro cenas, medidas:**

| Cena | Tris | Cortados | Cobertura | Divergência do pintor |
|---|---|---|---|---|
| cubo | 12 | 50% | 13,3% | 0 px |
| esfera | 396 | 66% | 14,7% | 0 px |
| modelo (bule) | 992 | 54% | 11,5% | 69 px (0,09%) |
| composta | 48 | 50% | 12,2% | 181 px (0,24%) |

A divergência do pintor é a coluna que vai para o Cap. 5: o z-buffer é a
referência de correção, e a diferença é o erro do algoritmo do pintor naquela
cena. O bule erra na alça e no bico passando sobre o bojo; a cena composta erra
mais, porque são objetos separados cuja ordem por centróide é sensível à
disposição. A cobertura de tela é mantida entre 11% e 15% nas quatro de
propósito: com uma cena a 4% e outra a 15%, o tempo de rasterização das duas não
seria comparável.

**A órbita fecha em 512 quadros exatos.** O passo da câmera passou a ser 128
unidades de ângulo binário (0,703125°) em vez de "0,7 graus": 65536/128 = 512 sem
resto. A janela de coleta do harness é essa volta inteira, de modo que toda
configuração é medida sobre exatamente a mesma trajetória completa.

**O protocolo conta QUADROS, não segundos.** O §4.7 especifica 5 s de aquecimento
e 30 s de coleta. Com janelas de tempo, uma configuração rápida percorreria mais
órbitas que uma lenta e as duas seriam medidas sobre trechos diferentes da
trajetória — o que o §4.6 proíbe ao exigir trajetória idêntica. O harness usa 128
quadros de aquecimento (¼ de volta, descartados) e 512 de coleta (uma volta):
toda configuração renderiza o **mesmo** conjunto de quadros, e o que varia é o
tempo, que é o que se mede. **É um desvio do texto que serve à intenção do
texto** — e precisa ser declarado no Cap. 4.

**A impressão fica fora da região cronometrada.** As duas parcelas do quadro são
medidas pelo relógio interno antes de a linha ser impressa, então o custo da
serial não entra em nenhuma métrica. A taxa de quadros do §4.5.2 é derivada do
tempo por quadro, não do relógio de parede — que é o que torna isso possível.

**Validação ponta a ponta, no hardware.** Cena-modelo, configuração de
referência (float, função de aresta, z-buffer, flat, culling ligado):

    38,0 fps · desenho 18,55 ms · apresentação 7,78 ms
    0,0% dos quadros acima de 33 ms · estático 95.000 B · flash 331.840 B
    512 quadros coletados, cortados variando de 512 a 544 ao longo da órbita

**A premissa do projeto virou número.** A afirmação de que a engine não sabe onde
está rodando é verificável, e agora está verificada: host e alvo calculam o CRC-32
do mesmo quadro e imprimem o valor. Cena-modelo, 8 quadros:

| Quadro | Mac (arm64, clang) | ESP32 (Xtensa, GCC 8.4) |
|---|---|---|
| 0 | `8390C9F8` | `8390C9F8` |
| 1 | `D5ADB2E1` | `D5ADB2E1` |
| ... | (8 quadros) | idênticos |

Bate nas **duas** aritméticas. Em Q16.16 a igualdade era obrigatória — inteiro de
32 bits é o mesmo em qualquer arquitetura, e divergência ali seria bug. Em
`float` era apenas provável: nada garante que dois back-ends contraiam `a*b + c`
numa instrução fundida da mesma forma (o Xtensa tem MADD.S, o arm64 tem FMADD).
Bateu mesmo assim, nos 8 quadros.

O modo é um binário separado (`-D E3D_CHECKSUM`): varrer 77 mil bytes por quadro
dentro da região cronometrada contaminaria a medição.

**O `analyze.py` foi validado com dados sintéticos de efeito conhecido** antes de
existir dado real: injetados fx16 1,6×, culling 1,5×, Gouraud 1,25×, z-buffer
1,15× e scanline 1,1×, o script recuperou exatamente essa ordem de η². As tabelas
saem em LaTeX no formato das Normas UTP, prontas para `\input`.

**A variabilidade entre repetições foi medida, e é de 0,01%.** Com 41
combinações já repetidas na campanha, nenhuma reproduziu bit a bit — mas a
diferença média entre duas execuções da mesma configuração é de **2,35 µs**, com
máximo de 21 µs, sobre tempos de desenho da ordem de 19.000 µs. Isso é 0,012%.

Para comparação, a variação ENTRE QUADROS de uma mesma execução é de 17,7 a
19,2 ms (8,7%), e vem da órbita — que é idêntica em todas as configurações e
portanto se cancela na comparação. A consequência prática: qualquer efeito maior
que 0,01% vai dar significativo, e o desvio padrão entre repetições não é a
medida de incerteza relevante. O que separa uma configuração de outra é o
tamanho do efeito.

> **Um achado que muda como o Cap. 5 deve ser escrito.** Nos dados sintéticos, os
> valores de F ficaram na casa de 10⁵ e todo termo deu p < 0,001. Não é artefato
> do sintético: é o que acontece quando o alvo é determinístico e a variância
> entre repetições é quase nula. **Significância estatística vai ser trivial neste
> experimento; o que discrimina é o tamanho de efeito.** Por isso o η² é coluna
> obrigatória em toda tabela, e a discussão deve ser conduzida por ele.

### Definição de "pronto" por módulo

Nenhum fator é considerado concluído sem os cinco itens:

1. Interface (conceito de template) documentada no header
2. As **duas** variantes implementadas
3. Testes unitários das duas
4. Teste golden mostrando que produzem imagem equivalente
5. Contadores de instrumentação expostos ao `bench`

---

## 8. Fora de escopo

Registrado para evitar deriva. O documento já justifica cada exclusão:

- **Texturização** — §4.2 exclui explicitamente (custo de armazenamento, divisão por pixel, acesso aleatório).
- **Sombreamento de Phong** — §4.2 deixa como terceira variante opcional "caso o tempo permita". Tratar como opcional de verdade.
- **PSRAM** — mudaria a variável de controle "modelo do ESP32" (§4.5.3). Só entra se o F7 provar que a SRAM interna não fecha, e nesse caso vira decisão documentada, não conveniência.
- Carregamento de OBJ em runtime, sistema de arquivos, cena dinâmica, antialiasing, sombras, multi-thread no segundo núcleo.

O segundo núcleo do ESP32 merece uma nota: seria uma otimização legítima e tentadora (rasterizar num núcleo, transferir no outro), mas introduziria um fator não previsto no desenho fatorial. Fica como trabalho futuro no Cap. 6.

---

## 9. Ambiente

Verificado nesta máquina (macOS, arm64):

| Item | Situação |
|---|---|
| Apple clang 21 | ✅ presente |
| SDL2 2.32.0 | ✅ presente (`/opt/homebrew`) |
| Python 3.12.9 | ✅ presente |
| CMake | ❌ **instalar**: `brew install cmake ninja` |
| ESP-IDF | ❌ instalar antes do F0b; **fixar a versão** e registrar no relatório (§4.5.3) |

Para `analyze.py`: `pip install pandas scipy matplotlib`.

---

## 10. Próximos passos

1. **Encomendar** ILI9341 2,4" SPI + ESP32 DevKitC v4 — hoje, é o caminho crítico.
2. `brew install cmake ninja`.
3. Executar F0: esqueleto, HAL, `Framebuffer`, backend SDL2 + headless, primeiro teste golden.
4. Levar as duas sugestões de §3.1 e §5 ao orientador — desdobrar a métrica de tempo em render/present, e promover a divergência de pixels a métrica de qualidade visual. Ambas melhoram o Cap. 4 e nenhuma aumenta o escopo de implementação.

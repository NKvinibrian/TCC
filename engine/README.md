# e3d — engine 3D por rasterização em software

Artefato do Projeto de Graduação II. O plano completo está em [PLANO.md](PLANO.md);
os requisitos vêm de `../main.tex`, Capítulo 4.

## Compilar e rodar (host)

```bash
cmake -S . -B build -G Ninja
cmake --build build
./build/e3d_tests            # suíte completa
./build/e3d_demo             # viewer SDL2 — ESC ou Q para sair
```

Dependências: CMake ≥ 3.20, um compilador C++17, SDL2 (só para o viewer).
No macOS: `brew install cmake ninja sdl2`.

Sem SDL2 o projeto ainda compila: o backend `headless` e a suíte de testes não
dependem dele, e é assim que o CI roda.

### Opções do viewer

```bash
./build/e3d_demo --band 40          # renderiza em faixas de 40 linhas
./build/e3d_demo --scale 4          # amplia a janela (não afeta a renderização)
./build/e3d_demo --frames 400       # encerra após N quadros e reporta os tempos
./build/e3d_demo --scene sphere --shade gouraud
./build/e3d_demo --scene cycle --vis paint   # o ciclo de oclusão falhando
./build/e3d_demo --dump saida.ppm            # grava o último quadro
```

Cenas: `cube`, `sphere`, `model`, `composite`, `cycle`, `interp`, `wire`,
`pattern`. As quatro primeiras são as cenas-teste do experimento (§4.6) e vêm do
registro em `include/e3d/scenes/registry.hpp` — mesma malha, mesma trajetória e
mesma paleta que o alvo usa. As demais são ferramentas de depuração.
Fatores: `--raster edge|scanline`, `--vis zbuffer|paint`, `--shade flat|gouraud`,
`--no-cull`.

O quinto fator, a aritmética, é escolhido em tempo de compilação — como no
binário de medição (documento, §4.7). Por isso são dois executáveis:

```bash
./build/e3d_demo         # float
./build/e3d_demo_fixed   # Q16.16
```

### Qualidade visual

```bash
./build/e3d_qualidade dados/qualidade.csv          # 32 configurações x 4 cenas, órbita completa
./build/e3d_qualidade --dump 3 84 /tmp/composta    # imagens de diagnóstico de um quadro
```

Compara cada configuração, quadro a quadro, com a referência de mesmo
sombreamento (z-buffer, função de aresta, float, culling ligado). Conta como
divergência forte a diferença de mais de um degrau em algum canal do RGB565.
Roda no host porque host e ESP32 produzem o mesmo quadro bit a bit (verificado
por CRC, `-D E3D_CHECKSUM` no alvo e `--crc` no viewer).

## Campanha e análise

```bash
python3 tools/run_experiments.py --listar               # o que falta medir
python3 tools/run_experiments.py --reps 3               # campanha (retoma sozinha)
python3 tools/run_experiments.py --controle --filtro raster=edge --reps 1
tools/.venv/bin/python tools/analyze.py                 # tabelas e gráficos LaTeX
python3 tools/imagens.py                                # figuras de qualidade
```

A porta serial é detectada sozinha (`/dev/cu.usbserial-*`). Não altere o código
da engine com uma campanha em curso: cada configuração é recompilada a partir da
árvore de trabalho.

O tempo de quadro tem três parcelas, medidas pelo relógio do alvo: **geometria**
(o estágio geométrico, uma vez por quadro), **desenho** (o laço de faixas) e
**apresentação** (a espera pelo barramento). A medição de controle mede o desenho
sem rasterização, isto é, a limpeza das faixas:

```bash
python3 tools/run_experiments.py --controle --reps 1 \
    --filtro escalar=float raster=edge vis=zbuffer shade=flat cull=on
python3 tools/run_experiments.py --dados /tmp/faixa --extra "-D E3D_BAND_H=24" \
    --reps 1 --cenas cubo --filtro escalar=float raster=edge vis=zbuffer shade=flat cull=on
```

A segunda linha é uma medição auxiliar: `--extra` acrescenta macros a todas as
combinações e `--dados` grava fora da campanha.

`--frames` faz o viewer imprimir tempo de desenho e tempo de apresentação
separadamente. As duas parcelas competem pelo mesmo orçamento de 33 ms no ESP32
e precisam ser lidas em separado — ver PLANO.md, risco 1.

## Estrutura

| Diretório | Papel |
|---|---|
| `include/e3d/core/` | Framebuffer, cor, laço de bandas. Não conhece plataforma |
| `include/e3d/hal/` | `IDisplay`, `IClock`, `IInput` — a fronteira de portabilidade |
| `include/e3d/dev/` | Utilitários de desenvolvimento (não fazem parte da engine) |
| `include/e3d/scenes/` | As quatro cenas-teste e a trajetória de câmera do experimento |
| `backends/sdl2/` | Janela de desenvolvimento (macOS, Linux, Windows) |
| `backends/headless/` | Sem janela; base dos testes golden e do CI |
| `backends/esp32/` | Display ST7789 por TFT_eSPI com DMA, relógio do `esp_timer` |
| `apps/demo/` | Viewer interativo |
| `apps/qualidade/` | Métrica de qualidade visual (divergência contra a referência) |
| `esp32/` | Projeto PlatformIO do alvo (consome as mesmas fontes) |
| `assets/` | Cenas em OBJ ASCII, fonte dos cabeçalhos gerados |
| `tools/` | Conversores de malha, executor da campanha, análise estatística |
| `dados/` | Medições da campanha e tabelas geradas |
| `tests/` | doctest + referências golden |

## Testes

```bash
./build/e3d_tests                       # tudo
./build/e3d_tests -ts="*banda*"          # por nome do caso
cd build && ctest --output-on-failure
```

Quando um teste golden falha, as imagens produzidas ficam em
`build/test-artifacts/` para comparação lado a lado com a referência em
`tests/golden/data/`.

**Regenerar uma referência golden:** apague o `.ppm` correspondente em
`tests/golden/data/` e rode a suíte. Ela grava o arquivo e falha de propósito,
para que a nova referência seja inspecionada antes de ser versionada.

## Alvo (ESP32)

```bash
cd esp32
pio run -e esp32dev -t upload        # modo visual: renderiza e reporta por segundo
pio device monitor
```

O ambiente `bench` é o binário de medição: emite CSV pela serial, mede uma órbita
completa e para.

```bash
PLATFORMIO_BUILD_FLAGS="-D E3D_SCENE=2 -D E3D_SCALAR=::e3d::fx16" pio run -e bench -t upload
```

Macros de configuração — uma combinação por binário, como o §4.7 exige:

| Macro | Valores |
|---|---|
| `E3D_SCALAR` | `float` \| `::e3d::fx16` |
| `E3D_RASTER` | `::e3d::EdgeFunctionRaster` \| `::e3d::ScanlineRaster` |
| `E3D_VISIBILITY` | `::e3d::ZBuffer` \| `::e3d::PaintOrder` |
| `E3D_SHADER` | `::e3d::FlatShader` \| `::e3d::GouraudShader` |
| `E3D_CULL` | `true` \| `false` |
| `E3D_SCENE` | `0` cubo \| `1` esfera \| `2` modelo \| `3` composta |
| `E3D_BAND_H` | altura da banda (padrão 16 — ver `config.hpp`) |

## Campanha experimental

```bash
python3 tools/run_experiments.py --so-compilar   # todas as 128 combinações linkam?
python3 tools/run_experiments.py --reps 3        # a campanha inteira
python3 tools/run_experiments.py --listar        # o que ainda falta
```

Grava e mede uma combinação por vez, com repetições por reset (sem regravar), e
retoma de onde parou. Saída em `dados/quadros.csv` e `dados/execucoes.csv`.

```bash
python3 -m venv tools/.venv
tools/.venv/bin/pip install pandas scipy statsmodels matplotlib
tools/.venv/bin/python tools/analyze.py
```

Produz `dados/analise/` com as tabelas em LaTeX no formato das Normas UTP,
prontas para `\input` no Capítulo 5, mais os gráficos de interação.

## Cenas

```bash
python3 tools/teapot2obj.py --nivel 4                            # bule -> OBJ
python3 tools/obj2header.py assets/teapot.obj include/e3d/scenes/teapot.hpp
```

O OBJ e o cabeçalho gerado são **versionados**: compilar para o alvo não pode
depender de ter Python instalado, e ter os bytes exatos no histórico é o que
torna uma medição antiga reproduzível.

## Estado

Fases F0 a F9 concluídas — ver o roadmap em PLANO.md §7. A campanha foi refeita
em 03/10/2026, depois de três correções que não mudaram nenhuma imagem além do
arredondamento:

1. a geometria passou a ser cronometrada;
2. o estágio geométrico ilumina depois do culling e uma vez por vértice;
3. as baricêntricas usam o recíproco da área, e não mais uma divisão por pixel.

Os dados anteriores estão em `dados/descartado_*`, cada um com um LEIA-ME.

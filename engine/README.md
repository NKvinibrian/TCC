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

Cenas: `cube`, `sphere`, `composite`, `cycle`, `interp`, `wire`, `pattern`.
Fatores: `--raster edge|scanline`, `--vis zbuffer|paint`, `--shade flat|gouraud`,
`--no-cull`.

O quinto fator, a aritmética, é escolhido em tempo de compilação — como no
binário de medição (documento, §4.7). Por isso são dois executáveis:

```bash
./build/e3d_demo         # float
./build/e3d_demo_fixed   # Q16.16
```

`--frames` faz o viewer imprimir tempo de desenho e tempo de apresentação
separadamente. As duas parcelas competem pelo mesmo orçamento de 33 ms no ESP32
e precisam ser lidas em separado — ver PLANO.md, risco 1.

## Estrutura

| Diretório | Papel |
|---|---|
| `include/e3d/core/` | Framebuffer, cor, laço de bandas. Não conhece plataforma |
| `include/e3d/hal/` | `IDisplay`, `IClock`, `IInput` — a fronteira de portabilidade |
| `include/e3d/dev/` | Utilitários de desenvolvimento (não fazem parte da engine) |
| `backends/sdl2/` | Janela de desenvolvimento (macOS, Linux, Windows) |
| `backends/headless/` | Sem janela; base dos testes golden e do CI |
| `apps/demo/` | Viewer interativo |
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

## Estado

Fase F0 concluída — ver o roadmap em PLANO.md §7.

# TCC — Engine 3D por Rasterização em Software para Sistemas Embarcados

Contexto do projeto para agentes de IA e colaboradores.

## Identificação

- **Autor:** Vinicius Maestrelli Wiggers
- **Orientador:** Prof. Chauã Queirolo
- **Instituição:** Universidade Tuiuti do Paraná (UTP)
- **Curso:** Ciência da Computação
- **Disciplina atual:** Projeto de Graduação I (PG I)
- **Tema:** Desenvolvimento de uma engine 3D baseada em rasterização por software para sistemas embarcados, com foco no ESP32

## Prazos

| Data | Etapa |
|---|---|
| ~~21/03~~ | Proposta entregue (OK) |
| **09/05** | Checkpoint PG I — entrega do documento escrito |
| 13/06 | Entrega final PG I |

## Estrutura de arquivos

```
TCC/
├── main.tex              ← documento LaTeX principal (ÚNICO arquivo a editar)
├── referencias.bib       ← referências em BibLaTeX
├── main.pdf              ← saída compilada
├── CLAUDE.md             ← este arquivo
└── Documentos/
    ├── guia_TCC1.md                      ← guia interno de conteúdo (montado pelo autor)
    └── NormasTecnicasTuiuti-Ed-4.pdf     ← normas oficiais UTP (151 páginas)
```

Os demais arquivos na raiz (`main.aux`, `main.bcf`, `main.log`, etc.) são artefatos de compilação — podem ser regenerados.

## Como compilar

TinyTeX com biber. Da raiz do projeto:

```bash
export PATH="/home/vinicius/.TinyTeX/bin/x86_64-linux:$PATH"
latexmk -pdf main.tex
```

Para limpar e recompilar do zero:

```bash
latexmk -C main.tex && latexmk -pdf main.tex
```

O pacote `courier` foi instalado manualmente via `tlmgr install courier` — é dependência do `listings` para pseudocódigo.

## Estrutura do documento

Ordem final (ABNT/UTP):

1. Capa
2. Folha de rosto
3. Resumo + palavras-chave (PT)
4. Abstract + keywords (EN)
5. Lista de ilustrações
6. Sumário
7. **Capítulo 1** — Introdução
8. **Capítulo 2** — Fundamentação Teórica (5 seções)
   - 2.1 Computação Gráfica Tridimensional
   - 2.2 Rasterização por Software (inclui Paint Order)
   - 2.3 Matemática para Computação Gráfica
   - 2.4 Sistemas Embarcados
   - 2.5 Otimização para Hardware Limitado (inclui backface culling)
9. **Capítulo 3** — Trabalhos Relacionados (5 trabalhos + quadro comparativo)
10. Referências

## Normas UTP aplicadas

O documento segue a 4ª edição das Normas Técnicas UTP (2024). Principais decisões — página da norma entre parênteses:

- **Fonte:** Times New Roman 12pt no corpo, 10pt em notas/legendas/paginação (p.15)
- **Margens:** 3 cm esq./sup., 2 cm dir./inf. (p.16)
- **Espaçamento:** 1,5 no texto; simples em citações longas, notas, legendas, referências (p.17)
- **Parágrafo:** recuo de 1,25 cm (p.17)
- **Paginação:** Times 10pt, canto superior direito, visível a partir da Introdução (p.17)
- **Títulos:** mesmo tamanho do corpo (12pt); chapter negrito + MAIÚSCULAS; section MAIÚSCULAS sem negrito; subsection inicial maiúscula sem negrito (p.16)
- **Capa:** UNIVERSIDADE, AUTOR, TÍTULO, CIDADE, ANO — todos em MAIÚSCULAS + negrito + 12pt (p.29)
- **Folha de rosto:** igual à capa, mais nota explicativa a 8 cm da margem esquerda, Times 10, espaçamento simples, sem negrito, contendo o orientador (p.31)
- **Palavras-chave:** separadas por ponto-e-vírgula, finalizadas por ponto (p.36)
- **Figuras:** identificação acima (`Figura N – Título`), fonte abaixo em Times 10 (p.20–22)
- **Tabelas:** mesmas regras das figuras (p.24–25)
- **Referências:** centralizado, 12pt negrito; entradas em ordem alfabética, espaçamento simples, linha em branco entre entradas (p.64)
- **Citações:** sistema autor-data (p.52)

### Customizações no main.tex que forçam conformidade

O `abntex2` por padrão **não** está em conformidade com a UTP — é mais próximo da ABNT genérica. As diferenças estão corrigidas no preâmbulo do `main.tex`, no bloco "Conformidade UTP":

- `\ABNTEX*fontsize` forçado a `\normalsize` para todos os níveis (default é `\Large`/`\large`)
- `\ABNTEXsectionfont`, `\ABNTEXsubsectionfont`, `\ABNTEXsubsubsectionfont` redefinidos para `\normalfont` (remove negrito)
- `\cftsectionfont` etc. idem no sumário
- `pagestyle` `abntheadings` e `plain` redefinidos para mostrar apenas o número da página (sem cabeçalho "Capítulo X")
- `\makeheadrule{...}{\textwidth}{0pt}` remove a régua horizontal
- `\imprimircapa` e `\folhaderostocontent` reescritos para refletir o layout UTP
- `hyperref` com `hidelinks` (sem molduras coloridas em links internos)

Qualquer mudança nessa região precisa ser checada contra o PDF renderizado (e, idealmente, contra o PDF das normas em `Documentos/NormasTecnicasTuiuti-Ed-4.pdf`).

## Decisões de conteúdo relevantes

- **Algoritmo do Pintor (Paint Order) em vez de z-buffer:** escolhido para economizar ~150 KB de SRAM no ESP32 (resolução 320×240, 16 bits/pixel). Limitação conhecida — falha em triângulos que se intersectam ou formam ciclos de oclusão — é aceita e declarada no texto; cenas-alvo são objetos convexos simples.
- **Aritmética de ponto fixo Q16.16:** adotada para permitir operação em MCUs sem FPU ou com FPU lenta.
- **Backface culling:** apresentado como técnica e descrito como expectativa a ser **medida experimentalmente** em PG II. A autocitação `wiggers2026` (artigo não publicado) foi **removida** por correção da banca (Prof. Angela) — não usar trabalho do próprio autor não publicado como evidência consolidada.
- **Plataforma-alvo:** ESP32. Arduino UNO é mencionado apenas como contraste (limite inferior de restrição).

## Pendências

- `referencias.bib`: a entrada `wiggers2026` foi **removida** (autocitação não publicada, vetada pela banca). Resolvido.
- Conteúdo do Capítulo 1 (Introdução) e demais capítulos podem ser expandidos — a versão atual cumpre o mínimo exigido pelo guia para o checkpoint, mas não há limite superior.
- Elementos opcionais **não** incluídos (a norma os permite, não exige): dedicatória, agradecimentos, epígrafe.

## Ao trabalhar neste projeto

- **Nunca edite o PDF diretamente** — sempre via `main.tex`, depois recompile.
- **Antes de alterar formatação,** consulte as páginas da norma listadas acima. O arquivo `Documentos/NormasTecnicasTuiuti-Ed-4.pdf` é a fonte autoritativa.
- **Antes de alterar conteúdo técnico,** consulte `Documentos/guia_TCC1.md` — é o roteiro de assuntos que o autor montou com base na orientação.
- **Texto em português brasileiro.** Usar `\emph{}` para termos em inglês (engine, software, pipeline, etc.).
- **Para figuras novas:** preferir TikZ a imagens externas (mantém o projeto autocontido).
- **Após qualquer edição em main.tex,** recompilar com `latexmk -pdf main.tex` e conferir visualmente. Zero warnings de refs/citações pendentes é a meta.

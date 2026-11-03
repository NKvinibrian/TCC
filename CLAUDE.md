# TCC — Engine 3D por Rasterização em Software para Sistemas Embarcados

Contexto do projeto para agentes de IA e colaboradores.

## Identificação

- **Autor:** Vinicius Maestrelli Wiggers
- **Orientador:** Prof. Chauã Queirolo
- **Instituição:** Universidade Tuiuti do Paraná (UTP)
- **Curso:** Ciência da Computação
- **Disciplina atual:** Projeto de Graduação II (PG II) — 2º semestre de 2026
- **Tema:** Desenvolvimento de uma engine 3D baseada em rasterização por software para sistemas embarcados, com foco no ESP32

## Prazos

O cronograma institucional em `Documentos/` é o de 2026-1. Pelo cronograma previsto no PG I (já fora do `main.tex`), o PG II tem checkpoint por volta da semana 11 (outubro/2026: metodologia e implementação documentadas) e entrega para banca na semana 16 (fim de novembro/2026), seguida de apresentação oral (15–20 min) e arguição. Após a banca: correções em até 7 dias e Apêndice CC4 (autorização de publicação). Confirmar as datas exatas de 2026-2 com o curso.

## Estrutura de arquivos

```
TCC/
├── main.tex              ← documento LaTeX principal
├── referencias.bib       ← referências em BibLaTeX
├── main.pdf              ← saída compilada
├── checa_inicio_linha.sh ← lista linhas do PDF que começam com símbolo/número
├── figuras/              ← figuras externas (Pineda, traduzidas)
├── Documentos/           ← normas UTP, guia, cronograma, PDF corrigido pelo orientador
└── engine/               ← o artefato (C++17), ver engine/README.md e engine/PLANO.md
    ├── dados/            ← CSVs da campanha; dados/analise/ é GERADO (não editar à mão);
    │                       descartado_*/ e diagnosticos/ guardam as medições anteriores às correções
    └── tools/            ← run_experiments.py, analyze.py, imagens.py
```

Os demais arquivos na raiz (`main.aux`, `main.bcf`, `main.log`, etc.) são artefatos de compilação.

## Como compilar

No macOS (MacTeX em `/Library/TeX/texbin`), da raiz do projeto:

```bash
latexmk -pdf main.tex
```

As tabelas e gráficos do Cap. 6 e do Apêndice B vêm de `engine/dados/analise/` por `\input`, e os números citados no texto vêm de macros em `engine/dados/analise/numeros.tex`, carregado no preâmbulo. Para regenerá-los:

```bash
engine/tools/.venv/bin/python engine/tools/analyze.py   # tabelas e gráficos (pgfplots)
python3 engine/tools/imagens.py                         # figuras de qualidade (PNG)
```

## Estrutura do documento

1. Capa, folha de rosto, **folha de aprovação** (exigida para banca, UTP p.33–34)
2. Resumo, Abstract, Listas de Figuras, de Quadros e de **Tabelas**, Sumário
3. Cap. 1 Introdução · Cap. 2 Fundamentação Teórica · Cap. 3 Trabalhos Relacionados
4. Cap. 4 Metodologia · Cap. 5 Desenvolvimento do Artefato · **Cap. 6 Resultados e Discussão** · Cap. 7 Conclusão
5. Referências · Apêndice A (compilação e reprodução) · Apêndice B (resultados por configuração)

## Normas UTP aplicadas

O documento segue a 4ª edição das Normas Técnicas UTP (2024). Principais decisões — página da norma entre parênteses:

- **Fonte:** Times New Roman 12pt no corpo, 10pt em notas/legendas/paginação (p.15)
- **Margens:** 3 cm esq./sup., 2 cm dir./inf. (p.16)
- **Espaçamento:** 1,5 no texto; simples em citações longas, notas, legendas, referências (p.17)
- **Parágrafo:** recuo de 1,25 cm (p.17)
- **Paginação:** Times 10pt, canto superior direito, visível a partir da Introdução (p.17)
- **Títulos:** mesmo tamanho do corpo (12pt); chapter negrito + MAIÚSCULAS; section MAIÚSCULAS sem negrito; subsection inicial maiúscula sem negrito; indicativo numérico separado do título por **um espaço** (`\setsecnumformat`) (p.16)
- **Capa / folha de rosto / folha de aprovação:** p.29, p.31, p.33–34
- **Palavras-chave:** separadas por ponto-e-vírgula, finalizadas por ponto (p.36); no abstract, o rótulo é "Key words", em duas palavras (p.37)
- **Figuras:** identificação acima (`Figura N – Título`), fonte abaixo em Times 10, e chamada no texto pelo número (p.20–22)
- **Tabela × Quadro (p.24–26):** dados com tratamento estatístico vão em **Tabela** (ambiente `tabela`, traço só no topo, sob o cabeçalho e no fim: `\toprule`/`\midrule`/`\bottomrule`; grupos de linhas separados por `\addlinespace`, nunca por traço interno; sem bordas laterais); características e relações sem cálculo vão em **Quadro** (ambiente `table`, contorno completo)
- **Referências:** centralizado, 12pt negrito; ordem alfabética, espaçamento simples (p.64); só o título em negrito — subtítulo vai no campo `subtitle` do `.bib`; intervalos de página com hífen (p.92)
- **Citações:** sistema autor-data (p.52); citações múltiplas em ordem alfabética (`sortcites`, p.58); *et al.* em itálico (p.23, 56)
- **FONTE de ilustração extraída de outra obra:** sobrenome, ano e **página** (`FONTE: Pineda, 1988, p.~17 (Adaptado).`); se a ilustração é do autor a partir de várias obras, `FONTE: O autor, com base em …` (p.21–22)
- **Siglas (p.20):** na primeira ocorrência no texto, nome por extenso seguido da sigla; se estrangeira, também o original: `tradução~(\emph{Original Name}~-- SIGLA)`. Só entram na Lista de Siglas as que aparecem no texto.
- **Legendas e FONTEs em espaço simples** (p.17): toda FONTE termina com `\par` dentro do grupo, `{\footnotesize FONTE: …\par}`, senão a linha de 10 pt herda a entrelinha de 12 pt
- **Resumo e abstract na voz ativa, terceira pessoa** (p.36): "desenvolve", "mede", "o trabalho conclui", e não "desenvolveu-se", "foram medidas"
- **Fonte Times também na matemática** (`newtxmath`; não carregar `amssymb`) (p.15)
- **Uma linha em branco entre título e texto** (p.16, 38, 43, 64), também em listas, sumário, referências e apêndices

### Exigências tipográficas do orientador (correção do PG I)

- Nenhuma linha começando com símbolo ou número: unir com `~` à palavra anterior (`de~33~ms`, `quadro~---`, `Seção~\ref{}`, `pixel~\cite{}`). Conferir com `bash checa_inicio_linha.sh main.pdf` (acentos iniciais e listas numeradas são falsos positivos).
- Não deixar espaço em branco sobrando no fim de página; evitar linhas órfãs e viúvas. O vão aparece quando um flutuante `[H]` não cabe: use `[htbp]` nele (nas tabelas geradas, `posicao="htbp"` em `tabela_latex` do `analyze.py`); se o flutuante for o último de uma seção, a barreira do `placeins` o segura, e `\semBarreira` antes do `\section` seguinte a dispensa só ali.
- Rótulos de figuras traduzidos para o português.
- Nomes de cena em fonte normal (Cubo, Esfera, Modelo, Composta), não em versalete.
- "este trabalho" em vez de "o presente trabalho".

### Customizações no main.tex que forçam conformidade

O `abntex2` por padrão **não** está em conformidade com a UTP. As diferenças estão corrigidas no preâmbulo do `main.tex`: tamanhos e pesos de título, sumário, cabeçalho só com número de página, capa e folha de rosto reescritas, `hidelinks`, `\urlstyle{same}`, penalidades de órfãs/viúvas, o float `tabela` (pacote `newfloat`) e a folha de aprovação (`\imprimirfolhadeaprovacaoUTP`). Atenção: `\imprimirfolhaderosto*` lê um argumento obrigatório — mantenha o `{}` explícito.

Espaçamentos: `\afterchapskip` e `\setafter(sub)(sub)secskip` = `\baselineskip` (uma linha em branco após o título), `\cftbeforechapterskip` = 0 e `\newfloatsetup{chapterlistsgap=0pt}` (sumário e listas com 1,5 uniforme). Listagens com `xleftmargin`/`framexleftmargin` para que números de linha e moldura fiquem dentro da margem de 3 cm. Não redefinir a string `andothers` com `\emph`: o estilo `abnt` já a põe em itálico, e o itálico duplo volta ao redondo.

## Decisões de conteúdo relevantes

- **Orientação enviada a todos por um dos orientadores do TCC (e-mail, novembro/2026):** o documento não tem mais cronograma, e o capítulo final se chama "Conclusão", não "Considerações Finais".
- **Desenho experimental: 5 fatores, 32 configurações** (visibilidade, rasterização, sombreamento, aritmética, backface culling) × 4 cenas × 3 repetições. O orientador sugeriu reduzir o escopo no PG I e a versão corrigida chegou a fixar Q16.16; em 03/10/2026 o autor decidiu manter a aritmética como fator complementar, porque a implementação já estava pronta e o ESP32 tem FPU (Q16.16 mede ~40% mais lento).
- **Correção da normal da face em Q16.16 (03/10/2026):** a métrica de qualidade visual revelou que o produto vetorial truncado a Q16.16 estragava a normal de triângulos pequenos (bule com sombreamento plano). `face_normal` ganhou sobrecarga fx16 em 64 bits; os binários float saíram idênticos; as execuções fx16 anteriores estão em `engine/dados/descartado_fx16_pre_correcao/`.
- **Campanha refeita duas vezes em 03/10/2026, com os dados anteriores preservados em `engine/dados/descartado_*`.**
  - *Sem geometria:* o binário de medição não cronometrava o estágio geométrico (`begin_frame`), e a ordenação do pintor ficava fora de qualquer métrica. Agora o tempo de quadro tem três parcelas: geometria, desenho e apresentação.
  - *Divisão por pixel:* as baricêntricas eram calculadas com três divisões por pixel, o que penalizava o z-buffer e o Gouraud. Agora o recíproco da área é calculado uma vez por triângulo.
  - *Outras correções no mesmo pacote:* iluminação depois do culling, Gouraud iluminando uma vez por vértice, heapsort com buraco e divisões de 32 bits no scanline.
  - *Verificação:* nenhuma das correções altera imagens além de arredondamento (576 pixels em 65.536 quadros), e o CRC do computador e o do ESP32 continuam idênticos.
- **Análise dos fatores sobre o tempo de processamento (geometria + desenho).** O tempo total tem um piso imposto pelo barramento SPI (~16 ms), que a ANOVA leria como interação espúria. O total, os FPS e o orçamento de 33 ms são reportados à parte.
- **Qualidade visual** é medida no computador (`e3d_qualidade`), porque host e ESP32 produzem o mesmo quadro bit a bit (CRC).
- **Backface culling e algoritmo do pintor:** o pintor é exato em objetos convexos só com culling ligado. A autocitação `wiggers2026` foi removida por correção da banca — não usar trabalho do próprio autor não publicado como evidência.
- **kim2006 foi removida** (não verificável); a base de ponto fixo é `pulli2007`, e o ganho da FPU na Espressif é `spagnolo2025`.

## Ao trabalhar neste projeto

- **Nunca edite o PDF nem `engine/dados/analise/` à mão** — sempre via `main.tex` ou os scripts, depois recompile.
- **Não altere o código da engine durante uma campanha de medição:** o `run_experiments.py` recompila a partir da árvore de trabalho a cada configuração. Para experimentar, use um `git worktree`.
- **Antes de alterar formatação,** consulte a norma em `Documentos/NormasTecnicasTuiuti-Ed-4.pdf`.
- **Texto em português brasileiro.** Usar `\emph{}` para termos em inglês (engine, software, pipeline, etc.).
- **Para figuras novas:** preferir TikZ/pgfplots a imagens externas.
- **Após qualquer edição em main.tex,** recompilar e conferir: zero avisos de referência, citação ou overfull é a meta.

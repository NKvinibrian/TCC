# Guia de Montagem — TCC 1 (PG I)
**Vinicius Maestrelli Wiggers**  
**Tema:** Desenvolvimento de uma Engine 3D Baseada em Rasterização por Software para Sistemas Embarcados  
**Orientador:** Prof. Chauã Queirolo | **Universidade Tuiuti do Paraná**

---

## Prazos Críticos

| Data | Etapa |
|------|-------|
| ✅ 21/03 | Entrega da proposta — **OK recebido** |
| **09/05** | Checkpoint PG I — entrega do documento escrito |
| 13/06 | Entrega final para avaliação do PG I |

---

## Estrutura do Documento (ordem final)

```
1. Capa
2. Folha de Rosto
3. Resumo Preliminar + Palavras-chave
4. Lista de Ilustrações
5. Sumário
6. Capítulo 1 — Introdução
7. Capítulo 2 — Fundamentação Teórica
8. Capítulo 3 — Trabalhos Relacionados
9. Referências
```

> **Atenção:** A ordem de *escrita* não precisa seguir a ordem final.  
> Escreva nessa sequência: Trabalhos Relacionados → Fundamentação → Introdução → Pré-textuais.

---

## Ordem Recomendada de Escrita

```
1º  Trabalhos Relacionados   (já tem base na proposta, só expandir)
2º  Fundamentação Teórica    (maior capítulo, mais tempo)
3º  Introdução               (escreve por último — resume tudo)
4º  Pré-textuais             (capa, sumário — mecânico)
```

---

## Capítulo 1 — Introdução

**O que escrever:**
- Contexto geral: computação gráfica 3D está em jogos, simulações, IoT
- Problema: engines modernas dependem de GPU — inviável em embarcados
- Justificativa: rasterização por software como solução histórica e viável
- O que este trabalho propõe: engine 3D por software para ESP32
- Como o documento está organizado (último parágrafo)

**Dica:** Escreva por último. Quando a fundamentação e os trabalhos relacionados estiverem prontos, a introdução flui naturalmente.

---

## Capítulo 2 — Fundamentação Teórica

### Estrutura das seções

```
2.1  Computação Gráfica Tridimensional
2.2  Rasterização por Software
2.3  Matemática para Computação Gráfica
2.4  Sistemas Embarcados
2.5  Otimização para Hardware Limitado
```

---

### 2.1 Computação Gráfica Tridimensional

**O que abordar:**
- Definição de computação gráfica 3D
- Conceito de pipeline gráfico (sequência de etapas)
- Representação de objetos por malhas de triângulos
- Espaços de coordenadas: object space → world space → camera space → screen space

**Figura obrigatória — Pipeline Gráfico:**

```
┌─────────────┐    ┌──────────────────┐    ┌───────────┐    ┌──────────┐    ┌─────────────┐    ┌──────────────┐    ┌────────┐
│  Vértices   │───▶│  Transformações  │───▶│  Projeção │───▶│ Clipping │───▶│ Ordenação   │───▶│ Rasterização │───▶│ Pixels │
│    3D       │    │  (Model→World    │    │Perspectiva│    │          │    │ (Paint Order│    │ (Triângulos) │    │ na Tela│
│             │    │  →Camera space)  │    │           │    │          │    │  por Z)     │    │              │    │        │
└─────────────┘    └──────────────────┘    └───────────┘    └──────────┘    └─────────────┘    └──────────────┘    └────────┘
```

Monte essa figura no LaTeX com TikZ ou inclua como imagem PNG.  
**Legenda ABNT:** `Figura 1 – Pipeline gráfico de rasterização por software`  
**Fonte:** `Fonte: adaptado de Gambetta (2021).`

**Referências para citar:** Gambetta (2021), Shirley & Marschner (2009), Foley et al. (1997)

---

### 2.2 Rasterização por Software

**O que abordar:**
- Definição de rasterização: converter primitivas vetoriais em pixels
- Algoritmo de rasterização por scanline
- **Algoritmo do Pintor (Paint Order):** definição, funcionamento, pseudocódigo
- Projeção perspectiva: fórmula e matriz

**Como funciona o Paint Order:**  
Em vez de manter um buffer de profundidade por pixel, o algoritmo do Pintor ordena todos os triângulos da cena do mais distante para o mais próximo (em relação à câmera) e os desenha nessa ordem — assim os triângulos da frente sobrescrevem os de trás naturalmente, como um pintor que pinta o fundo antes dos elementos em primeiro plano.

**Vantagem para embarcados:** não precisa de um zbuffer extra do tamanho do framebuffer (no ESP32 isso economiza até 150KB de SRAM em 320x240).

**Limitação conhecida:** o Paint Order falha em cenas com triângulos que se intersectam ou que formam ciclos de oclusão (triângulo A na frente de B, B na frente de C, C na frente de A). Vale mencionar essa limitação no TCC e justificar por que ela é aceitável no seu contexto.

**Pseudocódigo do Paint Order:**

```
1. Para cada triângulo T, calcular Z_médio (profundidade do centróide)
2. Ordenar lista de triângulos por Z_médio (maior Z primeiro = mais distante)
3. Para cada triângulo T na lista ordenada:
       Rasterizar T no framebuffer
       (triângulos mais próximos sobrescrevem os mais distantes)
```

**Figura sugerida — Rasterização por Scanline:**

```
        *
       ***        ← scanline percorre linha por linha
      *****          preenchendo pixels entre as bordas
     *******          esquerda e direita do triângulo
    *********
```

**Referências para citar:** Gambetta (2021), Abrash (1997), Foley et al. (1997)

---

### 2.3 Matemática para Computação Gráfica

**O que abordar:**
- Vetores: operações, produto escalar, produto vetorial
- Matrizes 4x4 em coordenadas homogêneas
- Transformações: translação, rotação, escala
- Aritmética de ponto fixo (Q-format) para MCUs sem FPU

**Matriz de transformação composta (LaTeX):**

```latex
\begin{equation}
M = M_{projeção} \cdot M_{view} \cdot M_{model}
\end{equation}
```

**Matriz de projeção perspectiva (LaTeX):**

```latex
\begin{equation}
P = \begin{bmatrix}
\frac{f}{aspect} & 0 & 0 & 0 \\
0 & f & 0 & 0 \\
0 & 0 & \frac{z_{far}+z_{near}}{z_{near}-z_{far}} & \frac{2 \cdot z_{far} \cdot z_{near}}{z_{near}-z_{far}} \\
0 & 0 & -1 & 0
\end{bmatrix}
\end{equation}
```

onde `f = 1/tan(fov/2)`

**Nota sobre ponto fixo:**  
Em MCUs sem FPU, substituir `float` por inteiros Q16.16:
```
valor_real = 3.14  →  inteiro = 3.14 × 65536 = 205887
operação:  a * b   →  (a * b) >> 16
```

**Referências para citar:** Shirley & Marschner (2009), Kim et al. (2006), Gambetta (2021)

---

### 2.4 Sistemas Embarcados

**O que abordar:**
- Definição de sistemas embarcados
- Características do ESP32: dual-core 240MHz, 520KB SRAM, FPU, Wi-Fi/BT
- Arduino: limitações (16MHz, 2KB SRAM) — extremo de restrição
- Programação em C/C++ para embarcados: cuidados com alocação dinâmica

**Tabela comparativa para incluir:**

| Característica | Arduino UNO | ESP32 | PC (referência) |
|----------------|-------------|-------|-----------------|
| Clock | 16 MHz | 240 MHz | 3+ GHz |
| SRAM | 2 KB | 520 KB | GBs |
| FPU | Não | Sim | Sim |
| GPU | Não | Não | Sim |
| Linguagem | C/C++ | C/C++ | Qualquer |

**Referências para citar:** Barr & Massa (2006), datasheet ESP32 (Espressif, 2023)

---

### 2.5 Otimização para Hardware Limitado

**O que abordar:**
- Aritmética de ponto fixo (aprofundar da seção 2.3)
- Redução de resolução do framebuffer
- Loop unrolling, eliminação de divisões
- **Backface Culling** ← usar seu artigo aqui!
- Cache-friendly memory access

**Backface Culling — citar seu próprio artigo:**

```
O backface culling descarta triângulos cuja normal aponta para 
longe do observador. O critério é o produto escalar entre a 
normal da face e o vetor de visão:

  Se (N · V) ≤ 0  →  face traseira  →  descartar
  Se (N · V) > 0  →  face visível   →  renderizar
```

Conforme demonstrado por Wiggers (20XX), essa técnica reduz em até 
50% o número de triângulos processados pelo pipeline, sem impacto 
na qualidade visual final.

**Como citar seu artigo no LaTeX:**
```latex
% No texto:
conforme demonstrado por \cite{wiggers2024backface}

% No arquivo .bib:
@article{wiggers2024backface,
  author  = {Wiggers, Vinicius Maestrelli},
  title   = {Impacto do Backface Culling sobre Algoritmos de Rasterização 3D},
  journal = {[nome do evento/revista]},
  year    = {20XX},
}
```

**Referências para citar:** Abrash (1997), Kim et al. (2006), **Wiggers (20XX)**

---

## Capítulo 3 — Trabalhos Relacionados

**Estrutura de cada trabalho relacionado:**
1. Apresentar o trabalho (autor, ano, objetivo)
2. Descrever a metodologia/solução adotada (~1 parágrafo)
3. Relacionar com o seu trabalho (similaridade e diferença)

**Os 5 trabalhos (já na sua proposta):**

| # | Trabalho | Similaridade com o seu |
|---|----------|------------------------|
| 1 | Abrash (1997) — Graphics Programming Black Book | Rasterização sem GPU, otimização de CPU |
| 2 | Bellard (1997) — TinyGL | Pipeline OpenGL completo em software |
| 3 | Kim et al. (2006) — Fixed-Point Arithmetic | Hardware embarcado + aritmética ponto fixo |
| 4 | Gambetta (2021) — Computer Graphics from Scratch | Pipeline 3D completo documentado passo a passo |
| 5 | Sanglard (2009) — Code Reviews | Arquitetura de engines comerciais em hardware limitado |

**Quadro comparativo obrigatório (ABNT):**

| Trabalho | Sem GPU | Embarcado | Rasterização | Pipeline Completo |
|----------|---------|-----------|--------------|-------------------|
| Abrash (1997) | Sim | Não | Sim | Não |
| Bellard (1997) | Sim | Não | Sim | Sim |
| Kim et al. (2006) | Sim | Sim | Não | Não |
| Gambetta (2021) | Sim | Não | Sim | Sim |
| Sanglard (2009) | Sim | Não | Sim | Não |
| **Este trabalho** | **Sim** | **Sim** | **Sim** | **Sim** |

---

## Referências (ABNT)

```
ABRASH, Michael. Michael Abrash's graphics programming black book. 
Albany: Coriolis Group, 1997.

BARR, Michael; MASSA, Anthony. Programming embedded systems: with C 
and GNU development tools. 2. ed. Sebastopol: O'Reilly Media, 2006.

BELLARD, Fabrice. TinyGL: a small implementation of OpenGL. 1997. 
Disponível em: https://bellard.org/TinyGL. Acesso em: mar. 2026.

ESPRESSIF SYSTEMS. ESP32 technical reference manual. 2023. 
Disponível em: https://docs.espressif.com. Acesso em: mar. 2026.

FOLEY, James D. et al. Computer graphics: principles and practice. 
2. ed. Reading: Addison-Wesley, 1997.

GAMBETTA, Gabriel. Computer graphics from scratch. 
San Francisco: No Starch Press, 2021.

KIM, Hyunseung et al. Fixed-point arithmetic for 3D graphics on 
microcontrollers. In: INTERNATIONAL SYMPOSIUM ON CIRCUITS AND SYSTEMS, 
2006. Proceedings [...]. IEEE, 2006.

SANGLARD, Fabien. Game engine black book: Wolfenstein 3D. 2009. 
Disponível em: https://fabiensanglard.net. Acesso em: mar. 2026.

SHIRLEY, Peter; MARSCHNER, Steve. Fundamentals of computer graphics. 
3. ed. Natick: A K Peters, 2009.

WIGGERS, Vinicius Maestrelli. Impacto do backface culling sobre 
algoritmos de rasterização 3D. [completar com evento/revista e ano].
```

---

## O que NÃO precisa estar pronto no Checkpoint (09/05)

- ❌ Código implementado
- ❌ Resultados ou testes
- ❌ Metodologia detalhada (fica para PG II)
- ❌ Conclusão final

## O que PRECISA estar pronto no Checkpoint (09/05)

- ✅ Introdução
- ✅ Fundamentação Teórica completa
- ✅ Trabalhos Relacionados com quadro comparativo
- ✅ Referências em ABNT
- ✅ Elementos pré-textuais (capa, resumo, sumário)
- ✅ Formatado conforme ABNT/UTP

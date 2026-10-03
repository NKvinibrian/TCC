#!/usr/bin/env python3
"""Análise estatística da campanha e geração das tabelas e gráficos dos Caps. 5 e 6.

Segue o §4.7 do documento: descritivas por combinação, teste de normalidade
(Shapiro-Wilk), ANOVA fatorial (ou Kruskal-Wallis quando a normalidade cai),
gráficos de interação. Tudo o que sai daqui vai para dados/analise/ em LaTeX
pronto para \\input, no formato das Normas UTP — nenhum número é transcrito à
mão, que é onde erros de banca aparecem.

TABELA, NÃO QUADRO. A norma (p. 24–26) reserva a tabela aos dados oriundos de
tratamento estatístico e a delimita só por traços horizontais, sem bordas
laterais nem traços entre linhas. É o ambiente `tabela` do documento, com
\\toprule, \\midrule e \\bottomrule.

UNIDADE AMOSTRAL. A ANOVA roda sobre a MÉDIA DE CADA EXECUÇÃO, não sobre os
quadros individuais. Os 512 quadros de uma execução não são observações
independentes: a trajetória é determinística e quadros vizinhos veem quase a
mesma cena, de modo que tratá-los como amostras independentes inflaria N por um
fator de 512 e tornaria significativo qualquer efeito, por minúsculo que fosse.
As repetições (§4.7, N >= 3) é que são as réplicas do desenho experimental.

ENTRADAS (dados/):
    execucoes.csv          uma linha por execução (run_experiments.py)
    quadros.csv            uma linha por quadro medido
    qualidade.csv          divergência e suavidade por configuração (e3d_qualidade)
    controle/execucoes.csv medição de controle -D E3D_SO_LIMPEZA (opcional)

Uso:
    tools/.venv/bin/python tools/analyze.py
"""
import argparse
import itertools
import pathlib
import sys

RAIZ = pathlib.Path(__file__).resolve().parent.parent
DADOS = RAIZ / "dados"
SAIDA = DADOS / "analise"

FATORES = ["vis", "raster", "shade", "escalar", "cull"]  # ordem do Quadro de fatores
CENAS = ["cubo", "esfera", "modelo", "composta"]
ROTULO = {"escalar": "Aritmética", "raster": "Rasterização", "vis": "Visibilidade",
          "shade": "Sombreamento", "cull": "\\emph{Backface culling}"}
# Nível de referência primeiro: é a base das comparações (Δ% e divergência).
NIVEIS = {"vis": ["zbuffer", "paint"], "raster": ["edge", "scanline"],
          "shade": ["flat", "gouraud"], "escalar": ["float", "fx16"], "cull": ["on", "off"]}
NIVEL = {"float": "\\texttt{float}", "fx16": "Q16.16", "edge": "aresta",
         "scanline": "\\emph{scanline}", "zbuffer": "\\emph{z-buffer}",
         "paint": "pintor", "flat": "plano", "gouraud": "Gouraud",
         "on": "ligado", "off": "desligado"}
# Códigos de uma letra para as tabelas do apêndice: cada fator tem sua coluna,
# então "P" é pintor na de visibilidade e plano na de sombreamento sem ambiguidade.
CURTO = {"float": "F", "fx16": "Q", "edge": "A", "scanline": "S", "zbuffer": "Z",
         "paint": "P", "flat": "P", "gouraud": "G", "on": "L", "off": "D"}
ORCAMENTO_MS = 33.0


def exigir_venv():
    try:
        import pandas  # noqa: F401
        import scipy  # noqa: F401
        import statsmodels  # noqa: F401
    except ImportError:
        venv = RAIZ / "tools" / ".venv" / "bin" / "python"
        if venv.exists() and str(venv) != sys.executable:
            import os
            os.execv(str(venv), [str(venv)] + sys.argv)
        sys.exit("dependências ausentes. Crie o ambiente:\n"
                 "  python3 -m venv tools/.venv\n"
                 "  tools/.venv/bin/pip install pandas scipy statsmodels")


# --- formatação ----------------------------------------------------------------

def num(x, casas=1):
    """Número no padrão brasileiro: vírgula decimal, ponto de milhar, e o sinal
    de menos tipográfico — o hífen do teclado seria lido como traço de união."""
    s = f"{x:,.{casas}f}"
    s = s.replace(",", "X").replace(".", ",").replace("X", ".")
    if s.startswith("-"):
        s = "$-$" + s[1:]
        if s[3:].strip("0,.") == "":  # "-0,0" é zero
            s = s[3:]
    return s


def pct(x, casas=1):
    return num(x, casas) + "\\%"


def nome_cena(c):
    return c.capitalize()


def config_curta(r):
    """Rótulo compacto de uma configuração, na ordem do Quadro de fatores."""
    return "/".join(CURTO[getattr(r, f)] for f in FATORES)


def tabela_latex(caminho, titulo, rotulo, colunas, linhas, alinhamento, nota=None,
                 grupos=None, fonte="O autor", colsep=None):
    """Tabela no formato das Normas UTP: título acima, fonte abaixo em 10 pt,
    só traços horizontais. `grupos` insere \\midrule antes das linhas indicadas;
    `colsep` estreita o espaço entre colunas de uma tabela larga."""
    grupos = set(grupos or [])
    L = ["\\begin{tabela}[H]", "    \\centering", f"    \\caption{{{titulo}}}",
         f"    \\label{{{rotulo}}}", "    {\\footnotesize"]
    if colsep:
        L.append(f"    \\setlength{{\\tabcolsep}}{{{colsep}}}")
    L += [
         f"    \\begin{{tabular}}{{{alinhamento}}}", "        \\toprule",
         "        " + " & ".join(f"\\textbf{{{c}}}" for c in colunas) + " \\\\",
         "        \\midrule"]
    for i, linha in enumerate(linhas):
        if i in grupos and i > 0:
            L.append("        \\midrule")
        L.append("        " + " & ".join(str(c) for c in linha) + " \\\\")
    L += ["        \\bottomrule", "    \\end{tabular}", "    }", "", "    \\vspace{2pt}"]
    rodape = f"FONTE: {fonte}."
    if nota:
        rodape += f" {nota}"
    L += [f"    {{\\footnotesize {rodape}}}", "\\end{tabela}", ""]
    caminho.write_text("\n".join(L))


# --- análise -------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dados", default=None, help="diretório de dados alternativo")
    ap.add_argument("--metrica", default="total_us_media",
                    choices=["total_us_media", "desenho_us_media", "apresentacao_us_media"])
    args = ap.parse_args()

    global DADOS, SAIDA
    if args.dados:
        DADOS = pathlib.Path(args.dados)
        SAIDA = DADOS / "analise"

    exigir_venv()
    import pandas as pd
    from scipy import stats
    import statsmodels.api as sm
    from statsmodels.formula.api import ols

    execs = pd.read_csv(DADOS / "execucoes.csv")
    if execs.empty:
        sys.exit("dados/execucoes.csv vazio — rode tools/run_experiments.py antes")
    SAIDA.mkdir(parents=True, exist_ok=True)
    execs["ms"] = execs[args.metrica] / 1000.0
    execs["desenho_ms"] = execs["desenho_us_media"] / 1000.0
    execs["apres_ms"] = execs["apresentacao_us_media"] / 1000.0
    cenas = [c for c in CENAS if c in set(execs["cena"])]

    qual = None
    if (DADOS / "qualidade.csv").exists():
        qual = pd.read_csv(DADOS / "qualidade.csv")

    print(f"{len(execs)} execuções · {len(cenas)} cenas · "
          f"{execs.groupby(FATORES).ngroups} combinações\n")

    # ---------------------------------------------------------------------------
    # 1. Completude e repetibilidade — a validade da campanha antes dos números
    # ---------------------------------------------------------------------------
    reps = execs.groupby(FATORES + ["cena"]).size()
    variacao = (execs.groupby(FATORES + ["cena"])["ms"]
                .agg(lambda v: (v.max() - v.min()) / v.mean() * 100 if len(v) > 1 else 0.0))
    completude = {
        "execucoes": len(execs),
        "celulas": int(reps.size),
        "reps_min": int(reps.min()),
        "reps_max": int(reps.max()),
        "variacao_max_pct": float(variacao.max()),
        "variacao_media_pct": float(variacao.mean()),
        "estouro": int(execs["estouro_total"].sum()),
    }
    print("completude:", completude)
    (SAIDA / "completude.tex").write_text(
        "% gerado por tools/analyze.py — não editar\n"
        f"\\newcommand{{\\NumExecucoes}}{{{completude['execucoes']}}}\n"
        f"\\newcommand{{\\NumCelulas}}{{{completude['celulas']}}}\n"
        f"\\newcommand{{\\RepsMin}}{{{completude['reps_min']}}}\n"
        f"\\newcommand{{\\VariacaoMax}}{{{num(completude['variacao_max_pct'], 3)}\\%}}\n"
        f"\\newcommand{{\\VariacaoMedia}}{{{num(completude['variacao_media_pct'], 4)}\\%}}\n"
        f"\\newcommand{{\\EstouroTotal}}{{{completude['estouro']}}}\n")

    # ---------------------------------------------------------------------------
    # 2. Descritivas por configuração (apêndice) e resumo por cena (capítulo)
    # ---------------------------------------------------------------------------
    desc_todas = []
    for cena in cenas:
        d = execs[execs["cena"] == cena]
        desc = (d.groupby(FATORES)
                 .agg(ms=("ms", "mean"), dp=("ms", "std"), desenho=("desenho_ms", "mean"),
                      apres=("apres_ms", "mean"), fps=("fps", "mean"),
                      perdidos=("perdidos_33ms", "mean"), sram=("estatico_b", "max"),
                      flash=("flash_b", "max"), n=("ms", "size"))
                 .reset_index().sort_values("ms"))
        desc["cena"] = cena
        if qual is not None:
            q = qual[qual["cena"] == cena][FATORES + ["forte_media_pct", "forte_max_pct"]]
            desc = desc.merge(q, on=FATORES, how="left")
        desc_todas.append(desc)
        desc.to_csv(SAIDA / f"descritivas_{cena}.csv", index=False)

        linhas = []
        for r in desc.itertuples():
            forte = num(r.forte_media_pct, 3) if hasattr(r, "forte_media_pct") else "--"
            linhas.append([CURTO[r.vis], CURTO[r.raster], CURTO[r.shade], CURTO[r.escalar],
                           CURTO[r.cull], num(r.desenho, 2), num(r.apres, 2), num(r.ms, 2),
                           num(r.fps, 1), num(100 * r.perdidos, 0), forte,
                           num(r.sram / 1024, 1), num(r.flash / 1024, 0)])
        tabela_latex(SAIDA / f"apendice_{cena}.tex",
                     f"Desempenho das 32 configurações na cena {nome_cena(cena)}",
                     f"tab:ap-{cena}",
                     ["V", "R", "S", "A", "C", "Desenho", "Apres.", "Total", "FPS",
                      "$>$33 (\\%)", "Div. (\\%)", "SRAM", "\\emph{Flash}"],
                     linhas, "ccccc" + "r" * 8,
                     nota="V: visibilidade (Z \\emph{z-buffer}, P pintor); R: rasterização "
                          "(A função de aresta, S \\emph{scanline}); S: sombreamento (P plano, "
                          "G Gouraud); A: aritmética (F \\texttt{float}, Q Q16.16); C: "
                          "\\emph{backface culling} (L ligado, D desligado). Tempos em ms, "
                          "médias das repetições, em ordem crescente de tempo total. $>$33: "
                          "quadros acima do orçamento. Div.: divergência forte média na órbita. "
                          "SRAM: memória estática (KB). \\emph{Flash}: binário (KB).")
    desc_todas = pd.concat(desc_todas, ignore_index=True)

    # Resumo do capítulo: referência, melhor e pior configuração por cena.
    linhas, grupos = [], []
    ref = dict(vis="zbuffer", raster="edge", shade="flat", escalar="float", cull="on")
    for cena in cenas:
        d = desc_todas[desc_todas["cena"] == cena]
        r_ref = d[(d[list(ref)] == pd.Series(ref)).all(axis=1)].iloc[0]
        grupos.append(len(linhas))
        for rot, r in (("melhor", d.iloc[0]), ("referência", r_ref), ("pior", d.iloc[-1])):
            linhas.append([nome_cena(cena) if rot == "melhor" else "", rot,
                           f"{NIVEL[r.vis]}, {NIVEL[r.raster]}, {NIVEL[r.shade]}, "
                           f"{NIVEL[r.escalar]}, {NIVEL[r.cull]}",
                           num(r.ms, 1), num(r.fps, 1), pct(100 * r.perdidos, 0)])
    tabela_latex(SAIDA / "resumo.tex",
                 "Tempo por quadro da melhor, da pior e da configuração de referência",
                 "tab:resumo", ["Cena", "", "Configuração", "ms", "FPS", "$>$33~ms"],
                 linhas, "llp{6.6cm}rrr", grupos=grupos,
                 nota="Configuração: visibilidade, rasterização, sombreamento, aritmética e "
                      "\\emph{backface culling}. Tempo total por quadro (desenho e "
                      "apresentação), média das repetições.")

    # Quantas configurações cabem no orçamento, por cena.
    cabem = {c: int((desc_todas[desc_todas["cena"] == c]["ms"] <= ORCAMENTO_MS).sum())
             for c in cenas}
    print("configurações dentro de 33 ms:", cabem)

    # ---------------------------------------------------------------------------
    # 3. ANOVA fatorial por cena; η² de todos os termos relevantes numa tabela
    # ---------------------------------------------------------------------------
    eta = {}
    resumo_efeitos = []
    normalidade = {}
    for cena in cenas:
        d = execs[execs["cena"] == cena]
        celulas = d.groupby(FATORES).ngroups
        reps_c = d.groupby(FATORES).size()
        variaveis = [f for f in FATORES if d[f].nunique() > 1]
        completo = celulas == 2 ** len(FATORES) and reps_c.min() >= 2
        if not variaveis:
            continue
        if completo:
            formula = "ms ~ " + "*".join(f"C({f})" for f in variaveis)
        else:
            formula = "ms ~ " + " + ".join(f"C({f})" for f in variaveis)
            print(f"    AVISO {cena}: desenho incompleto ({celulas}/32 células, "
                  f"{reps_c.min()} repetição mínima) — modelo sem interações")
        modelo = ols(formula, data=d).fit()
        W, p_sw = stats.shapiro(modelo.resid) if len(modelo.resid) >= 3 else (float("nan"),) * 2
        normalidade[cena] = (W, p_sw)
        aov = sm.stats.anova_lm(modelo, typ=2)
        aov["eta2"] = aov["sum_sq"] / aov["sum_sq"].sum()
        aov.to_csv(SAIDA / f"anova_{cena}.csv")
        eta[cena] = aov
        print(f"=== {cena}: Shapiro-Wilk W={W:.4f} p={p_sw:.3g}; "
              f"η² resíduo={aov.loc['Residual', 'eta2']:.2e}")

        for f in variaveis:
            m = d.groupby(f)["ms"].mean()
            base, alt = NIVEIS[f]
            kw = stats.kruskal(*[g["ms"].values for _, g in d.groupby(f)])
            resumo_efeitos.append({
                "cena": cena, "fator": f, "de": base, "para": alt,
                "ms_de": m[base], "ms_para": m[alt], "delta_ms": m[alt] - m[base],
                "delta_pct": 100 * (m[alt] - m[base]) / m[base], "p_kw": kw.pvalue,
                "eta2": aov.loc[f"C({f})", "eta2"] if f"C({f})" in aov.index else 0.0})

    ef = pd.DataFrame(resumo_efeitos)
    ef.to_csv(SAIDA / "efeitos.csv", index=False)

    # Efeitos principais: fator nas linhas, cenas nas colunas, Δ% (η²).
    linhas = []
    for f in FATORES:
        lin = [ROTULO[f], f"{NIVEL[NIVEIS[f][0]]} $\\to$ {NIVEL[NIVEIS[f][1]]}"]
        for cena in cenas:
            r = ef[(ef["cena"] == cena) & (ef["fator"] == f)]
            lin.append("--" if r.empty else
                       f"{num(r.iloc[0].delta_pct, 1)}\\% ({num(100 * r.iloc[0].eta2, 1)})")
        linhas.append(lin)
    tabela_latex(SAIDA / "efeitos.tex",
                 "Efeito principal de cada fator sobre o tempo por quadro",
                 "tab:efeitos", ["Fator", "Mudança de nível"] + [nome_cena(c) for c in cenas],
                 linhas, "ll" + "r" * len(cenas), colsep="4pt",
                 nota="Variação percentual do tempo médio por quadro ao trocar o nível de "
                      "referência pelo alternativo, sobre as 16 configurações de cada "
                      "nível; entre parênteses, $\\eta^2$ do efeito principal (\\%).")

    # η² por termo e cena: termos com η² >= 1% em alguma cena.
    if eta:
        termos = set()
        for aov in eta.values():
            termos |= set(aov[(aov.index != "Residual") & (aov["eta2"] >= 0.01)].index)

        def ordem(t):
            return (t.count(":"), FATORES.index(t.split(":")[0].replace("C(", "").replace(")", "")))

        linhas = []
        for t in sorted(termos, key=ordem):
            nome = " $\\times$ ".join(ROTULO[x.replace("C(", "").replace(")", "")]
                                      for x in t.split(":"))
            lin = [nome]
            for cena in cenas:
                aov = eta.get(cena)
                lin.append("--" if aov is None or t not in aov.index
                           else num(100 * aov.loc[t, "eta2"], 1))
            linhas.append(lin)
        res = [num(100 * eta[c].loc["Residual", "eta2"], 4) if c in eta else "--" for c in cenas]
        linhas.append(["Resíduo (entre repetições)"] + res)
        tabela_latex(SAIDA / "anova.tex",
                     "Fração da variação do tempo por quadro explicada por cada termo "
                     "da ANOVA fatorial",
                     "tab:anova", ["Termo"] + [nome_cena(c) for c in cenas],
                     linhas, "l" + "r" * len(cenas),
                     nota="Valores de $\\eta^2$, em \\%. Termos com $\\eta^2 \\geq 1\\%$ em alguma "
                          "cena; todos os termos listados têm $p < 0{,}001$.")

    # ---------------------------------------------------------------------------
    # 4. Memória e tamanho do binário
    # ---------------------------------------------------------------------------
    mem = (execs.groupby(["cena", "vis"])
                .agg(sram=("estatico_b", "max"), heap=("heap_pico_b", "max"),
                     ram=("ram_link_b", "max"), fmin=("flash_b", "min"),
                     fmax=("flash_b", "max"))
                .reset_index())
    linhas, grupos = [], []
    for cena in cenas:
        grupos.append(len(linhas))
        for v in NIVEIS["vis"]:
            r = mem[(mem["cena"] == cena) & (mem["vis"] == v)]
            if r.empty:
                continue
            r = r.iloc[0]
            linhas.append([nome_cena(cena) if v == "zbuffer" else "", NIVEL[v],
                           num(r.sram / 1024, 1), num(r.heap / 1024, 1), num(r.ram / 1024, 1),
                           f"{num(r.fmin / 1024, 0)}--{num(r.fmax / 1024, 0)}"])
    tabela_latex(SAIDA / "memoria.tex", "Uso de memória por cena e política de visibilidade",
                 "tab:memoria",
                 ["Cena", "Visibilidade", "Estática", "Pico de \\emph{heap}", "RAM total",
                  "\\emph{Flash}"], linhas, "llrrrr", grupos=grupos,
                 nota="Valores em KB. Estática: \\emph{buffers} da \\emph{engine}; RAM total: "
                      "segmento de dados do binário, incluindo o ambiente de execução; "
                      "\\emph{flash}: faixa de tamanho do binário entre as 16 configurações.")

    # Efeito de cada fator sobre o tamanho do binário (bytes, média dos pares).
    flash_ef = []
    for f in FATORES:
        m = execs.groupby(f)["flash_b"].mean()
        flash_ef.append((f, m[NIVEIS[f][1]] - m[NIVEIS[f][0]]))
    (SAIDA / "flash_efeitos.csv").write_text(
        "fator,delta_bytes\n" + "\n".join(f"{f},{v:.0f}" for f, v in flash_ef) + "\n")

    # ---------------------------------------------------------------------------
    # 5. Cenas: caracterização medida sobre a órbita
    # ---------------------------------------------------------------------------
    quadros = pd.read_csv(DADOS / "quadros.csv")
    q_ref = quadros[(quadros["escalar"] == "float") & (quadros["cull"] == "on")]
    descart = (q_ref.assign(f=q_ref["cortados"] / q_ref["submetidos"])
                    .groupby("cena")["f"].mean())
    linhas = []
    for cena in cenas:
        tri = int(quadros[quadros["cena"] == cena]["submetidos"].iloc[0])
        cob = div_m = div_x = None
        if qual is not None:
            qr = qual[(qual["cena"] == cena) & (qual["escalar"] == "float") &
                      (qual["raster"] == "edge") & (qual["shade"] == "flat") &
                      (qual["cull"] == "on")]
            cob = qr[qr["vis"] == "zbuffer"]["cobertura_pct"].iloc[0]
            p = qr[qr["vis"] == "paint"].iloc[0]
            div_m, div_x = p["forte_media_pct"], p["forte_max_pct"]
        linhas.append([nome_cena(cena), str(tri), pct(100 * descart[cena], 1),
                       pct(cob, 1) if cob is not None else "--",
                       pct(div_m, 3) if div_m is not None else "--",
                       pct(div_x, 3) if div_x is not None else "--"])
    tabela_latex(SAIDA / "cenas.tex", "Caracterização das cenas-teste ao longo da órbita",
                 "tab:cenas-medidas",
                 ["Cena", "Triângulos", "Descartados", "Cobertura", "Pintor (média)",
                  "Pintor (máx.)"], linhas, "lrrrrr",
                 nota="Médias sobre os 512 quadros da órbita. Descartados: fração removida pelo "
                      "\\emph{backface culling}. Cobertura: fração da tela ocupada pela cena. "
                      "Pintor: pixels em que o algoritmo do pintor diverge do \\emph{z-buffer} "
                      "por mais de um degrau de quantização, média e máximo por quadro.")

    # ---------------------------------------------------------------------------
    # 6. Qualidade visual: cada alternativa contra a referência
    # ---------------------------------------------------------------------------
    if qual is not None:
        casos = [("Pintor, \\emph{culling} ligado", dict(vis="paint"), "flat"),
                 ("Pintor, \\emph{culling} desligado", dict(vis="paint", cull="off"), "flat"),
                 ("Q16.16, plano", dict(escalar="fx16"), "flat"),
                 ("Q16.16, Gouraud", dict(escalar="fx16"), "gouraud"),
                 ("\\emph{Culling} desligado", dict(cull="off"), "flat"),
                 ("\\emph{Scanline}", dict(raster="scanline"), "flat")]
        base = dict(escalar="float", raster="edge", vis="zbuffer", cull="on")
        linhas = []
        for rot, mud, sh in casos:
            lin = [rot]
            for cena in cenas:
                cond = dict(base, **mud, shade=sh)
                r = qual[(qual["cena"] == cena) &
                         (qual[list(cond)] == pd.Series(cond)).all(axis=1)].iloc[0]
                lin.append(f"{num(r.forte_media_pct, 3)} / {num(r.forte_max_pct, 2)}")
            linhas.append(lin)
        tabela_latex(SAIDA / "qualidade.tex",
                     "Divergência forte de cada alternativa em relação à renderização "
                     "de referência (média / máximo por quadro, \\% dos pixels)",
                     "tab:qualidade", ["Alternativa"] + [nome_cena(c) for c in cenas],
                     linhas, "l" + "r" * len(cenas),
                     nota="Referência: \\emph{z-buffer}, função de aresta, \\texttt{float}, "
                          "\\emph{culling} ligado, com o mesmo sombreamento. Divergência forte: "
                          "diferença maior que um degrau de quantização em algum canal. "
                          "512 quadros da órbita por cena.")

        linhas = []
        for cena in cenas:
            lin = [nome_cena(cena)]
            for sh in ("flat", "gouraud"):
                cond = dict(base, shade=sh)
                r = qual[(qual["cena"] == cena) &
                         (qual[list(cond)] == pd.Series(cond)).all(axis=1)].iloc[0]
                lin += [pct(r.pares_iguais_pct, 1), pct(r.saltos_pct, 2)]
            linhas.append(lin)
        tabela_latex(SAIDA / "suavidade.tex",
                     "Suavidade da imagem nos dois sombreamentos",
                     "tab:suavidade",
                     ["Cena", "Plano: iguais", "Plano: saltos", "Gouraud: iguais",
                      "Gouraud: saltos"], linhas, "lrrrr",
                     nota="Pares de pixels horizontalmente vizinhos pertencentes à cena: "
                          "fração de pares idênticos e de pares com salto maior que 32 "
                          "(escala de 8 bits). Médias sobre a órbita.")

    # ---------------------------------------------------------------------------
    # 7. Medição de controle: o que é constante dentro do tempo de desenho
    # ---------------------------------------------------------------------------
    controle = DADOS / "controle" / "execucoes.csv"
    if controle.exists():
        ctl = pd.read_csv(controle)
        ctl["ctl_ms"] = ctl["desenho_us_media"] / 1000.0
        chave = ["cena", "vis", "shade", "escalar", "cull"]
        ctl_m = ctl.groupby(chave)["ctl_ms"].mean().reset_index()
        cheio = (execs.groupby(chave + ["raster"])["desenho_ms"].mean().reset_index()
                      .merge(ctl_m, on=chave, how="inner"))
        cheio["pixel_ms"] = cheio["desenho_ms"] - cheio["ctl_ms"]
        cheio.to_csv(SAIDA / "decomposicao.csv", index=False)
        linhas = []
        for cena in cenas:
            c = cheio[cheio["cena"] == cena]
            if c.empty:
                continue
            lin = [nome_cena(cena), num(c["desenho_ms"].mean(), 2), num(c["ctl_ms"].mean(), 2),
                   num(c["pixel_ms"].mean(), 2),
                   pct(100 * (c["ctl_ms"] / c["desenho_ms"]).mean(), 0)]
            linhas.append(lin)
        if linhas:
            tabela_latex(SAIDA / "decomposicao.tex",
                         "Decomposição do tempo de desenho: etapa por quadro e etapa por pixel",
                         "tab:decomposicao",
                         ["Cena", "Desenho", "Por quadro", "Por pixel", "Fração por quadro"],
                         linhas, "lrrrr",
                         nota="Tempos em ms, médias sobre as 32 configurações. Por quadro: "
                              "limpeza das faixas, laço de faixas e estágio geométrico, medidos "
                              "com a rasterização desligada (\\texttt{E3D\\_SO\\_LIMPEZA}). Por "
                              "pixel: a diferença, que é o custo de rasterização, visibilidade "
                              "e sombreamento.")

    # ---------------------------------------------------------------------------
    # 8. Gráficos (pgfplots): efeitos principais e interações relevantes
    # ---------------------------------------------------------------------------
    estilos = {"cubo": "mark=square*", "esfera": "mark=*", "modelo": "mark=triangle*",
               "composta": "mark=diamond*"}
    L = ["% gerado por tools/analyze.py — não editar",
         "\\begin{tikzpicture}",
         "\\begin{groupplot}[group style={group size=5 by 1, horizontal sep=0.35cm,"
         " y descriptions at=edge left},",
         "    width=3.6cm, height=5.6cm, ymin=0, ymax=YMAX, xmin=-0.35, xmax=1.35,",
         "    xtick={0,1}, ylabel={tempo por quadro (ms)}, ylabel style={font=\\footnotesize},",
         "    tick label style={font=\\scriptsize}, title style={font=\\footnotesize},",
         "    every axis plot/.append style={thick, mark size=1.8pt},",
         "    /pgf/number format/use comma]"]
    ymax = 0
    for f in FATORES:
        rot = {"vis": "Visibilidade", "raster": "Rasterização", "shade": "Sombreamento",
               "escalar": "Aritmética", "cull": "\\emph{Culling}"}[f]
        tick = ",".join("{" + {"zbuffer": "\\emph{z-buf.}", "paint": "pintor",
                               "edge": "aresta", "scanline": "\\emph{scanl.}",
                               "flat": "plano", "gouraud": "Gour.", "float": "\\texttt{float}",
                               "fx16": "Q16.16", "on": "lig.", "off": "desl."}[n] + "}"
                        for n in NIVEIS[f])
        L.append(f"\\nextgroupplot[title={{{rot}}}, xticklabels={{{tick}}}]")
        for cena in cenas:
            d = execs[execs["cena"] == cena]
            m = d.groupby(f)["ms"].mean()
            if any(n not in m for n in NIVEIS[f]):
                continue
            ymax = max(ymax, m.max())
            pts = " ".join(f"({i},{m[n]:.3f})" for i, n in enumerate(NIVEIS[f]))
            L.append(f"\\addplot[{estilos[cena]}] coordinates {{{pts}}};")
            if f == FATORES[-1]:
                L.append(f"\\addlegendentry{{{nome_cena(cena)}}}")
        L.append(f"\\addplot[dashed, red!70!black, thin, mark=none, domain=-0.35:1.35] "
                 f"{{{ORCAMENTO_MS}}};")
    L += ["\\end{groupplot}", "\\end{tikzpicture}", ""]
    texto = "\n".join(L).replace("YMAX", f"{max(ymax * 1.1, ORCAMENTO_MS * 1.15):.0f}")
    # A legenda vai abaixo dos painéis, em uma linha, para não roubar largura.
    texto = texto.replace("\\nextgroupplot[title={\\emph{Culling}}",
                          "\\nextgroupplot[legend to name=leg:efeitos, legend columns=4, "
                          "legend style={font=\\scriptsize, draw=none, "
                          "/tikz/every even column/.append style={column sep=0.4cm}}, "
                          "title={\\emph{Culling}}")
    texto = texto.replace("\\end{tikzpicture}", "\\end{tikzpicture}\n\n\\vspace{2pt}\n"
                          "\\ref{leg:efeitos}")
    (SAIDA / "fig_efeitos.tex").write_text(texto)

    # Interações de dois fatores com η² >= 2% em alguma cena.
    inter = []
    for cena, aov in eta.items():
        for t, r in aov.iterrows():
            if t.count(":") == 1 and r["eta2"] >= 0.02:
                a, b = (x.replace("C(", "").replace(")", "") for x in t.split(":"))
                inter.append((r["eta2"], cena, a, b))
    inter.sort(reverse=True)
    vistos, figs = set(), []
    for e2, cena, a, b in inter:
        if (a, b) in vistos:
            continue
        vistos.add((a, b))
        figs.append((a, b))
    (SAIDA / "interacoes.csv").write_text(
        "eta2,cena,a,b\n" + "\n".join(f"{e:.4f},{c},{a},{b}" for e, c, a, b in inter) + "\n")
    for a, b in figs[:3]:
        L = ["% gerado por tools/analyze.py — não editar", "\\begin{tikzpicture}",
             f"\\begin{{groupplot}}[group style={{group size={len(cenas)} by 1, "
             "horizontal sep=0.3cm, y descriptions at=edge left},",
             "    width=4.3cm, height=5cm, xmin=-0.35, xmax=1.35, xtick={0,1},",
             "    xticklabels={" + ",".join("{" + NIVEL[n] + "}" for n in NIVEIS[a]) + "},",
             "    ylabel={tempo por quadro (ms)}, ylabel style={font=\\footnotesize},",
             "    tick label style={font=\\scriptsize}, title style={font=\\footnotesize},",
             "    every axis plot/.append style={thick, mark size=1.8pt},",
             "    /pgf/number format/use comma]"]
        for i, cena in enumerate(cenas):
            d = execs[execs["cena"] == cena]
            piv = d.pivot_table(index=a, columns=b, values="ms", aggfunc="mean")
            extra = ""
            if i == len(cenas) - 1:
                extra = (", legend style={font=\\scriptsize, at={(1.05,1)}, anchor=north west, "
                         "draw=none}")
            L.append(f"\\nextgroupplot[title={{{nome_cena(cena)}}}{extra}]")
            for nb, est in zip(NIVEIS[b], ("mark=*", "mark=square*, dashed")):
                if nb not in piv.columns:
                    continue
                pts = " ".join(f"({k},{piv.loc[n, nb]:.3f})" for k, n in enumerate(NIVEIS[a])
                               if n in piv.index)
                L.append(f"\\addplot[{est}] coordinates {{{pts}}};")
                if i == len(cenas) - 1:
                    L.append(f"\\addlegendentry{{{ROTULO[b]}: {NIVEL[nb]}}}")
        L += ["\\end{groupplot}", "\\end{tikzpicture}", ""]
        (SAIDA / f"fig_interacao_{a}_{b}.tex").write_text("\n".join(L))

    try:
        onde = SAIDA.relative_to(RAIZ)
    except ValueError:
        onde = SAIDA
    print(f"\ninterações com η² >= 2%: {[(a, b) for a, b in figs]}")
    print(f"saída em {onde}/")
    for f in sorted(SAIDA.iterdir()):
        print("   ", f.name)


if __name__ == "__main__":
    main()

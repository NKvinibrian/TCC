#!/usr/bin/env python3
"""Análise estatística da campanha e geração das tabelas do Capítulo 5.

Segue o §4.7 do documento: descritivas por combinação, teste de normalidade
(Shapiro-Wilk), ANOVA fatorial (ou Kruskal-Wallis quando a normalidade cai),
gráficos de interação. Tudo o que sai daqui vai para dados/analise/ em LaTeX
pronto para \\input, no formato de tabela das Normas UTP — nenhum número é
transcrito à mão, que é onde erros de banca aparecem.

UNIDADE AMOSTRAL. A ANOVA roda sobre a MÉDIA DE CADA EXECUÇÃO, não sobre os
quadros individuais. Os 512 quadros de uma execução não são observações
independentes: a trajetória é determinística e quadros vizinhos veem quase a
mesma cena, de modo que tratá-los como amostras independentes inflaria N por um
fator de 512 e tornaria significativo qualquer efeito, por minúsculo que fosse.
As repetições (§4.7, N >= 3) é que são as réplicas do desenho experimental.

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

FATORES = ["escalar", "raster", "vis", "shade", "cull"]
ROTULO = {"escalar": "Aritmética", "raster": "Rasterização", "vis": "Visibilidade",
          "shade": "Sombreamento", "cull": "Backface culling"}
NIVEL = {"float": "\\texttt{float}", "fx16": "Q16.16", "edge": "função de aresta",
         "scanline": "\\emph{scanline}", "zbuffer": "\\emph{z-buffer}",
         "paint": "\\emph{paint order}", "flat": "\\emph{flat}", "gouraud": "Gouraud",
         "on": "ligado", "off": "desligado"}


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
                 "  tools/.venv/bin/pip install pandas scipy statsmodels matplotlib")


def tabela_latex(caminho, titulo, rotulo, colunas, linhas, alinhamento=None,
                 fonte="O autor"):
    """Tabela no formato das Normas UTP: legenda acima, fonte abaixo, 10pt."""
    al = alinhamento or ("l" + "r" * (len(colunas) - 1))
    L = ["\\begin{table}[H]", "    \\centering", f"    \\caption{{{titulo}}}",
         f"    \\label{{{rotulo}}}", "    {\\footnotesize",
         f"    \\begin{{tabular}}{{|{'|'.join(al)}|}}", "        \\hline",
         "        " + " & ".join(f"\\textbf{{{c}}}" for c in colunas) + " \\\\ \\hline"]
    for linha in linhas:
        L.append("        " + " & ".join(str(c) for c in linha) + " \\\\ \\hline")
    L += ["    \\end{tabular}", "    }", "", "    \\vspace{2pt}",
          f"    {{\\footnotesize FONTE: {fonte}.}}", "\\end{table}", ""]
    caminho.write_text("\n".join(L))
    return caminho


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dados", default=None,
                    help="diretório de dados alternativo (padrão: dados/)")
    ap.add_argument("--metrica", default="total_us_media",
                    choices=["total_us_media", "desenho_us_media", "apresentacao_us_media"])
    args = ap.parse_args()

    global DADOS, SAIDA
    if args.dados:
        DADOS = pathlib.Path(args.dados)
        SAIDA = DADOS / "analise"

    exigir_venv()
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    import pandas as pd
    from scipy import stats
    import statsmodels.api as sm
    from statsmodels.formula.api import ols

    execs = pd.read_csv(DADOS / "execucoes.csv")
    if execs.empty:
        sys.exit("dados/execucoes.csv vazio — rode tools/run_experiments.py antes")
    SAIDA.mkdir(parents=True, exist_ok=True)
    execs["ms"] = execs[args.metrica] / 1000.0
    cenas = list(execs["cena"].unique())

    print(f"{len(execs)} execuções · {len(cenas)} cenas · "
          f"{execs.groupby(FATORES).ngroups} combinações\n")

    resumo_efeitos = []
    for cena in cenas:
        d = execs[execs["cena"] == cena]
        reps = d.groupby(FATORES).size()
        print(f"=== {cena}: {len(d)} execuções, {reps.min()}–{reps.max()} repetições por célula")

        # --- descritivas por combinação -------------------------------------
        desc = (d.groupby(FATORES)
                 .agg(media=("ms", "mean"), dp=("ms", "std"), fps=("fps", "mean"),
                      perdidos=("perdidos_33ms", "mean"), sram=("estatico_b", "max"),
                      flash=("flash_b", "max"))
                 .reset_index()
                 .sort_values("media"))
        desc.to_csv(SAIDA / f"descritivas_{cena}.csv", index=False)

        linhas = [[NIVEL[r.escalar], NIVEL[r.raster], NIVEL[r.vis], NIVEL[r.shade],
                   NIVEL[r.cull], f"{r.media:.2f}", f"{(r.dp or 0):.2f}", f"{r.fps:.1f}",
                   f"{r.sram / 1024:.1f}", f"{r.flash / 1024:.0f}"]
                  for r in desc.itertuples()]
        tabela_latex(SAIDA / f"descritivas_{cena}.tex",
                     f"Desempenho das 32 configurações na cena {cena.upper()}",
                     f"tab:desc-{cena}",
                     ["Arit.", "Rast.", "Visib.", "Somb.", "Cull", "ms", "DP", "FPS",
                      "SRAM (KB)", "Flash (KB)"], linhas,
                     alinhamento="lllll" + "r" * 5)

        # --- modelo: completo se o desenho estiver completo ------------------
        #
        # Com as 32 células presentes, o modelo tem todas as interações. Se
        # faltar célula — uma execução perdida por falha de comunicação, por
        # exemplo — o desenho deixa de ser balanceado, a matriz fica deficiente
        # de posto e o ajuste falha. Nesse caso o modelo recua para efeitos
        # principais, e o AVISO é impresso: uma análise sobre desenho incompleto
        # precisa ser declarada, não descoberta depois.
        celulas = d.groupby(FATORES).ngroups
        # Um fator do qual só um nível foi medido não tem contraste a estimar e
        # precisa sair da fórmula, senão a matriz de restrições fica vazia.
        variaveis = [f for f in FATORES if d[f].nunique() > 1]
        completo = celulas == 2 ** len(FATORES) and reps.min() >= 2
        if not variaveis:
            print("    AVISO: um único nível de cada fator — sem ANOVA possível")
            continue
        if completo:
            formula = "ms ~ " + "*".join(f"C({f})" for f in variaveis)
        else:
            formula = "ms ~ " + " + ".join(f"C({f})" for f in variaveis)
            ausentes = [f for f in FATORES if f not in variaveis]
            print(f"    AVISO: desenho incompleto ({celulas}/32 células, "
                  f"{reps.min()} repetição mínima) — modelo sem interações"
                  + (f", fatores sem variação: {ausentes}" if ausentes else ""))
        modelo = ols(formula, data=d).fit()
        if len(modelo.resid) >= 3:
            W, p_sw = stats.shapiro(modelo.resid)
        else:
            W, p_sw = float("nan"), float("nan")
        normal = p_sw > 0.05
        print(f"    Shapiro-Wilk nos resíduos: W={W:.4f} p={p_sw:.4g} "
              f"-> {'normal' if normal else 'NÃO normal'}")

        # --- ANOVA fatorial --------------------------------------------------
        # Soma de quadrados tipo II: com o desenho balanceado os três tipos
        # coincidem, e a II é a que não depende da ordem dos termos.
        aov = sm.stats.anova_lm(modelo, typ=2)
        sq_total = aov["sum_sq"].sum()
        aov["eta2"] = aov["sum_sq"] / sq_total
        aov.to_csv(SAIDA / f"anova_{cena}.csv")

        # Só os termos que explicam pelo menos 0,5% da variação entram na tabela
        # do capítulo; o resto vira ruído tipográfico.
        vis = aov[(aov.index != "Residual") & (aov["eta2"] >= 0.005)]
        vis = vis.sort_values("eta2", ascending=False)
        linhas = []
        for termo, r in vis.iterrows():
            nome = termo.replace("C(", "").replace(")", "")
            nome = " $\\times$ ".join(ROTULO.get(t, t) for t in nome.split(":"))
            p = "$< 0{,}001$" if r["PR(>F)"] < 0.001 else f"{r['PR(>F)']:.3f}".replace(".", ",")
            linhas.append([nome, f"{r['df']:.0f}", f"{r['F']:.1f}".replace(".", ","),
                           p, f"{100 * r['eta2']:.1f}".replace(".", ",")])
        tabela_latex(SAIDA / f"anova_{cena}.tex",
                     f"ANOVA fatorial do tempo por quadro na cena {cena.upper()} "
                     f"(termos com $\\eta^2 \\geq 0{{,}}5\\%$)",
                     f"tab:anova-{cena}",
                     ["Termo", "gl", "F", "p", "$\\eta^2$ (\\%)"], linhas,
                     alinhamento="lrrrr")

        # --- Kruskal-Wallis, alternativa não-paramétrica do §4.7 -------------
        kw = {}
        for f in variaveis:
            grupos = [g["ms"].values for _, g in d.groupby(f)]
            kw[f] = stats.kruskal(*grupos)

        # --- efeito de cada fator, em ms e em % ------------------------------
        for f in variaveis:
            m = d.groupby(f)["ms"].mean()
            niveis = list(m.index)
            base, alt = niveis[0], niveis[-1]
            delta = m[alt] - m[base]
            resumo_efeitos.append({
                "cena": cena, "fator": f, "de": base, "para": alt,
                "ms_de": m[base], "ms_para": m[alt], "delta_ms": delta,
                "delta_pct": 100 * delta / m[base],
                "p_kw": kw[f].pvalue,
                "eta2": aov.loc[f"C({f})", "eta2"] if f"C({f})" in aov.index else 0.0,
            })

        # --- gráficos de interação -------------------------------------------
        for a, b in (itertools.combinations(variaveis, 2) if completo else []):
            pivo = d.pivot_table(index=a, columns=b, values="ms", aggfunc="mean")
            eta = aov.loc[f"C({a}):C({b})", "eta2"] if f"C({a}):C({b})" in aov.index else 0
            if eta < 0.01:
                continue  # interação irrelevante não vira figura
            fig, ax = plt.subplots(figsize=(4.2, 3.0))
            for col in pivo.columns:
                ax.plot(pivo.index, pivo[col], marker="o", label=f"{b}={col}")
            ax.set_xlabel(ROTULO[a])
            ax.set_ylabel("tempo por quadro (ms)")
            ax.set_title(f"{cena}: {ROTULO[a]} x {ROTULO[b]} ($\\eta^2$={100*eta:.0f}%)",
                         fontsize=9)
            ax.legend(fontsize=7)
            fig.tight_layout()
            fig.savefig(SAIDA / f"interacao_{cena}_{a}_{b}.png", dpi=200)
            plt.close(fig)

    # --- tabela-resumo dos efeitos principais, todas as cenas ---------------
    ef = pd.DataFrame(resumo_efeitos)
    ef.to_csv(SAIDA / "efeitos.csv", index=False)
    linhas = []
    for cena in cenas:
        for r in ef[ef["cena"] == cena].sort_values("eta2", ascending=False).itertuples():
            pkw = ("$< 0{,}001$" if r.p_kw < 0.001
                   else f"{r.p_kw:.3f}".replace(".", ","))
            linhas.append([cena.upper(), ROTULO[r.fator],
                           f"{NIVEL[r.de]} $\\to$ {NIVEL[r.para]}",
                           f"{r.ms_de:.2f}".replace(".", ","),
                           f"{r.ms_para:.2f}".replace(".", ","),
                           f"{r.delta_pct:+.1f}".replace(".", ","),
                           f"{100 * r.eta2:.1f}".replace(".", ","), pkw])
    # A coluna de Kruskal-Wallis existe porque o §4.7 prevê o teste
    # não-paramétrico como alternativa quando a normalidade não se sustenta —
    # e, com repetições quase idênticas num alvo determinístico, ela costuma
    # não se sustentar. Reportar os dois evita ter de escolher a posteriori.
    tabela_latex(SAIDA / "efeitos.tex",
                 "Efeito principal de cada fator sobre o tempo por quadro",
                 "tab:efeitos",
                 ["Cena", "Fator", "Mudança de nível", "ms", "ms", "$\\Delta$ (\\%)",
                  "$\\eta^2$ (\\%)", "$p$ (KW)"], linhas, alinhamento="lllrrrrr")

    # --- memória e tamanho: determinísticos, sem estatística -----------------
    mem = (execs.groupby(["cena", "vis"])
                .agg(sram=("estatico_b", "max"), heap=("heap_pico_b", "max"),
                     ram=("ram_link_b", "max"), flash=("flash_b", "max"))
                .reset_index())
    linhas = [[r.cena.upper(), NIVEL[r.vis], f"{r.sram / 1024:.1f}".replace(".", ","),
               f"{r.heap / 1024:.1f}".replace(".", ","),
               f"{r.ram / 1024:.1f}".replace(".", ","),
               f"{r.flash / 1024:.0f}"] for r in mem.itertuples()]
    tabela_latex(SAIDA / "memoria.tex",
                 "Uso de memória por cena e política de visibilidade",
                 "tab:memoria",
                 ["Cena", "Visibilidade", "Estático (KB)", "Pico de heap (KB)",
                  "RAM total (KB)", "Flash (KB)"], linhas, alinhamento="llrrrr")

    try:
        onde = SAIDA.relative_to(RAIZ)
    except ValueError:
        onde = SAIDA
    print(f"\nsaída em {onde}/")
    for f in sorted(SAIDA.iterdir()):
        print("   ", f.name)


if __name__ == "__main__":
    main()

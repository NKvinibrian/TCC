#!/usr/bin/env python3
"""Análise estatística da campanha e geração das tabelas e gráficos dos Caps. 5 e 6.

Segue o §4.7 do documento: descritivas por combinação, teste de normalidade
(Shapiro-Wilk), ANOVA fatorial (ou Kruskal-Wallis quando a normalidade cai),
gráficos de interação. Tudo o que sai daqui vai para dados/analise/ em LaTeX
pronto para \\input, no formato das Normas UTP — nenhum número é transcrito à
mão, que é onde erros de banca aparecem.

TRÊS PARCELAS. O tempo de quadro medido no alvo é a soma da geometria (o
estágio geométrico, uma vez por quadro), do desenho (o laço de faixas) e da
apresentação (a espera pelo barramento). O total é o que o usuário vê, e é
sobre ele que se contam a taxa de quadros e o orçamento de 33 ms. Os efeitos
dos fatores, porém, são analisados sobre o TEMPO DE PROCESSAMENTO — geometria
mais desenho, o trabalho da CPU —, porque o total tem um piso: abaixo do tempo
de transferência do quadro pelo barramento, a CPU termina antes e espera, e
configurações de custo muito diferente empatam. Esse piso é uma não
linearidade do tipo máximo, que a ANOVA leria como interação espúria entre
fatores que nada têm a ver com o barramento.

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

SAÍDA (dados/analise/): tabelas .tex, figuras pgfplots .tex, CSVs intermediários
e numeros.tex, com os números citados no texto como macros.

Uso:
    tools/.venv/bin/python tools/analyze.py
"""
import argparse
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
REF = dict(vis="zbuffer", raster="edge", shade="flat", escalar="float", cull="on")
ORCAMENTO_MS = 33.0
METRICAS = {"proc": "proc_ms", "total": "total_ms", "desenho": "desenho_ms",
            "geometria": "geo_ms"}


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


def tabela_latex(caminho, titulo, rotulo, colunas, linhas, alinhamento, nota=None,
                 grupos=None, fonte="O autor", colsep=None, posicao="H"):
    """Tabela no formato das Normas UTP: título acima, fonte abaixo em 10 pt,
    traço só no cabeçalho e no fim (UTP, p.25: "nas delimitações das linhas [...]
    não se devem utilizar traços"). `grupos` separa as linhas indicadas por um
    espaço vertical, e não por traço;
    `colsep` estreita o espaço entre colunas de uma tabela larga; `posicao`
    "htbp" deixa a tabela flutuar quando fixá-la abriria um vão no fim da página."""
    grupos = set(grupos or [])
    L = [f"\\begin{{tabela}}[{posicao}]", "    \\centering", f"    \\caption{{{titulo}}}",
         f"    \\label{{{rotulo}}}", "    {\\footnotesize"]
    if colsep:
        L.append(f"    \\setlength{{\\tabcolsep}}{{{colsep}}}")
    L += [
         f"    \\begin{{tabular}}{{{alinhamento}}}", "        \\toprule",
         "        " + " & ".join(f"\\textbf{{{c}}}" for c in colunas) + " \\\\",
         "        \\midrule"]
    for i, linha in enumerate(linhas):
        if i in grupos and i > 0:
            L.append("        \\addlinespace")
        L.append("        " + " & ".join(str(c) for c in linha) + " \\\\")
    L += ["        \\bottomrule", "    \\end{tabular}", "    }", "", "    \\vspace{2pt}"]
    rodape = f"FONTE: {fonte}."
    if nota:
        rodape += f" {nota}"
    # \par dentro do grupo: a fonte sai em espaço simples de 10 pt (UTP, p.17)
    L += [f"    {{\\footnotesize {rodape}\\par}}", "\\end{tabela}", ""]
    caminho.write_text("\n".join(L))


def descricao(r):
    """Configuração por extenso, na ordem do Quadro de fatores."""
    return ", ".join(NIVEL[getattr(r, f)] for f in FATORES)


# --- análise -------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dados", default=None, help="diretório de dados alternativo")
    ap.add_argument("--metrica", default="proc", choices=list(METRICAS),
                    help="variável dependente da ANOVA e dos efeitos (padrão: tempo de "
                         "processamento, geometria + desenho)")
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
    execs["geo_ms"] = execs["geometria_us_media"] / 1000.0
    execs["desenho_ms"] = execs["desenho_us_media"] / 1000.0
    execs["apres_ms"] = execs["apresentacao_us_media"] / 1000.0
    execs["total_ms"] = execs["total_us_media"] / 1000.0
    execs["proc_ms"] = execs["geo_ms"] + execs["desenho_ms"]
    execs["laco_ms"] = execs["desenho_ms"] + execs["apres_ms"]
    execs["ms"] = execs[METRICAS[args.metrica]]
    cenas = [c for c in CENAS if c in set(execs["cena"])]

    qual = None
    if (DADOS / "qualidade.csv").exists():
        qual = pd.read_csv(DADOS / "qualidade.csv")

    macros = {}  # nome -> texto; vão todos para numeros.tex

    print(f"{len(execs)} execuções · {len(cenas)} cenas · "
          f"{execs.groupby(FATORES).ngroups} combinações\n")

    # ---------------------------------------------------------------------------
    # 1. Completude e repetibilidade — a validade da campanha antes dos números
    # ---------------------------------------------------------------------------
    reps = execs.groupby(FATORES + ["cena"]).size()
    variacao = (execs.groupby(FATORES + ["cena"])["total_ms"]
                .agg(lambda v: (v.max() - v.min()) / v.mean() * 100 if len(v) > 1 else 0.0))
    macros.update({
        "NumExecucoes": str(len(execs)),
        "NumCelulas": str(int(reps.size)),
        "RepsMin": str(int(reps.min())),
        "VariacaoMax": num(float(variacao.max()), 3) + "\\%",
        "VariacaoMedia": num(float(variacao.mean()), 4) + "\\%",
        "EstouroTotal": str(int(execs["estouro_total"].sum())),
    })
    print("completude:", {k: macros[k] for k in ("NumExecucoes", "NumCelulas", "RepsMin",
                                                  "VariacaoMax", "EstouroTotal")})

    # ---------------------------------------------------------------------------
    # 2. Descritivas por configuração (apêndice) e resumo por cena (capítulo)
    # ---------------------------------------------------------------------------
    desc_todas = []
    for cena in cenas:
        d = execs[execs["cena"] == cena]
        desc = (d.groupby(FATORES)
                 .agg(total=("total_ms", "mean"), dp=("total_ms", "std"),
                      geo=("geo_ms", "mean"), desenho=("desenho_ms", "mean"),
                      apres=("apres_ms", "mean"), proc=("proc_ms", "mean"),
                      laco=("laco_ms", "mean"), fps=("fps", "mean"),
                      perdidos=("perdidos_33ms", "mean"), sram=("estatico_b", "max"),
                      flash=("flash_b", "max"), n=("total_ms", "size"))
                 .reset_index().sort_values("total"))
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
                           CURTO[r.cull], num(r.geo, 2), num(r.desenho, 2), num(r.apres, 2),
                           num(r.total, 2), num(r.fps, 1), num(100 * r.perdidos, 0), forte,
                           num(r.sram / 1024, 1), num(r.flash / 1024, 0)])
        tabela_latex(SAIDA / f"apendice_{cena}.tex",
                     f"Desempenho das 32 configurações na cena {nome_cena(cena)}",
                     f"tab:ap-{cena}",
                     ["V", "R", "S", "A", "C", "Geom.", "Des.", "Apres.", "Total", "FPS",
                      "$>$33", "Div.", "SRAM", "\\emph{Flash}"],
                     linhas, "ccccc" + "r" * 9, colsep="3.6pt",
                     nota="V: visibilidade (Z \\emph{z-buffer}, P pintor); R: rasterização "
                          "(A função de aresta, S \\emph{scanline}); S: sombreamento (P plano, "
                          "G Gouraud); A: aritmética (F \\texttt{float}, Q Q16.16); C: "
                          "\\emph{backface culling} (L ligado, D desligado). Tempos em ms, "
                          "médias das repetições, em ordem crescente de tempo total: "
                          "geometria, desenho e apresentação. $>$33: quadros acima do "
                          "orçamento (\\%). Div.: divergência forte média na órbita (\\%). "
                          "SRAM: memória estática (KB). \\emph{Flash}: binário (KB).")
    desc_todas = pd.concat(desc_todas, ignore_index=True)
    desc_todas.to_csv(SAIDA / "descritivas.csv", index=False)

    def linha_ref(d):
        return d[(d[list(REF)] == pd.Series(REF)).all(axis=1)].iloc[0]

    # Resumo do capítulo: referência, melhor e pior configuração por cena.
    linhas, grupos = [], []
    for cena in cenas:
        d = desc_todas[desc_todas["cena"] == cena]
        grupos.append(len(linhas))
        for rot, r in (("melhor", d.iloc[0]), ("referência", linha_ref(d)),
                       ("pior", d.iloc[-1])):
            linhas.append([nome_cena(cena) if rot == "melhor" else "", rot, descricao(r),
                           num(r.total, 1), num(r.fps, 1)])
    tabela_latex(SAIDA / "resumo.tex",
                 "Tempo por quadro da melhor, da pior e da configuração de referência",
                 "tab:resumo", ["Cena", "", "Configuração", "Total (ms)", "FPS"],
                 linhas, "lllrr", grupos=grupos,
                 nota="Configuração: visibilidade, rasterização, sombreamento, aritmética e "
                      "\\emph{backface culling}. Tempo total por quadro (geometria, desenho e "
                      "apresentação), média das repetições.")

    # Quantas configurações cabem no orçamento, por cena e nas quatro ao mesmo tempo.
    cabem = {c: int((desc_todas[desc_todas["cena"] == c]["total"] <= ORCAMENTO_MS).sum())
             for c in cenas}
    piv = desc_todas.pivot_table(index=FATORES, columns="cena", values="total")
    cabem_todas = int((piv[cenas] <= ORCAMENTO_MS).all(axis=1).sum())
    for c in cenas:
        macros[f"Cabem{nome_cena(c)}"] = str(cabem[c])
    macros["CabemTodas"] = str(cabem_todas)
    print("configurações dentro de 33 ms:", cabem, "· nas quatro:", cabem_todas)

    # Quadros perdidos: com a trajetória fixa, uma célula perde quase nenhum ou
    # quase todos; as intermediárias estão perto do orçamento.
    perd = 100 * desc_todas["perdidos"]
    meio = desc_todas[(perd > 0) & (perd < 100)]
    macros["PerdeNenhum"] = str(int((perd == 0).sum()))
    macros["PerdeTodos"] = str(int((perd == 100).sum()))
    macros["PerdeParcial"] = str(len(meio))
    if not meio.empty:
        macros["PerdeParcialMin"] = num(meio["total"].min(), 1)
        macros["PerdeParcialMax"] = num(meio["total"].max(), 1)
        # As que cumprem o orçamento pela média e ainda assim perdem quadros.
        limite = meio[meio["total"] <= ORCAMENTO_MS]
        if not limite.empty:
            macros["PerdeLimiteMin"] = num(100 * limite["perdidos"].min(), 0) + "\\%"
            macros["PerdeLimiteMax"] = num(100 * limite["perdidos"].max(), 0) + "\\%"

    # O piso do barramento: o menor tempo de laço de faixas (desenho +
    # apresentação) entre todas as células, e as taxas extremas.
    macros["PisoLaco"] = num(desc_todas["laco"].min(), 1)
    macros["FpsMax"] = num(desc_todas["fps"].max(), 1)
    macros["FpsMin"] = num(desc_todas["fps"].min(), 1)
    macros["TotalMin"] = num(desc_todas["total"].min(), 1)
    macros["TotalMax"] = num(desc_todas["total"].max(), 1)
    # Configurações em que o desenho excede o tempo de barramento: ali a
    # apresentação é só a parte da transferência que não se sobrepôs.
    lentas = desc_todas[desc_todas["desenho"] > 2 * desc_todas["laco"].min()]
    if not lentas.empty:
        macros["ApresLentaMin"] = num(lentas["apres"].min(), 1)
        macros["ApresLentaMax"] = num(lentas["apres"].max(), 1)

    # ---------------------------------------------------------------------------
    # 3. Composição do tempo de quadro: as três parcelas, e a limpeza (controle)
    # ---------------------------------------------------------------------------
    limpeza = None
    controle = DADOS / "controle" / "execucoes.csv"
    if controle.exists():
        ctl = pd.read_csv(controle)
        limpeza = (ctl.groupby("cena")["desenho_us_media"].mean() / 1000.0).to_dict()
        macros["LimpezaMs"] = num(sum(limpeza.values()) / len(limpeza), 2)
        # Sem rasterização, o laço de faixas é a limpeza mais a espera pelo
        # barramento: é o tempo de transferência do quadro, medido diretamente.
        macros["ControleApres"] = num(ctl["apresentacao_us_media"].mean() / 1000.0, 1)
        laco_ctl = (ctl["desenho_us_media"] + ctl["apresentacao_us_media"]).mean() / 1000.0
        macros["ControleLaco"] = num(laco_ctl, 1)
        macros["FaixaTransfMs"] = num(laco_ctl / 15, 2)  # 15 faixas de 16 linhas
    linhas = []
    for cena in cenas:
        d = desc_todas[desc_todas["cena"] == cena]
        geo, des, apr, tot = (d[c].mean() for c in ("geo", "desenho", "apres", "total"))
        lin = [nome_cena(cena), num(geo, 1)]
        if limpeza is not None and cena in limpeza:
            lin += [num(limpeza[cena], 1), num(des - limpeza[cena], 1)]
        else:
            lin += ["--", num(des, 1)]
        lin += [num(apr, 1), num(tot, 1), pct(100 * (geo + des) / tot, 0)]
        linhas.append(lin)
    tabela_latex(SAIDA / "decomposicao.tex",
                 "Composição do tempo de quadro, média das 32 configurações",
                 "tab:decomposicao",
                 ["Cena", "Geometria", "Limpeza", "Rasterização", "Apresentação", "Total",
                  "CPU"], linhas, "lrrrrrr",
                 nota="Tempos em ms. Limpeza: limpeza das faixas e laço de faixas, medidos "
                      "com a rasterização desligada (\\texttt{E3D\\_SO\\_LIMPEZA}); "
                      "Rasterização: o restante do tempo de desenho, que inclui visibilidade "
                      "e sombreamento por pixel. CPU: fração do total gasta em geometria "
                      "e desenho; o restante é espera pelo barramento.")

    # Onde cada fator atua: variação média de cada parcela ao trocar o nível de
    # referência pelo alternativo, sobre os 16 pares de configurações e as cenas.
    linhas = []
    parcelas = []
    for f in FATORES:
        base, alt = NIVEIS[f]
        if desc_todas[f].nunique() < 2:
            continue  # dados parciais: o fator ainda não variou
        dd = {}
        for col in ("geo", "desenho", "apres", "total"):
            m = desc_todas.groupby([f, "cena"])[col].mean().unstack("cena")
            dd[col] = (m.loc[alt] - m.loc[base])
        parcelas.append((f, dd))
        lin = [ROTULO[f], f"{NIVEL[base]} $\\to$ {NIVEL[alt]}"]
        lin += [num(dd[c].mean(), 1) for c in ("geo", "desenho", "apres", "total")]
        linhas.append(lin)
    tabela_latex(SAIDA / "parcelas.tex",
                 "Variação de cada parcela do tempo de quadro ao trocar o nível de cada fator",
                 "tab:parcelas",
                 ["Fator", "Mudança de nível", "Geometria", "Desenho", "Apresentação",
                  "Total"], linhas, "llrrrr", colsep="4pt",
                 nota="Diferença média, em ms, entre as 16 configurações com o nível "
                      "alternativo e as 16 com o de referência, na média das quatro cenas. "
                      "Valores negativos: o nível alternativo é mais rápido naquela parcela.",
                 posicao="htbp")
    pd.DataFrame([{"fator": f, "parcela": c, "cena": cena, "delta_ms": v}
                  for f, dd in parcelas for c, s in dd.items() for cena, v in s.items()]
                 ).to_csv(SAIDA / "parcelas.csv", index=False)

    # ---------------------------------------------------------------------------
    # 4. ANOVA fatorial por cena; η² de todos os termos relevantes numa tabela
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

    if normalidade:
        rejeita = sum(1 for W, p in normalidade.values() if p < 0.05)
        macros["ShapiroRejeita"] = str(rejeita)
        macros["ShapiroWmin"] = num(min(W for W, _ in normalidade.values()), 3)
        macros["ShapiroWmax"] = num(max(W for W, _ in normalidade.values()), 3)
        pd.DataFrame([{"cena": c, "W": W, "p": p} for c, (W, p) in normalidade.items()]
                     ).to_csv(SAIDA / "normalidade.csv", index=False)

    ef = pd.DataFrame(resumo_efeitos)
    ef.to_csv(SAIDA / "efeitos.csv", index=False)
    if not ef.empty:
        macros["KruskalPmax"] = num(ef["p_kw"].max(), 3)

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
                 "Efeito de cada fator no tempo de processamento",
                 "tab:efeitos", ["Fator", "Mudança de nível"] + [nome_cena(c) for c in cenas],
                 linhas, "ll" + "r" * len(cenas), colsep="4pt",
                 nota="Variação percentual entre as médias do tempo de processamento (geometria "
                      "e desenho) das 16 configurações de cada nível, do nível de referência "
                      "para o alternativo; entre parênteses, $\\eta^2$ do efeito "
                      "principal (\\%).",
                 posicao="htbp")

    # η² por termo e cena: termos com η² >= 1% em alguma cena.
    if eta:
        termos = set()
        for aov in eta.values():
            termos |= set(aov[(aov.index != "Residual") & (aov["eta2"] >= 0.01)].index)

        def ordem(t):
            return (t.count(":"), [FATORES.index(x.replace("C(", "").replace(")", ""))
                                   for x in t.split(":")])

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
                     "Fração da variação explicada por cada termo da ANOVA",
                     "tab:anova", ["Termo"] + [nome_cena(c) for c in cenas],
                     linhas, "l" + "r" * len(cenas),
                     nota="Valores de $\\eta^2$, em \\%, sobre o tempo de processamento "
                          "(geometria e desenho). Termos com $\\eta^2 \\geq 1\\%$ em alguma "
                          "cena; todos os termos listados têm $p < 0{,}001$.",
                     posicao="htbp")
        pmax = max(float(aov.loc[t, "PR(>F)"]) for aov in eta.values() for t in termos
                   if t in aov.index and aov.loc[t, "eta2"] >= 0.01)
        print(f"maior p entre os termos listados: {pmax:.2e}")

    # ---------------------------------------------------------------------------
    # 5. Memória e tamanho do binário
    # ---------------------------------------------------------------------------
    mem = (execs.groupby(["cena", "vis", "shade"])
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
            sram = {sh: r[r["shade"] == sh]["sram"].max() for sh in NIVEIS["shade"]}
            linhas.append([nome_cena(cena) if v == "zbuffer" else "", NIVEL[v],
                           num(sram["flat"] / 1024, 1), num(sram["gouraud"] / 1024, 1),
                           num(r["heap"].max() / 1024, 1), num(r["ram"].max() / 1024, 1),
                           f"{num(r['fmin'].min() / 1024, 0)}--{num(r['fmax'].max() / 1024, 0)}"])
    tabela_latex(SAIDA / "memoria.tex",
                 "Uso de memória por cena, política de visibilidade e sombreamento",
                 "tab:memoria",
                 ["Cena", "Visibilidade", "Estática (plano)", "Estática (Gouraud)",
                  "Pico de \\emph{heap}", "RAM total", "\\emph{Flash}"],
                 linhas, "llrrrrr", grupos=grupos, colsep="4pt",
                 nota="Valores em KB. Estática: \\emph{buffers} da \\emph{engine}; RAM total: "
                      "segmento de dados do binário, incluindo o ambiente de execução, "
                      "na configuração com sombreamento de Gouraud, a maior do grupo; "
                      "\\emph{flash}: faixa de tamanho do binário entre as configurações.",
                 posicao="htbp")
    macros["SramMax"] = num(execs["estatico_b"].max(), 0)
    macros["SramMaxKB"] = num(execs["estatico_b"].max() / 1024, 1)
    macros["HeapMaxKB"] = num(execs["heap_pico_b"].max() / 1024, 1)

    # Efeito de cada fator sobre o tamanho do binário e a memória estática.
    flash_ef = []
    for f in FATORES:
        if execs[f].nunique() < 2:
            continue
        m = execs.groupby(f)["flash_b"].mean()
        s = execs.groupby(f)["estatico_b"].mean()
        flash_ef.append((f, m[NIVEIS[f][1]] - m[NIVEIS[f][0]],
                         s[NIVEIS[f][1]] - s[NIVEIS[f][0]]))
        nome = {"vis": "Pintor", "raster": "Scanline", "shade": "Gouraud",
                "escalar": "Fixo", "cull": "SemCull"}[f]
        macros[f"Flash{nome}"] = num((m[NIVEIS[f][1]] - m[NIVEIS[f][0]]) / 1024, 1)
    (SAIDA / "flash_efeitos.csv").write_text(
        "fator,delta_flash_b,delta_estatico_b\n" +
        "\n".join(f"{f},{v:.0f},{e:.0f}" for f, v, e in flash_ef) + "\n")
    macros["FlashMinKB"] = num(execs["flash_b"].min() / 1024, 0)
    macros["FlashMaxKB"] = num(execs["flash_b"].max() / 1024, 0)

    # ---------------------------------------------------------------------------
    # 6. Cenas: caracterização medida sobre a órbita
    # ---------------------------------------------------------------------------
    quadros = pd.read_csv(DADOS / "quadros.csv")
    # Média e mediana do tempo de quadro em cada execução: o protocolo (§4.7)
    # pede as duas; as tabelas usam a média, e isto mede quanto a escolha importa.
    quadros["total_us"] = (quadros["geometria_us"] + quadros["desenho_us"] +
                           quadros["apresentacao_us"])
    porexec = quadros.groupby("execucao")["total_us"].agg(["mean", "median"])
    dif = 100 * (porexec["median"] - porexec["mean"]).abs() / porexec["mean"]
    cv = 100 * quadros.groupby("execucao")["total_us"].std() / porexec["mean"]
    macros["OrbitaCV"] = num(cv.median(), 1) + "\\%"
    macros["MedianaDifMax"] = num(dif.max(), 1) + "\\%"
    macros["MedianaDifMedia"] = num(dif.mean(), 1) + "\\%"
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
    # 7. Qualidade visual: cada alternativa contra a referência
    # ---------------------------------------------------------------------------
    if qual is not None and "faixas_vazias" in qual.columns:
        ref_q = qual[(qual["escalar"] == "float") & (qual["raster"] == "edge") &
                     (qual["vis"] == "zbuffer") & (qual["shade"] == "flat") &
                     (qual["cull"] == "on")]
        for r in ref_q.itertuples():
            macros[f"FaixasVazias{nome_cena(r.cena)}"] = num(r.faixas_vazias, 1)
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
                          "\\emph{culling} ligado, com o mesmo sombreamento. Em cada linha, os fatores "
                          "não citados ficam no nível de referência. Divergência forte: "
                          "diferença maior que um degrau de quantização em algum canal. "
                          "512 quadros da órbita por cena.",
                     posicao="htbp")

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
    # 8. Gráficos (pgfplots)
    # ---------------------------------------------------------------------------
    # Uma cor por cena, a mesma nas duas figuras. A paleta distingue todos os
    # pares sob daltonismo simulado (exigência da dispersão, em que qualquer par
    # se sobrepõe); Cubo e Composta, que quase coincidem nos efeitos, ficam com o
    # par mais distante. O marcador repete a identidade, para impressão em cinza.
    cores = {"cubo": "2A78D6", "esfera": "1BAF7A", "modelo": "4A3AA7", "composta": "EB6834"}
    marcas = {"cubo": "square*", "esfera": "*", "modelo": "triangle*", "composta": "diamond*"}
    cor = {c: "cena" + c.capitalize() for c in cores}
    def_cores = [f"\\definecolor{{{cor[c]}}}{{HTML}}{{{h}}}" for c, h in cores.items()]
    estilos = {c: f"color={cor[c]}, mark={marcas[c]}, mark options={{solid, fill={cor[c]}}}"
               for c in cores}

    # 8a. Efeitos principais sobre o tempo de processamento, um painel por fator.
    L = ["% gerado por tools/analyze.py — não editar", *def_cores,
         "\\begin{tikzpicture}",
         "\\begin{groupplot}[group style={group size=5 by 1, horizontal sep=0.35cm,"
         " y descriptions at=edge left},",
         "    width=3.6cm, height=5.6cm, ymin=0, ymax=YMAX, xmin=-0.35, xmax=1.35,",
         "    xtick={0,1}, ylabel={tempo de processamento (ms)},",
         "    ylabel style={font=\\footnotesize},",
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
    L += ["\\end{groupplot}", "\\end{tikzpicture}", ""]
    texto = "\n".join(L).replace("YMAX", f"{ymax * 1.12:.0f}")
    # A legenda vai abaixo dos painéis, em uma linha, para não roubar largura.
    texto = texto.replace("\\nextgroupplot[title={\\emph{Culling}}",
                          "\\nextgroupplot[legend to name=leg:efeitos, legend columns=4, "
                          "legend style={font=\\scriptsize, draw=none, "
                          "/tikz/every even column/.append style={column sep=0.4cm}}, "
                          "title={\\emph{Culling}}")
    texto = texto.replace("\\end{tikzpicture}", "\\end{tikzpicture}\n\n\\vspace{2pt}\n"
                          "\\ref{leg:efeitos}")
    (SAIDA / "fig_efeitos.tex").write_text(texto)

    # 8b. O laço de faixas contra o desenho: o piso do barramento e a parte da
    # transferência que a sobreposição não esconde. Um ponto por célula.
    xmax = desc_todas["desenho"].max() * 1.05
    ymax = desc_todas["laco"].max() * 1.05
    piso = desc_todas["laco"].min()
    L = ["% gerado por tools/analyze.py — não editar", *def_cores,
         "\\begin{tikzpicture}",
         f"\\begin{{axis}}[width=0.82\\textwidth, height=6.4cm, xmin=0, xmax={xmax:.0f}, "
         f"ymin=0, ymax={ymax:.0f},",
         "    xlabel={tempo de desenho (ms)}, ylabel={desenho + apresentação (ms)},",
         "    label style={font=\\footnotesize}, tick label style={font=\\scriptsize},",
         "    legend style={font=\\scriptsize, at={(0.02,0.98)}, anchor=north west, "
         "draw=none, fill=none},",
         "    legend cell align=left, /pgf/number format/use comma]"]
    for cena in cenas:
        d = desc_todas[desc_todas["cena"] == cena]
        pts = " ".join(f"({r.desenho:.3f},{r.laco:.3f})" for r in d.itertuples())
        # Contorno branco: separa os pontos que se amontoam sobre o piso.
        L.append(f"\\addplot[only marks, color={cor[cena]}, mark={marcas[cena]}, "
                 f"mark size=2pt, mark options={{fill={cor[cena]}, draw=white, "
                 f"line width=0.3pt}}] coordinates {{{pts}}};")
        L.append(f"\\addlegendentry{{{nome_cena(cena)}}}")
    L.append(f"\\addplot[dashed, thin, black!60, domain=0:{xmax:.0f}, samples=2] "
             f"{{{piso:.3f}}};")
    L.append("\\addlegendentry{piso do barramento}")
    L.append(f"\\addplot[dotted, thin, black!60, domain=0:{xmax:.0f}, samples=2] {{x}};")
    L.append("\\addlegendentry{desenho = laço}")
    L += ["\\end{axis}", "\\end{tikzpicture}", ""]
    (SAIDA / "fig_laco.tex").write_text("\n".join(L))

    # 8c. Interações de dois fatores com η² >= 2% em alguma cena.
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
    for velho in SAIDA.glob("fig_interacao_*.tex"):
        velho.unlink()
    # As séries aqui são níveis de fator, não cenas: duas cores fora da paleta das
    # cenas, para que nenhuma seja lida como "Cubo" ou "Composta". Referência em
    # verde, alternativo em magenta, com o tracejado como segunda codificação.
    cores_nivel = ["\\definecolor{nivelRef}{HTML}{008300}",
                   "\\definecolor{nivelAlt}{HTML}{E87BA4}"]
    estilos_nivel = ("color=nivelRef, mark=*, mark options={solid, fill=nivelRef}",
                     "color=nivelAlt, mark=square*, dashed, mark options={solid, fill=nivelAlt}")
    for a, b in figs[:3]:
        L = ["% gerado por tools/analyze.py — não editar", *cores_nivel,
             "\\begin{tikzpicture}",
             f"\\begin{{groupplot}}[group style={{group size={len(cenas)} by 1, "
             "horizontal sep=0.3cm, y descriptions at=edge left},",
             "    width=4.1cm, height=5cm, xmin=-0.35, xmax=1.35, xtick={0,1}, ymin=0,",
             "    xticklabels={" + ",".join("{" + NIVEL[n] + "}" for n in NIVEIS[a]) + "},",
             "    ylabel={tempo de processamento (ms)}, ylabel style={font=\\footnotesize},",
             "    tick label style={font=\\scriptsize}, title style={font=\\footnotesize},",
             "    every axis plot/.append style={thick, mark size=1.8pt},",
             "    /pgf/number format/use comma]"]
        ymax = 0
        for i, cena in enumerate(cenas):
            d = execs[execs["cena"] == cena]
            pv = d.pivot_table(index=a, columns=b, values="ms", aggfunc="mean")
            ymax = max(ymax, float(pv.max().max()))
            extra = ""
            if i == len(cenas) - 1:
                extra = (", legend to name=leg:int-" + a + "-" + b + ", legend columns=2, "
                         "legend style={font=\\scriptsize, draw=none, "
                         "/tikz/every even column/.append style={column sep=0.4cm}}")
            L.append(f"\\nextgroupplot[title={{{nome_cena(cena)}}}{extra}]")
            for nb, est in zip(NIVEIS[b], estilos_nivel):
                if nb not in pv.columns:
                    continue
                pts = " ".join(f"({k},{pv.loc[n, nb]:.3f})" for k, n in enumerate(NIVEIS[a])
                               if n in pv.index)
                L.append(f"\\addplot[{est}] coordinates {{{pts}}};")
                if i == len(cenas) - 1:
                    L.append(f"\\addlegendentry{{{ROTULO[b]}: {NIVEL[nb]}}}")
        L += ["\\end{groupplot}", "\\end{tikzpicture}", "", "\\vspace{2pt}",
              f"\\ref{{leg:int-{a}-{b}}}", ""]
        texto = "\n".join(L).replace("ymin=0,", f"ymin=0, ymax={ymax * 1.1:.0f},")
        (SAIDA / f"fig_interacao_{a}_{b}.tex").write_text(texto)

    # 8d. Síntese: tempo total contra divergência, as duas dimensões que separam as
    # configurações (a memória cabe em todas). Um ponto por configuração; as séries
    # são os níveis da visibilidade, com as cores de referência e alternativo das
    # interações. Cheio é float com culling ligado, as duas escolhas que não dependem
    # da cena. O anel marca a mais rápida que não diverge da referência no pior quadro.
    if qual is not None:
        ylim = (-0.03, 0.56)
        series = [("zbuffer", False), ("paint", False), ("zbuffer", True), ("paint", True)]
        marca_vis = {"zbuffer": ("nivelRef", "*"), "paint": ("nivelAlt", "square*")}

        def estilo(vis, cheio):
            c, m = marca_vis[vis]
            if cheio:
                return (f"only marks, mark={m}, mark size=2pt, "
                        f"mark options={{fill={c}, draw=white, line width=0.3pt}}")
            return (f"only marks, mark={m}, mark size=1.9pt, "
                    f"mark options={{fill=white, draw={c}, line width=0.7pt}}")

        legenda = [estilo("zbuffer", True), estilo("paint", True),
                   estilo("zbuffer", False), estilo("paint", False),
                   "only marks, mark=o, mark size=3.6pt, black, line width=0.8pt",
                   "dashed, thin, black!60"]
        rotulos = ["\\emph{z-buffer}, com \\texttt{float} e \\emph{culling} ligado",
                   "pintor, com \\texttt{float} e \\emph{culling} ligado",
                   "\\emph{z-buffer}, demais configurações",
                   "pintor, demais configurações",
                   "mais rápida sem divergência",
                   f"orçamento de {num(ORCAMENTO_MS, 0)}~ms"]
        L = ["% gerado por tools/analyze.py — não editar", *cores_nivel,
             "\\begin{tikzpicture}",
             "\\begin{groupplot}[group style={group size=2 by 2, horizontal sep=0.9cm,"
             " vertical sep=1.5cm, y descriptions at=edge left},",
             f"    scale only axis, width=6.3cm, height=3.9cm, ymin={ylim[0]}, "
             f"ymax={ylim[1]},",
             "    ytick={0,0.1,0.2,0.3,0.4,0.5}, ylabel={divergência no pior quadro (\\%)},",
             "    label style={font=\\footnotesize}, tick label style={font=\\scriptsize},",
             "    title style={font=\\footnotesize},",
             "    /pgf/number format/use comma, /pgf/number format/fixed]"]
        for i, cena in enumerate(cenas):
            d = desc_todas[desc_todas["cena"] == cena]
            # Escala de tempo própria por cena, em múltiplos de 5 ms, sempre com o
            # orçamento dentro do painel.
            x0 = 5 * int((d["total"].min() - 0.5) // 5)
            x1 = 5 * -int(-(max(d["total"].max(), ORCAMENTO_MS) + 0.5) // 5)
            extra = f", xmin={x0}, xmax={x1}"
            if i >= len(cenas) - 2:
                extra += ", xlabel={tempo total por quadro (ms)}"
            if i == len(cenas) - 1:
                extra += (", legend to name=leg:sintese, legend columns=2, "
                          "legend cell align=left, legend style={font=\\scriptsize, "
                          "draw=none, /tikz/every even column/.append style="
                          "{column sep=0.5cm}}")
            L.append(f"\\nextgroupplot[title={{{nome_cena(cena)}}}{extra}]")
            if i == len(cenas) - 1:
                for est, rot in zip(legenda, rotulos):
                    L.append(f"\\addlegendimage{{{est}}}")
                    L.append(f"\\addlegendentry{{{rot}}}")
            # Vazados primeiro: os cheios, que formam o canto rápido, ficam por cima.
            for vis, cheio in series:
                sel = d[(d["vis"] == vis) &
                        (((d["escalar"] == "float") & (d["cull"] == "on")) == cheio)]
                pts = " ".join(f"({r.total:.3f},{r.forte_max_pct:.4f})"
                               for r in sel.itertuples())
                L.append(f"\\addplot[{estilo(vis, cheio)}, forget plot] "
                         f"coordinates {{{pts}}};")
            exata = d[d["forte_max_pct"] == 0].sort_values("total").iloc[0]
            L.append(f"\\addplot[{legenda[4]}, forget plot] "
                     f"coordinates {{({exata.total:.3f},{exata.forte_max_pct:.4f})}};")
            L.append(f"\\addplot[{legenda[5]}, forget plot] coordinates "
                     f"{{({ORCAMENTO_MS},{ylim[0]}) ({ORCAMENTO_MS},{ylim[1]})}};")
        L += ["\\end{groupplot}", "\\end{tikzpicture}", "", "\\vspace{2pt}",
              "\\ref{leg:sintese}\\par", ""]
        (SAIDA / "fig_sintese.tex").write_text("\n".join(L))

    # ---------------------------------------------------------------------------
    # 9. Altura da faixa: medição auxiliar no alvo, fora do desenho fatorial
    #    (dados/faixa/hNN/, uma configuração por cena, run_experiments --extra)
    # ---------------------------------------------------------------------------
    faixa = DADOS / "faixa"
    regs = []
    for sub in sorted(faixa.glob("h*")) if faixa.exists() else []:
        arq = sub / "execucoes.csv"
        if not arq.exists():
            continue
        h = int(sub.name[1:])
        for r in pd.read_csv(arq).itertuples():
            regs.append(dict(h=h, cena=r.cena, geo=r.geometria_us_media / 1000,
                             des=r.desenho_us_media / 1000, apr=r.apresentacao_us_media / 1000,
                             tot=r.total_us_media / 1000, sram=r.estatico_b))
    if regs:
        fx = pd.DataFrame(regs).groupby(["cena", "h"]).mean().reset_index()
        fx.to_csv(SAIDA / "faixa.csv", index=False)
        linhas, grupos = [], []
        for cena in [c for c in CENAS if c in set(fx["cena"])]:
            d = fx[fx["cena"] == cena].sort_values("h")
            base = d[d["h"] == 16]["tot"]
            grupos.append(len(linhas))
            for i, r in enumerate(d.itertuples()):
                rel = num(r.tot / base.iloc[0], 2) if not base.empty else "--"
                linhas.append([nome_cena(cena) if i == 0 else "", str(r.h),
                               str(-(-240 // r.h)), num(r.geo, 1), num(r.des, 1), num(r.apr, 1),
                               num(r.tot, 1), rel, num(r.sram / 1024, 1)])
        tabela_latex(SAIDA / "faixa.tex",
                     "Tempo de quadro em função da altura da faixa, no ESP32",
                     "tab:faixa",
                     ["Cena", "Altura", "Faixas", "Geometria", "Desenho", "Apresentação", "Total",
                      "Relativo", "SRAM"], linhas, "lrrrrrrrr", grupos=grupos, colsep="4pt",
                     nota="Configuração de referência (\\emph{z-buffer}, função de aresta, "
                          "plano, \\texttt{float}, \\emph{culling} ligado), uma execução por "
                          "altura sobre a órbita completa. Tempos em ms, com as parcelas descritas "
                          "na Seção~\\ref{sec:harness}; Relativo: tempo total "
                          "dividido pelo da faixa de 16 linhas; SRAM: memória estática (KB). "
                          "As alturas vão até a maior que cabe na memória em cada cena.",
                     posicao="htbp")

    # ---------------------------------------------------------------------------
    # 10. Números citados no texto
    # ---------------------------------------------------------------------------
    L = ["% gerado por tools/analyze.py — não editar"]
    L += [f"\\newcommand{{\\{k}}}{{{v}}}" for k, v in macros.items()]
    (SAIDA / "numeros.tex").write_text("\n".join(L) + "\n")
    velho = SAIDA / "completude.tex"
    if velho.exists():
        velho.unlink()  # substituído por numeros.tex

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

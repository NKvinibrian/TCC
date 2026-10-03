#!/usr/bin/env python3
"""Tessela o bule de Newell (32 retalhos de Bézier bicúbicos) em OBJ ASCII.

POR QUE PARTIR DOS RETALHOS, E NÃO DE UM .obj PRONTO
O documento (§4.6) pede a cena-modelo com "aproximadamente 1.000 triângulos".
As malhas de bule que circulam prontas têm de 6.000 a 12.000 triângulos, e
reduzi-las exigiria simplificação por métrica de erro — um algoritmo a mais para
justificar e validar, fora do escopo. O bule, porém, NÃO é originalmente uma
malha: Newell o publicou como 32 retalhos bicúbicos, e a malha é sempre uma
tesselação deles. Tesselar aqui, com o nível como parâmetro, dá a contagem
pedida a partir do dado original, sem aproximação intermediária.

    nível n  ->  32 * 2n^2 triângulos, menos os degenerados das linhas colapsadas
    n = 3    ->    ~570        n = 4  ->  ~1.008        n = 5  ->  ~1.580

NORMAIS ANALÍTICAS
Saem do produto vetorial das derivadas parciais do retalho, não da média das
faces vizinhas. São as normais exatas da superfície, o que importa porque o
fator "Sombreamento" do experimento compara flat contra Gouraud: com normais
aproximadas, parte da diferença visual medida viria do erro da aproximação e não
da técnica de sombreamento (R6).

Nos pontos onde uma linha inteira de pontos de controle coincide — o topo da
tampa e o centro do fundo — a derivada se anula e a normal é indefinida; ali o
cálculo recua um epsilon no parâmetro, que é o limite da normal por continuidade.

Uso:
    python3 tools/teapot2obj.py --nivel 4 --saida assets/teapot.obj
"""
import argparse
import math
import pathlib
import sys

DATA = pathlib.Path(__file__).parent / "data" / "newell_teapot.txt"


def carregar():
    pontos, retalhos = [], []
    for linha in DATA.read_text().splitlines():
        linha = linha.strip()
        if not linha or linha.startswith("#"):
            continue
        campos = linha.split()
        if campos[0] == "v":
            pontos.append(tuple(float(c) for c in campos[1:4]))
        elif campos[0] == "p":
            retalhos.append([int(c) - 1 for c in campos[1:17]])  # 1-based -> 0-based
    assert len(pontos) == 306 and len(retalhos) == 32, "dado do bule corrompido"
    return pontos, retalhos


# --- base de Bernstein cúbica e sua derivada ---------------------------------
def bernstein(t):
    s = 1.0 - t
    return (s * s * s, 3.0 * s * s * t, 3.0 * s * t * t, t * t * t)


def dbernstein(t):
    s = 1.0 - t
    return (-3.0 * s * s, 3.0 * s * s - 6.0 * s * t, 6.0 * s * t - 3.0 * t * t, 3.0 * t * t)


def avaliar(ctrl, u, v):
    """Ponto e derivadas parciais do retalho em (u, v)."""
    bu, bv = bernstein(u), bernstein(v)
    du, dv = dbernstein(u), dbernstein(v)
    p = [0.0, 0.0, 0.0]
    pu = [0.0, 0.0, 0.0]
    pv = [0.0, 0.0, 0.0]
    for i in range(4):
        for j in range(4):
            c = ctrl[i * 4 + j]
            for k in range(3):
                p[k] += bu[i] * bv[j] * c[k]
                pu[k] += du[i] * bv[j] * c[k]
                pv[k] += bu[i] * dv[j] * c[k]
    return p, pu, pv


def cruz(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def norma(a):
    return math.sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2])


def normalizar(a):
    n = norma(a)
    return [a[0] / n, a[1] / n, a[2] / n] if n > 1e-12 else [0.0, 0.0, 0.0]


def normal_em(ctrl, u, v):
    """Normal analítica, com recuo nos pontos de derivada nula."""
    for eps in (0.0, 1e-4, 1e-3, 1e-2):
        uu = min(max(u, eps), 1.0 - eps)
        vv = min(max(v, eps), 1.0 - eps)
        _, pu, pv = avaliar(ctrl, uu, vv)
        n = cruz(pu, pv)
        if norma(n) > 1e-9:
            return normalizar(n)
    return [0.0, 0.0, 1.0]


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--nivel", type=int, default=4,
                    help="subdivisões por lado do retalho (padrão 4 -> ~1.008 triângulos)")
    ap.add_argument("--saida", default="assets/teapot.obj")
    ap.add_argument("--raio", type=float, default=1.0,
                    help="raio da esfera envolvente após normalizar (0 = manter escala original)")
    args = ap.parse_args()
    n = args.nivel
    if n < 1:
        sys.exit("nível precisa ser >= 1")

    pontos, retalhos = carregar()

    # Malha soldada: pontos avaliados em retalhos vizinhos coincidem, e soldá-los
    # é o que faz a normal ser contínua através da costura — sem isso o Gouraud
    # mostraria uma linha visível em cada fronteira de retalho.
    chave_para_indice = {}
    posicoes, normais, contagem = [], [], []
    faces = []

    def indice_de(p, nrm):
        chave = (round(p[0], 6), round(p[1], 6), round(p[2], 6))
        i = chave_para_indice.get(chave)
        if i is None:
            i = len(posicoes)
            chave_para_indice[chave] = i
            posicoes.append(list(p))
            normais.append([0.0, 0.0, 0.0])
            contagem.append(0)
        for k in range(3):
            normais[i][k] += nrm[k]
        contagem[i] += 1
        return i

    for retalho in retalhos:
        ctrl = [pontos[i] for i in retalho]
        grade = []
        for iu in range(n + 1):
            linha = []
            for iv in range(n + 1):
                u, v = iu / n, iv / n
                p, _, _ = avaliar(ctrl, u, v)
                linha.append(indice_de(p, normal_em(ctrl, u, v)))
            grade.append(linha)

        for iu in range(n):
            for iv in range(n):
                a, b = grade[iu][iv], grade[iu + 1][iv]
                c, d = grade[iu + 1][iv + 1], grade[iu][iv + 1]
                # Quadrilátero -> dois triângulos. Índices repetidos aparecem nas
                # linhas colapsadas (topo da tampa, centro do fundo) e o
                # triângulo correspondente é degenerado — descartado aqui, e não
                # no alvo, onde custaria setup de rasterização todo quadro.
                for tri in ((a, b, c), (a, c, d)):
                    if len(set(tri)) == 3:
                        faces.append(tri)

    for i in range(len(normais)):
        normais[i] = normalizar(normais[i]) if contagem[i] else [0.0, 0.0, 1.0]

    # Z para cima (dado original) -> Y para cima (convenção da engine).
    # (x, y, z) -> (x, z, -y), rotação de -90° em torno de X.
    posicoes = [[p[0], p[2], -p[1]] for p in posicoes]
    normais = [[v[0], v[2], -v[1]] for v in normais]

    if args.raio > 0:
        cx = [(min(p[k] for p in posicoes) + max(p[k] for p in posicoes)) / 2 for k in range(3)]
        posicoes = [[p[k] - cx[k] for k in range(3)] for p in posicoes]
        r = max(norma(p) for p in posicoes)
        s = args.raio / r
        posicoes = [[p[k] * s for k in range(3)] for p in posicoes]

    # Sentido anti-horário visto de FORA, que é a convenção do backface culling
    # da engine.
    #
    # O critério é o VOLUME COM SINAL da malha, sum(a . (b x c))/6, e não a
    # normal analítica do retalho: o sinal do produto vetorial das derivadas
    # depende de qual parâmetro é chamado de u, uma escolha arbitrária do dado
    # original — neste conjunto, aliás, ele aponta para DENTRO. O volume, esse,
    # é positivo se e somente se as faces estão anti-horárias vistas de fora,
    # qualquer que seja a parametrização. Foi o teste no ápice da tampa, onde a
    # normal correta só pode ser (0, +1, 0), que revelou a inversão.
    volume = 0.0
    for a, b, c in faces:
        pa, pb, pc = posicoes[a], posicoes[b], posicoes[c]
        volume += sum(pa[k] * cruz(pb, pc)[k] for k in range(3))
    invertido = volume < 0
    if invertido:
        faces = [(a, c, b) for a, b, c in faces]

    # Com o sentido resolvido, as normais de vértice seguem as faces: se a
    # maioria discorda da normal geométrica, o conjunto inteiro é negado.
    concorda = 0
    for a, b, c in faces:
        pa, pb, pc = posicoes[a], posicoes[b], posicoes[c]
        g = cruz([pb[k] - pa[k] for k in range(3)], [pc[k] - pa[k] for k in range(3)])
        nm = [normais[a][k] + normais[b][k] + normais[c][k] for k in range(3)]
        concorda += 1 if sum(g[k] * nm[k] for k in range(3)) > 0 else -1
    if concorda < 0:
        normais = [[-v[0], -v[1], -v[2]] for v in normais]

    saida = pathlib.Path(args.saida)
    saida.parent.mkdir(parents=True, exist_ok=True)
    with saida.open("w") as f:
        f.write("# Bule de Newell (1975), tesselado a partir dos 32 retalhos de Bezier.\n")
        f.write(f"# Gerado por tools/teapot2obj.py --nivel {n} --raio {args.raio}\n")
        f.write(f"# {len(posicoes)} vertices, {len(faces)} triangulos. Y para cima.\n")
        f.write("o teapot\n")
        for p in posicoes:
            f.write(f"v {p[0]:.6f} {p[1]:.6f} {p[2]:.6f}\n")
        for v in normais:
            f.write(f"vn {v[0]:.6f} {v[1]:.6f} {v[2]:.6f}\n")
        for a, b, c in faces:
            f.write(f"f {a+1}//{a+1} {b+1}//{b+1} {c+1}//{c+1}\n")

    print(f"{saida}: {len(posicoes)} vertices, {len(faces)} triangulos"
          f"{' (orientacao invertida)' if invertido else ''}")


if __name__ == "__main__":
    main()

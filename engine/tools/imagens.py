#!/usr/bin/env python3
"""Imagens de qualidade visual para o capítulo de resultados.

Para cada caso, procura na órbita o quadro de MAIOR divergência forte e grava
a referência, a alternativa e o mapa de divergência (build/e3d_qualidade
--dump), convertidos para PNG em dados/analise/img/. Escolher o pior quadro, e
não um quadro qualquer, é deliberado: a figura deve mostrar o artefato no seu
máximo, e a tabela de qualidade informa quão raro esse máximo é.

PNG escrito à mão (zlib + struct): nenhuma dependência além da biblioteca
padrão, e os pixels saem ampliados por replicação, sem suavização — um pixel
divergente continua um quadrado nítido na página.

Uso:
    python3 tools/imagens.py
"""
import pathlib
import re
import struct
import subprocess
import sys
import tempfile
import zlib

RAIZ = pathlib.Path(__file__).resolve().parent.parent
BIN = RAIZ / "build" / "e3d_qualidade"
SAIDA = RAIZ / "dados" / "analise" / "img"
CENAS = {"cubo": 0, "esfera": 1, "modelo": 2, "composta": 3}

# (nome do arquivo, cena, comparação do --dump, quadro fixo ou None = o pior)
CASOS = [
    ("pintor_composta", "composta", "pintor", None),
    ("pintor_modelo", "modelo", "pintor", None),
    ("sombreamento_esfera", "esfera", "flat_gouraud", 40),
]


def ppm_para_png(src, dst, escala=2):
    dados = pathlib.Path(src).read_bytes()
    cab = dados.split(b"\n", 3)
    w, h = map(int, cab[1].split())
    px = cab[3]
    linhas = []
    for y in range(h):
        linha = px[y * w * 3:(y + 1) * w * 3]
        linha = b"".join(linha[i:i + 3] * escala for i in range(0, len(linha), 3))
        linhas += [b"\x00" + linha] * escala

    def bloco(tipo, conteudo):
        c = struct.pack(">I", len(conteudo)) + tipo + conteudo
        return c + struct.pack(">I", zlib.crc32(tipo + conteudo) & 0xFFFFFFFF)

    png = (b"\x89PNG\r\n\x1a\n"
           + bloco(b"IHDR", struct.pack(">IIBBBBB", w * escala, h * escala, 8, 2, 0, 0, 0))
           + bloco(b"IDAT", zlib.compress(b"".join(linhas), 9)) + bloco(b"IEND", b""))
    pathlib.Path(dst).write_bytes(png)


def dump(cena, quadro, prefixo):
    p = subprocess.run([str(BIN), "--dump", str(CENAS[cena]), str(quadro), str(prefixo)],
                       capture_output=True, text=True, check=True)
    fortes = {}
    for linha in p.stderr.splitlines():
        m = re.match(r"(\S+)\s+forte\s+(\d+) px", linha)
        if m:
            fortes[m.group(1)] = int(m.group(2))
    return fortes


def main():
    if not BIN.exists():
        sys.exit(f"{BIN} não existe — compile com: cmake --build build --target e3d_qualidade")
    SAIDA.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        for nome, cena, comp, quadro in CASOS:
            if quadro is None:
                pior, quadro = -1, 0
                for q in range(512):
                    n = dump(cena, q, pathlib.Path(tmp) / "x")[comp]
                    if n > pior:
                        pior, quadro = n, q
            n = dump(cena, quadro, pathlib.Path(tmp) / "y")[comp]
            for parte in ("ref", "alt", "mapa"):
                ppm_para_png(pathlib.Path(tmp) / f"y_{comp}_{parte}.ppm",
                             SAIDA / f"{nome}_{parte}.png")
            (SAIDA / f"{nome}.txt").write_text(f"quadro={quadro} forte_px={n}\n")
            print(f"{nome}: quadro {quadro}, {n} px de divergência forte")


if __name__ == "__main__":
    main()

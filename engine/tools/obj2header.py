#!/usr/bin/env python3
"""Converte OBJ ASCII em cabeçalho C++ com a malha embarcada no binário.

O documento (§4.3) especifica as cenas-teste "em formato OBJ ASCII, embarcadas
no binário (sem leitura de arquivo em tempo de execução)". Este script é a
ponte: o OBJ é a fonte versionada e legível, o cabeçalho gerado é o que o
compilador embute em .rodata — no ESP32, flash mapeada, zero bytes de SRAM.

O cabeçalho é GERADO E VERSIONADO junto do OBJ, de propósito: compilar para o
alvo não pode depender de ter Python instalado, e ter os bytes exatos no
histórico é o que torna uma medição antiga reproduzível.

Posições e normais saem como `float` e são convertidas para o escalar da
configuração em make<S>(), em tempo de compilação. Assim a MESMA malha serve às
duas variantes do fator "Aritmética" sem um segundo arquivo — e sem que a
conversão custe nada em tempo de execução.

Uso:
    python3 tools/obj2header.py assets/teapot.obj include/e3d/scenes/teapot.hpp
"""
import argparse
import math
import pathlib
import re


def parse_obj(texto):
    pos, nrm, faces = [], [], []

    def idx(campo, total):
        i = int(campo)
        return i - 1 if i > 0 else total + i  # negativo = relativo ao fim

    for linha in texto.splitlines():
        campos = linha.split()
        if not campos or campos[0].startswith("#"):
            continue
        if campos[0] == "v":
            pos.append(tuple(float(c) for c in campos[1:4]))
        elif campos[0] == "vn":
            nrm.append(tuple(float(c) for c in campos[1:4]))
        elif campos[0] == "f":
            canto = []
            for termo in campos[1:]:
                partes = termo.split("/")
                iv = idx(partes[0], len(pos))
                inn = idx(partes[2], len(nrm)) if len(partes) > 2 and partes[2] else None
                canto.append((iv, inn))
            # Leque a partir do primeiro canto: qualquer polígono convexo vira
            # triângulos sem mudar a orientação.
            for k in range(1, len(canto) - 1):
                faces.append((canto[0], canto[k], canto[k + 1]))
    return pos, nrm, faces


def normais_suaves(pos, faces):
    """Média ponderada por área das normais das faces incidentes.

    Só entra em ação quando o OBJ não traz `vn`. Ponderar por área (o
    comprimento do produto vetorial já é o dobro dela) evita que um triângulo
    minúsculo pese tanto quanto um grande na normal do vértice compartilhado.
    """
    acc = [[0.0, 0.0, 0.0] for _ in pos]
    for (a, _), (b, _), (c, _) in faces:
        pa, pb, pc = pos[a], pos[b], pos[c]
        u = [pb[k] - pa[k] for k in range(3)]
        v = [pc[k] - pa[k] for k in range(3)]
        g = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
        for i in (a, b, c):
            for k in range(3):
                acc[i][k] += g[k]
    saida = []
    for v in acc:
        n = math.sqrt(sum(c * c for c in v))
        saida.append(tuple(c / n for c in v) if n > 1e-12 else (0.0, 0.0, 1.0))
    return saida


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("obj")
    ap.add_argument("cabecalho")
    ap.add_argument("--nome", help="nome do namespace (padrão: nome do arquivo)")
    args = ap.parse_args()

    caminho = pathlib.Path(args.obj)
    nome = args.nome or re.sub(r"\W", "_", caminho.stem)
    pos, nrm, faces = parse_obj(caminho.read_text())
    if not faces:
        raise SystemExit(f"{caminho}: nenhuma face encontrada")

    if not nrm:
        suaves = normais_suaves(pos, faces)
        faces = [tuple((iv, iv) for iv, _ in tri) for tri in faces]
        nrm = suaves

    # Um vértice da engine é um par (posição, normal): o mesmo ponto com duas
    # normais — a quina de um cubo — precisa virar dois vértices, senão a aresta
    # viva vira arredondada sob Gouraud.
    mapa, vertices, indices = {}, [], []
    for tri in faces:
        for iv, inn in tri:
            chave = (iv, inn)
            i = mapa.get(chave)
            if i is None:
                i = len(vertices)
                mapa[chave] = i
                vertices.append((pos[iv], nrm[inn] if inn is not None else (0.0, 0.0, 1.0)))
            indices.append(i)

    if len(vertices) > 65535:
        raise SystemExit(f"{len(vertices)} vértices: o índice de 16 bits do MeshView não alcança")

    nv, nt = len(vertices), len(indices) // 3

    def vec(v):
        return "{%s}" % ", ".join(f"{c:.6f}f" for c in v)

    L = []
    L.append(f"// e3d/scenes/{nome}.hpp — GERADO por tools/obj2header.py. Não editar à mão.")
    L.append(f"// Fonte: {caminho.as_posix()} ({nv} vértices, {nt} triângulos).")
    L.append("//")
    L.append("// Os dados são `constexpr`: nascem em .rodata, que no ESP32 é flash mapeada")
    L.append("// — a cena não custa um byte de SRAM (documento, §4.3).")
    L.append("#pragma once")
    L.append("")
    L.append("#include <cstdint>")
    L.append("")
    L.append('#include "e3d/core/mesh.hpp"')
    L.append("")
    L.append(f"namespace e3d::scenes::{nome} {{")
    L.append("")
    L.append(f"inline constexpr int kVertexCount   = {nv};")
    L.append(f"inline constexpr int kTriangleCount = {nt};")
    L.append("")
    L.append(f"inline constexpr float kPos[kVertexCount][3] = {{")
    L.extend("    " + vec(p) + "," for p, _ in vertices)
    L.append("};")
    L.append("")
    L.append(f"inline constexpr float kNrm[kVertexCount][3] = {{")
    L.extend("    " + vec(n) + "," for _, n in vertices)
    L.append("};")
    L.append("")
    L.append("inline constexpr std::uint16_t kIdx[kTriangleCount * 3] = {")
    for i in range(0, len(indices), 12):
        L.append("    " + ", ".join(str(v) for v in indices[i:i + 12]) + ",")
    L.append("};")
    L.append("")
    L.append("template <class S>")
    L.append("struct Data {")
    L.append("    Vertex<S> vertices[kVertexCount];")
    L.append("};")
    L.append("")
    L.append("// Conversão em tempo de COMPILAÇÃO: com S = fx16 os literais viram Q16.16")
    L.append("// aqui, não no alvo. O laço não sobrevive ao -O2 — o resultado é uma tabela.")
    L.append("template <class S>")
    L.append("constexpr Data<S> make() noexcept {")
    L.append("    using T = ScalarTraits<S>;")
    L.append("    Data<S> d{};")
    L.append("    for (int i = 0; i < kVertexCount; ++i) {")
    L.append("        d.vertices[i].pos = {T::from_float(kPos[i][0]), T::from_float(kPos[i][1]),")
    L.append("                             T::from_float(kPos[i][2])};")
    L.append("        d.vertices[i].normal = {T::from_float(kNrm[i][0]), T::from_float(kNrm[i][1]),")
    L.append("                                T::from_float(kNrm[i][2])};")
    L.append("    }")
    L.append("    return d;")
    L.append("}")
    L.append("")
    L.append("template <class S>")
    L.append("constexpr MeshView<S> view_of(const Data<S>& d) noexcept {")
    L.append("    return MeshView<S>{d.vertices, kIdx, kVertexCount, kTriangleCount};")
    L.append("}")
    L.append("")
    L.append(f"}}  // namespace e3d::scenes::{nome}")
    L.append("")

    destino = pathlib.Path(args.cabecalho)
    destino.parent.mkdir(parents=True, exist_ok=True)
    destino.write_text("\n".join(L))
    print(f"{destino}: {nv} vértices, {nt} triângulos, {destino.stat().st_size // 1024} KB")


if __name__ == "__main__":
    main()

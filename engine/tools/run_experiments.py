#!/usr/bin/env python3
"""Executa a campanha experimental: 32 configurações x 4 cenas x N repetições.

Implementa o protocolo do documento (§4.7), um passo por vez:

    1. compila a engine com a combinação selecionada   -> pio run
    2. carrega o binário no ESP32                      -> pio run -t upload
    3. reinicializa e descarta o aquecimento           -> pulso no RTS
    4. coleta uma amostra de tempo por quadro          -> CSV pela serial
    5. registra pico de SRAM e tamanho do binário      -> linker + dispositivo
    6. repete N vezes, com reset entre repetições      -> sem regravar

A regravação só acontece ao TROCAR de combinação, como o §4.7 prevê: cada
combinação é um binário distinto, e reinicializar basta para repetir a medição.

Duas saídas, em dados/:
    quadros.csv    uma linha por quadro medido — a unidade amostral do §4.5.2
    execucoes.csv  uma linha por execução, com memória, tamanho e descritivas

Retomada automática: execuções já presentes em execucoes.csv são puladas, de
modo que a campanha pode ser interrompida e continuada sem perder o que já foi
medido.

O TEMPO DE QUADRO TEM TRÊS PARCELAS, medidas pelo relógio do alvo e somadas
aqui: a geometria (begin_frame: transformação, iluminação, recorte, culling e
a ordenação do pintor), o desenho (o laço de faixas) e a apresentação (a
espera pelo barramento). O total, a taxa de quadros e os quadros perdidos são
calculados sobre a soma das três.

Medição de controle (--controle): o mesmo binário com -D E3D_SO_LIMPEZA, que
pula a rasterização; o tempo de desenho passa a ser só a limpeza das faixas e o
laço de bandas, que não dependem da configuração. Grava em dados/controle/,
separado da campanha. Basta a configuração de referência em cada cena:
    python3 tools/run_experiments.py --controle --reps 1 \
        --filtro escalar=float raster=edge vis=zbuffer shade=flat cull=on

Uso:
    python3 tools/run_experiments.py --reps 3
    python3 tools/run_experiments.py --cenas modelo --reps 1      # só uma cena
    python3 tools/run_experiments.py --listar                     # o que falta
"""
import argparse
import csv
import glob
import itertools
import os
import pathlib
import statistics
import subprocess
import sys
import time

RAIZ = pathlib.Path(__file__).resolve().parent.parent
PROJ = RAIZ / "esp32"
DADOS = RAIZ / "dados"
ENV = "bench"

# Os cinco fatores do §4.5.1. O primeiro nível de cada um é o da configuração de
# referência; a ordem não afeta o resultado, só a ordem de execução.
FATORES = [
    ("escalar", [("float", "float"), ("fx16", "::e3d::fx16")]),
    ("raster", [("edge", "::e3d::EdgeFunctionRaster"),
                ("scanline", "::e3d::ScanlineRaster")]),
    ("vis", [("zbuffer", "::e3d::ZBuffer"), ("paint", "::e3d::PaintOrder")]),
    ("shade", [("flat", "::e3d::FlatShader"), ("gouraud", "::e3d::GouraudShader")]),
    ("cull", [("on", "true"), ("off", "false")]),
]
MACRO = {"escalar": "E3D_SCALAR", "raster": "E3D_RASTER", "vis": "E3D_VISIBILITY",
         "shade": "E3D_SHADER", "cull": "E3D_CULL"}
CENAS = ["cubo", "esfera", "modelo", "composta"]

COLUNAS_QUADRO = ["execucao", "escalar", "raster", "vis", "shade", "cull", "cena", "rep",
                  "quadro", "geometria_us", "desenho_us", "apresentacao_us", "submetidos",
                  "cortados", "rasterizados", "estouro"]
COLUNAS_EXEC = ["execucao", "escalar", "raster", "vis", "shade", "cull", "cena", "rep",
                "quadros", "geometria_us_media", "geometria_us_dp", "desenho_us_media",
                "desenho_us_dp", "apresentacao_us_media", "apresentacao_us_dp",
                "total_us_media", "fps", "perdidos_33ms", "estatico_b", "heap_pico_b",
                "ram_link_b", "flash_b", "estouro_total"]


# --- pyserial vive no Python do PlatformIO; reexecuta lá se preciso ----------
def garantir_pyserial():
    try:
        import serial  # noqa: F401
        return
    except ImportError:
        pass
    pio = subprocess.run(["which", "pio"], capture_output=True, text=True).stdout.strip()
    if pio:
        shebang = pathlib.Path(pio).read_text(errors="ignore").splitlines()[0]
        if shebang.startswith("#!"):
            interp = shebang[2:].strip()
            if pathlib.Path(interp).exists() and interp != sys.executable:
                # -u explícito: o execv NÃO herda o modo sem buffer do processo
                # original, e com a saída redirecionada para arquivo o
                # acompanhamento da campanha ficaria horas atrasado.
                os.execv(interp, [interp, "-u"] + sys.argv)
    sys.exit("pyserial não encontrado. Instale com: pip install pyserial")


def combinacoes():
    for niveis in itertools.product(*[[n[0] for n in f[1]] for f in FATORES]):
        yield dict(zip([f[0] for f in FATORES], niveis))


def flags(cfg, cena):
    valor = {}
    for nome, niveis in FATORES:
        valor[nome] = dict(niveis)[cfg[nome]]
    partes = [f"-D {MACRO[n]}={valor[n]}" for n, _ in FATORES]
    partes.append(f"-D E3D_SCENE={CENAS.index(cena)}")
    return " ".join(partes)


def id_execucao(cfg, cena, rep):
    return "-".join([cfg[n] for n, _ in FATORES] + [cena, f"r{rep}"])


def localizar_porta(preferida):
    """A porta da placa, ou None.

    O nome NÃO é fixo: o macOS o deriva da entrada USB usada, e a mesma placa
    aparece como /dev/cu.usbserial-10 numa entrada e -110 noutra. Com o nome
    fixo, uma reconexão em outra entrada fazia toda gravação falhar. Vale a
    preferida se existir; senão, a única porta USB-serial presente. Com mais de
    uma, não há como escolher sem perguntar.
    """
    if preferida != "auto" and pathlib.Path(preferida).exists():
        return preferida
    candidatas = sorted(glob.glob("/dev/cu.usbserial-*") + glob.glob("/dev/ttyUSB*"))
    return candidatas[0] if len(candidatas) == 1 else None


def esperar_porta(porta, espera=600.0):
    """Bloqueia até a porta reaparecer. Devolve a porta, ou None se desistir.

    A campanha morreu uma vez por desaparecimento do adaptador USB-serial
    depois de ~130 ciclos de reset e regravação. Sem esta espera, o executor
    percorre as combinações restantes compilando e falhando a gravação uma a
    uma — meia hora de trabalho perdido e nenhuma medição. Esperar a porta
    voltar transforma uma reconexão de cabo em pausa de segundos.
    """
    atual = localizar_porta(porta)
    if atual:
        return atual
    print(f"\n!! {porta} sumiu — reconecte a placa (aguardando até "
          f"{espera / 60:.0f} min)", flush=True)
    limite = time.time() + espera
    while time.time() < limite:
        time.sleep(2.0)
        atual = localizar_porta(porta)
        if atual:
            time.sleep(2.0)  # deixa o driver assentar antes de gravar
            print(f"!! porta de volta ({atual}), retomando", flush=True)
            return atual
    return None


def pio(args, build_flags, verboso=False):
    amb = dict(os.environ, PLATFORMIO_BUILD_FLAGS=build_flags)
    p = subprocess.run(["pio"] + args, cwd=PROJ, env=amb, capture_output=True, text=True)
    if verboso or p.returncode != 0:
        sys.stdout.write(p.stdout[-4000:])
        sys.stderr.write(p.stderr[-4000:])
    return p


def tamanho_ram(saida):
    for linha in saida.splitlines():
        if linha.startswith("RAM:"):
            return int(linha.split("used")[1].split("bytes")[0].strip())
    return 0


def coletar(porta, espera=180.0):
    """Reinicia a placa e lê uma execução inteira. Devolve (meta, linhas)."""
    import serial

    with serial.Serial(porta, 115200, timeout=1.0) as s:
        # Pulso no RTS reinicia o ESP32 (RTS -> EN). DTR fica em nível alto para
        # que o GPIO0 não caia e a placa não entre no bootloader.
        s.dtr = False
        s.rts = True
        time.sleep(0.12)
        s.reset_input_buffer()
        s.rts = False

        meta, linhas = {}, []
        dentro = False
        limite = time.time() + espera
        while time.time() < limite:
            bruto = s.readline()
            if not bruto:
                continue
            linha = bruto.decode("utf-8", "replace").strip()
            if linha.startswith("#e3d-inicio"):
                dentro, meta, linhas = True, {}, []
                continue
            if not dentro:
                continue
            if linha.startswith("#e3d-fim"):
                return meta, linhas
            if linha.startswith("#"):
                campos = linha.split()
                for campo in campos[1:]:
                    if "=" in campo:
                        chave, valor = campo.split("=", 1)
                        meta[chave] = valor
                continue
            # quadro, geometria, desenho, apresentação, submetidos, cortados,
            # rasterizados, estouro — o "#csv" do alvo
            partes = linha.split(",")
            if len(partes) == 8:
                try:
                    linhas.append([int(x) for x in partes])
                except ValueError:
                    pass  # ruído de boot
        raise TimeoutError(f"a placa não completou a execução em {espera:.0f} s")


def descritivas(linhas):
    geo = [l[1] for l in linhas]
    desenho = [l[2] for l in linhas]
    apres = [l[3] for l in linhas]
    total = [g + d + a for g, d, a in zip(geo, desenho, apres)]
    dp = lambda v: statistics.stdev(v) if len(v) > 1 else 0.0
    media_total = statistics.mean(total)
    return {
        "quadros": len(linhas),
        "geometria_us_media": round(statistics.mean(geo), 1),
        "geometria_us_dp": round(dp(geo), 1),
        "desenho_us_media": round(statistics.mean(desenho), 1),
        "desenho_us_dp": round(dp(desenho), 1),
        "apresentacao_us_media": round(statistics.mean(apres), 1),
        "apresentacao_us_dp": round(dp(apres), 1),
        "total_us_media": round(media_total, 1),
        # Taxa de quadros DERIVADA do tempo por quadro, como o §4.5.2 define —
        # e não do relógio de parede, que incluiria a impressão pela serial.
        "fps": round(1e6 / media_total, 2) if media_total else 0,
        # Métrica 5: fração de quadros que estouram o orçamento de 33 ms.
        "perdidos_33ms": round(sum(1 for t in total if t > 33000) / len(total), 4),
        "estouro_total": sum(l[7] for l in linhas),
    }


def carregar_feitas():
    caminho = DADOS / "execucoes.csv"
    if not caminho.exists():
        return set()
    with caminho.open() as f:
        return {l["execucao"] for l in csv.DictReader(f)}


def anexar(caminho, colunas, linhas):
    novo = not caminho.exists()
    with caminho.open("a", newline="") as f:
        w = csv.writer(f)
        if novo:
            w.writerow(colunas)
        w.writerows(linhas)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--porta", default="auto",
                    help="porta serial da placa (padrão: a única /dev/cu.usbserial-* presente)")
    ap.add_argument("--reps", type=int, default=3, help="repetições por combinação (§4.7: N >= 3)")
    ap.add_argument("--cenas", nargs="*", default=CENAS, choices=CENAS)
    ap.add_argument("--filtro", nargs="*", default=[],
                    help="restringe níveis, ex.: vis=paint escalar=float")
    ap.add_argument("--listar", action="store_true", help="mostra o que falta e sai")
    ap.add_argument("--so-compilar", action="store_true",
                    help="compila todas as combinações sem gravar nem medir; serve para "
                         "descobrir antes da campanha se alguma estoura a SRAM")
    ap.add_argument("--controle", action="store_true",
                    help="medição de controle com -D E3D_SO_LIMPEZA, gravada em dados/controle/")
    ap.add_argument("--dados", default=None,
                    help="diretório de saída alternativo, para medições de diagnóstico que "
                         "não fazem parte da campanha")
    ap.add_argument("--extra", default="",
                    help="macros de compilação acrescentadas a todas as combinações, ex.: "
                         "\"-D E3D_BAND_H=24\" (medições auxiliares; use com --dados)")
    ap.add_argument("--verboso", action="store_true")
    args = ap.parse_args()

    global DADOS
    if args.dados:
        DADOS = pathlib.Path(args.dados).resolve()
    extra = (" " + args.extra) if args.extra else ""
    if args.controle:
        DADOS = DADOS / "controle"
        extra += " -D E3D_SO_LIMPEZA"

    restricao = dict(f.split("=", 1) for f in args.filtro)
    DADOS.mkdir(parents=True, exist_ok=True)
    feitas = carregar_feitas()

    tarefas = []
    for cfg in combinacoes():
        if any(cfg[k] != v for k, v in restricao.items()):
            continue
        for cena in args.cenas:
            reps = [r for r in range(1, args.reps + 1)
                    if id_execucao(cfg, cena, r) not in feitas]
            if reps:
                tarefas.append((cfg, cena, reps))

    total = sum(len(r) for _, _, r in tarefas)
    print(f"{len(tarefas)} combinações a gravar, {total} execuções a medir "
          f"({len(feitas)} já feitas)")
    if args.listar or not tarefas:
        for cfg, cena, reps in tarefas:
            print("  ", id_execucao(cfg, cena, 0)[:-3], cena, "reps", reps)
        return

    if args.so_compilar:
        falhas = 0
        for cfg, cena, _ in tarefas:
            rotulo = "-".join(cfg[k] for k, _ in FATORES) + f"-{cena}"
            p = pio(["run", "-e", ENV], flags(cfg, cena) + extra, args.verboso)
            ram = tamanho_ram(p.stdout)
            ok = p.returncode == 0
            falhas += not ok
            print(f"{'ok ' if ok else 'FALHA'} {rotulo:52s} ram={ram}")
        print(f"\n{len(tarefas) - falhas}/{len(tarefas)} combinações compilam")
        return

    garantir_pyserial()
    inicio = time.time()
    feito = 0
    for cfg, cena, reps in tarefas:
        rotulo = " ".join(f"{k}={cfg[k]}" for k, _ in FATORES) + f" cena={cena}"
        bf = flags(cfg, cena) + extra
        print(f"\n=== {rotulo}")

        porta = esperar_porta(args.porta)
        if not porta:
            print("a porta não voltou — interrompendo. Os dados coletados "
                  "estão salvos; rode de novo para retomar.")
            break
        args.porta = porta

        p = pio(["run", "-e", ENV], bf, args.verboso)
        if p.returncode != 0:
            print("   compilação falhou — pulando")
            continue
        ram = tamanho_ram(p.stdout)
        binario = PROJ / ".pio" / "build" / ENV / "firmware.bin"
        flash = binario.stat().st_size if binario.exists() else 0

        # A porta vai explícita: a do platformio.ini é fixa e não acompanha a
        # placa quando ela muda de entrada USB (ver localizar_porta).
        gravar = ["run", "-e", ENV, "-t", "upload", "--upload-port", args.porta]
        if pio(gravar, bf, args.verboso).returncode != 0:
            # Uma falha de gravação costuma ser a placa sumindo do barramento.
            # Confere a porta e tenta uma segunda vez antes de desistir da
            # combinação — desistir deixa um buraco no desenho fatorial.
            porta = esperar_porta(args.porta)
            if not porta:
                print("a porta não voltou — interrompendo. Os dados coletados "
                      "estão salvos; rode de novo para retomar.")
                break
            args.porta = porta
            gravar[-1] = porta
            if pio(gravar, bf, args.verboso).returncode != 0:
                print("   gravação falhou duas vezes — pulando")
                continue

        for rep in reps:
            eid = id_execucao(cfg, cena, rep)
            # Uma tentativa a mais antes de desistir: o pulso de reset falha de
            # vez em quando e a placa fica ociosa no estado de fim de execução,
            # o que só se manifesta como estouro do tempo de espera. Repetir
            # custa segundos; perder a célula custa um buraco no desenho
            # fatorial, que estraga a ANOVA inteira daquela cena.
            meta, linhas = None, None
            for tentativa in (1, 2):
                try:
                    meta, linhas = coletar(args.porta)
                    break
                except (TimeoutError, OSError) as e:
                    print(f"   rep {rep}: tentativa {tentativa} — {e}")
            if linhas is None:
                continue
            if not linhas:
                print(f"   rep {rep}: nenhuma amostra")
                continue

            # Integridade: o binário que respondeu é o que pedimos? Sem esta
            # checagem, uma gravação silenciosamente falha produziria dados da
            # configuração anterior, com o rótulo da nova.
            esperado = {"escalar": cfg["escalar"], "raster": cfg["raster"],
                        "vis": cfg["vis"], "shade": cfg["shade"], "cena": cena,
                        "cull": "1" if cfg["cull"] == "on" else "0"}
            divergente = [k for k, v in esperado.items() if meta.get(k) != v]
            if divergente:
                print(f"   rep {rep}: DESCARTADA — o alvo reportou {[(k, meta.get(k)) for k in divergente]}")
                continue

            d = descritivas(linhas)
            comum = [cfg[n] for n, _ in FATORES] + [cena, rep]
            anexar(DADOS / "quadros.csv", COLUNAS_QUADRO,
                   [[eid] + comum + l for l in linhas])
            anexar(DADOS / "execucoes.csv", COLUNAS_EXEC, [[eid] + comum + [
                d["quadros"], d["geometria_us_media"], d["geometria_us_dp"],
                d["desenho_us_media"], d["desenho_us_dp"],
                d["apresentacao_us_media"], d["apresentacao_us_dp"], d["total_us_media"],
                d["fps"], d["perdidos_33ms"], int(meta.get("estatico", 0)),
                int(meta.get("heap_pico_uso", 0)), ram, flash, d["estouro_total"]]])

            feito += 1
            decorrido = time.time() - inicio
            resta = decorrido / feito * (total - feito)
            print(f"   rep {rep}: {d['fps']:.1f} fps · geometria "
                  f"{d['geometria_us_media']/1000:.2f} ms · desenho "
                  f"{d['desenho_us_media']/1000:.2f} ms · apresentação "
                  f"{d['apresentacao_us_media']/1000:.2f} ms · perdidos "
                  f"{d['perdidos_33ms']*100:.1f}% · estático {meta.get('estatico')} B "
                  f"· flash {flash} B  [{feito}/{total}, faltam {resta/60:.0f} min]")

    print(f"\nconcluído: {feito} execuções em {(time.time() - inicio)/60:.1f} min")


if __name__ == "__main__":
    main()

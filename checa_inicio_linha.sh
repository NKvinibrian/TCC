#!/usr/bin/env bash
# Lista linhas do PDF compilado que começam com símbolo ou número.
# Uso: ./checa_inicio_linha.sh [main.pdf]
PDF="${1:-main.pdf}"
TXT="$(mktemp)"
pdftotext "$PDF" "$TXT"
awk '/^[[:space:]]*[0-9(\[—–.,;:×+=]/ && length($0)>25 && $0 !~ /^[[:space:]]*[0-9]+\.[0-9]/ {
    printf "%5d: %s\n", NR, substr($0,1,90)
}' "$TXT"
rm -f "$TXT"

#!/usr/bin/env bash
set -euo pipefail

NS3_REPO="${NS3_REPO:-https://gitlab.com/nsnam/ns-3-dev.git}"
NS3_TAG="${NS3_TAG:-ns-3.46.1}"
NR_REPO="${NR_REPO:-https://gitlab.com/cttc-lena/nr.git}"
NR_TAG="${NR_TAG:-v4.1.1}"

WORK_DIR="/workspace/work"
NS3_DIR="$WORK_DIR/ns-3-dev"
OVERLAY_DIR="/workspace/overlay/ns-3-dev"

mkdir -p "$WORK_DIR"

if [[ ! -d "$NS3_DIR/.git" ]]; then
	echo "[setup] Clonando ns-3 de $NS3_REPO"
	git clone "$NS3_REPO" "$NS3_DIR"
fi

echo "[setup] Checkout ns-3 tag $NS3_TAG"
git -C "$NS3_DIR" fetch --tags --force
git -C "$NS3_DIR" checkout -f "$NS3_TAG"

mkdir -p "$NS3_DIR/contrib"
if [[ -d "$NS3_DIR/contrib/nr/.git" ]]; then
	echo "[setup] NR já presente em contrib/nr"
else
	rm -rf "$NS3_DIR/contrib/nr"
	echo "[setup] Clonando NR de $NR_REPO"
	git clone "$NR_REPO" "$NS3_DIR/contrib/nr"
fi

echo "[setup] Checkout NR tag $NR_TAG"
git -C "$NS3_DIR/contrib/nr" fetch --tags --force
git -C "$NS3_DIR/contrib/nr" checkout -f "$NR_TAG"

if [[ ! -f "$OVERLAY_DIR/scratch/binmimo.cc" ]] || [[ ! -f "$OVERLAY_DIR/parse_binmimo.py" ]]; then
	echo "ERRO: overlay não encontrado em $OVERLAY_DIR" >&2
	echo "Esperado: $OVERLAY_DIR/scratch/binmimo.cc e $OVERLAY_DIR/parse_binmimo.py" >&2
	exit 1
fi

echo "[setup] Aplicando arquivos customizados"
install -D "$OVERLAY_DIR/scratch/binmimo.cc" "$NS3_DIR/scratch/binmimo.cc"
install -D "$OVERLAY_DIR/parse_binmimo.py" "$NS3_DIR/parse_binmimo.py"

cd "$NS3_DIR"

./ns3 configure
./ns3 build
./ns3 run binmimo

OUTPUT_BASE=""
if [[ -f "build/scratch/binmimo-srs.bin" ]]; then
	OUTPUT_BASE="build/scratch"
elif [[ -f "binmimo-srs.bin" ]]; then
	OUTPUT_BASE="."
else
	echo "ERRO: não encontrei binmimo-srs.bin nem em build/scratch nem na raiz de $NS3_DIR" >&2
	exit 1
fi

python3 parse_binmimo.py --base "$OUTPUT_BASE"

echo "Arquivos gerados em: $NS3_DIR/$OUTPUT_BASE"
echo "Gráficos em: $NS3_DIR/$OUTPUT_BASE/plots"

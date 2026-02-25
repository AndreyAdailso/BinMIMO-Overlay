# BinMIMO Overlay (ns-3 + NR)

Este repositório **não** versiona toda a árvore do ns-3.
Ele guarda apenas os arquivos customizados do cenário BinMIMO e scripts para reproduzir o ambiente.

## O que tem aqui

- `overlay/ns-3-dev/scratch/binmimo.cc`: cenário customizado
- `overlay/ns-3-dev/parse_binmimo.py`: parser + geração de gráficos
- `run_in_container.sh`: baixa ns-3 e NR, aplica overlay e executa
- `Dockerfile`: ambiente de build/execução

## Cenário simulado

O cenário `binmimo` modela um enlace NR downlink com:

- 1 gNB e 1 UE
- banda em 3.5 GHz com 20 MHz
- modelo de canal 3GPP (`UMa`, `ThreeGpp`)
- antenas: gNB 2x2 e UE 1x1

## Dados capturados

O cenário grava telemetria binária em três arquivos:

- **Métricas de canal**: SRS (SINR/SNR), matriz H do canal
- **Feedback MIMO e DCI**: CQI, MCS, RI, rank, TB size, NDI, RV
- **Metadados**: frame, subframe, slot, nodeId, cellId, rnti, bwpId, harqId

Depois da simulação, o parser `parse_binmimo.py` lê esses arquivos e gera gráficos de:

- evolução de SRS (`SINR`/`SNR`)
- feedback MIMO e DCI (`CQI`, `MCS`, `RI`, `rank`, `TB size`)
- heatmaps do canal (magnitude de `H` em dB)

## Como executar (container)

### 1) Build da imagem

```bash
docker build -t binmimo-ns3 .
```

### 2) Rodar container

```bash
docker run --rm -it -v "$PWD":/workspace binmimo-ns3 bash
```

### 3) Dentro do container

```bash
chmod +x /workspace/run_in_container.sh
/workspace/run_in_container.sh
```

O script faz:
1. Clone do ns-3 em `/workspace/work/ns-3-dev`
2. Checkout do ns-3 em `ns-3.46.1`
3. Clone do NR em `contrib/nr`
4. Checkout do NR em `v4.1.1`
5. Cópia dos arquivos do overlay para os caminhos corretos
6. `./ns3 configure`, `./ns3 build`, `./ns3 run binmimo`
7. Execução do parser e geração dos gráficos

## Saídas

Os binários e gráficos ficam em:

- `/workspace/work/ns-3-dev/`

Gráficos ficam em `plots`.

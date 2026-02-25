#!/usr/bin/env python3
"""Parser para arquivos binários MIMO do BinMIMO."""
import struct
import math
import os
import argparse


def parse_srs(filename):
    print(f"=== {filename} ===")
    records = []
    with open(filename, 'rb') as f:
        magic = f.read(8).decode('ascii', errors='ignore')
        version, header_size, sim_start = struct.unpack('<HHQ', f.read(12))
        print(f"Magic: {magic}, Version: {version}, HeaderSize: {header_size}, SimStart: {sim_start} ns")

        count = 0
        omitted_message_printed = False
        while True:
            rec = f.read(21)
            if len(rec) < 21:
                break
            time_ns, cell_id, rnti, metric_type = struct.unpack('<QHHB', rec[:13])
            metric_value, = struct.unpack('<d', rec[13:21])
            metric_name = 'SINR' if metric_type == 0 else 'SNR'
            metric_db = 10.0 * math.log10(metric_value) if metric_value > 0 else float('-inf')
            records.append({
                'time_ns': time_ns,
                'cell_id': cell_id,
                'rnti': rnti,
                'metric_type': metric_type,
                'metric_name': metric_name,
                'value_linear': metric_value,
                'value_db': metric_db,
            })
            count += 1
            if count <= 5:
                print(f"  Record {count}: t={time_ns} ns, cell={cell_id}, rnti={rnti}, type={metric_name}, value_linear={metric_value:.2f}, value_dB={metric_db:.2f}")
        print(f"Total SRS records: {count}\\n")
    return records


def parse_mimo(filename):
    print(f"=== {filename} ===")
    cqi_records = []
    dci_records = []
    with open(filename, 'rb') as f:
        magic = f.read(8).decode('ascii', errors='ignore')
        version, header_size, sim_start = struct.unpack('<HHQ', f.read(12))
        print(f"Magic: {magic}, Version: {version}, HeaderSize: {header_size}, SimStart: {sim_start} ns")

        count_cqi = 0
        count_dci = 0
        while True:
            time_rec = f.read(9)
            if len(time_rec) < 9:
                break
            time_ns, rec_type = struct.unpack('<QB', time_rec)

            if rec_type == 1:  # CQI feedback
                data = f.read(5)
                if len(data) < 5:
                    break
                rnti, cqi, mcs, ri = struct.unpack('<HBBB', data)
                cqi_records.append({
                    'time_ns': time_ns,
                    'rnti': rnti,
                    'cqi': cqi,
                    'mcs': mcs,
                    'ri': ri,
                })
                count_cqi += 1
                if count_cqi <= 3:
                    print(f"  CQI feedback: t={time_ns} ns, rnti={rnti}, CQI={cqi}, MCS={mcs}, RI={ri}")
            elif rec_type == 2:  # DL DCI
                data = f.read(26)
                if len(data) < 26:
                    break
                frame, subframe, slot, node_id, cell_id, rnti, bwp_id, harq_id = struct.unpack('<IBBHHHBB', data[:14])
                k1_delay, = struct.unpack('<I', data[14:18])
                rank, mcs = struct.unpack('<BB', data[18:20])
                tb_size, = struct.unpack('<I', data[20:24])
                ndi, rv = struct.unpack('<BB', data[24:26])
                dci_records.append({
                    'time_ns': time_ns,
                    'frame': frame,
                    'subframe': subframe,
                    'slot': slot,
                    'node_id': node_id,
                    'cell_id': cell_id,
                    'rnti': rnti,
                    'bwp_id': bwp_id,
                    'harq_id': harq_id,
                    'k1_delay': k1_delay,
                    'rank': rank,
                    'mcs': mcs,
                    'tb_size': tb_size,
                    'ndi': ndi,
                    'rv': rv,
                })
                count_dci += 1
                if count_dci <= 3:
                    print(f"  DCI: t={time_ns} ns, frame={frame}, slot={slot}, rnti={rnti}, rank={rank}, MCS={mcs}, TBS={tb_size}, NDI={ndi}")
            else:
                print(f"  Aviso: tipo de registro MIMO desconhecido ({rec_type}) em t={time_ns} ns")
                break
        print(f"Total CQI feedback records: {count_cqi}")
        print(f"Total DL DCI records: {count_dci}\\n")
    return cqi_records, dci_records


def parse_channel(filename):
    print(f"=== {filename} ===")
    channel_records = []
    with open(filename, 'rb') as f:
        magic = f.read(8).decode('ascii', errors='ignore')
        version, header_size, sim_start = struct.unpack('<HHQ', f.read(12))
        print(f"Magic: {magic}, Version: {version}, HeaderSize: {header_size}, SimStart: {sim_start} ns")

        count = 0
        omitted_message_printed = False
        while True:
            rec_header = f.read(40)
            if len(rec_header) < 40:
                break
            sim_time, gen_time, cell_id, rnti, node_tx, node_rx, u_size, s_size, n_size = struct.unpack('<QQHHIIIII', rec_header)
            num_complex = u_size * s_size * n_size
            channel_data = f.read(num_complex * 16)
            if len(channel_data) < num_complex * 16:
                break

            coeffs = []
            for i in range(0, len(channel_data), 16):
                re, im = struct.unpack('<dd', channel_data[i:i + 16])
                coeffs.append(complex(re, im))

            channel_records.append({
                'sim_time_ns': sim_time,
                'gen_time_ns': gen_time,
                'cell_id': cell_id,
                'rnti': rnti,
                'node_tx': node_tx,
                'node_rx': node_rx,
                'u_size': u_size,
                's_size': s_size,
                'n_size': n_size,
                'coeffs': coeffs,
            })

            count += 1
            if count <= 10:
                print(f"  Channel record {count}: sim_time={sim_time} ns, cell={cell_id}, rnti={rnti}, H[{u_size}, {s_size}, {n_size}]")
            elif not omitted_message_printed:
                print("  ... (registros de canal intermediários omitidos) ...")
                omitted_message_printed = True
        print(f"Total channel records: {count}\\n")
    return channel_records


def generate_plots(srs_records, cqi_records, dci_records, channel_records, output_dir):
    try:
        import numpy as np
        import matplotlib.pyplot as plt
    except ImportError:
        print('Aviso: matplotlib/numpy não encontrados. Instale com: pip install matplotlib numpy')
        return

    os.makedirs(output_dir, exist_ok=True)

    all_time_ns = []
    all_time_ns.extend([r['time_ns'] for r in srs_records])
    all_time_ns.extend([r['time_ns'] for r in cqi_records])
    all_time_ns.extend([r['time_ns'] for r in dci_records])
    all_time_ns.extend([r['sim_time_ns'] for r in channel_records])
    sim_end_ms = max(all_time_ns) / 1e6 if all_time_ns else 0.0

    if srs_records:
        fig, ax = plt.subplots(figsize=(10, 4))
        sinr = [r for r in srs_records if r['metric_type'] == 0]
        snr = [r for r in srs_records if r['metric_type'] == 1]
        if sinr:
            ax.plot([r['time_ns'] / 1e6 for r in sinr], [r['value_db'] for r in sinr], marker='o', label='SRS SINR (dB)')
        if snr:
            ax.plot([r['time_ns'] / 1e6 for r in snr], [r['value_db'] for r in snr], marker='x', label='SRS SNR (dB)')
        ax.set_title('SRS SINR/SNR ao Longo do Tempo')
        ax.set_xlabel('Tempo (ms)')
        ax.set_ylabel('Valor (dB)')
        ax.set_xlim(0.0, sim_end_ms)
        ax.grid(True, alpha=0.3)
        ax.legend()
        fig.tight_layout()
        fig.savefig(os.path.join(output_dir, 'srs_sinr_snr.png'), dpi=160)
        plt.close(fig)

    if cqi_records or dci_records:
        fig, axes = plt.subplots(2, 1, figsize=(10, 7), sharex=True)

        if cqi_records:
            tc = [r['time_ns'] / 1e6 for r in cqi_records]
            axes[0].plot(tc, [r['cqi'] for r in cqi_records], label='CQI', linewidth=1)
            axes[0].plot(tc, [r['mcs'] for r in cqi_records], label='MCS (feedback)', linewidth=1)
            axes[0].plot(tc, [r['ri'] for r in cqi_records], label='RI', linewidth=1)
        axes[0].set_title('Feedback MIMO (CQI/MCS/RI)')
        axes[0].set_ylabel('Índice')
        axes[0].set_xlim(0.0, sim_end_ms)
        axes[0].grid(True, alpha=0.3)
        axes[0].legend()

        if dci_records:
            td = [r['time_ns'] / 1e6 for r in dci_records]
            axes[1].plot(td, [r['mcs'] for r in dci_records], label='MCS (DCI)', marker='o', markersize=2)
            axes[1].plot(td, [r['rank'] for r in dci_records], label='Rank (DCI)', marker='x', markersize=2)
            axes_tbs = axes[1].twinx()
            axes_tbs.plot(td, [r['tb_size'] for r in dci_records], color='tab:orange', alpha=0.6, label='TB Size')
            axes_tbs.set_ylabel('TB Size (bytes)')
            lines1, labels1 = axes[1].get_legend_handles_labels()
            lines2, labels2 = axes_tbs.get_legend_handles_labels()
            axes[1].legend(lines1 + lines2, labels1 + labels2, loc='upper right')
        axes[1].set_title('Parâmetros de Transmissão no DCI')
        axes[1].set_xlabel('Tempo (ms)')
        axes[1].set_ylabel('Índice')
        axes[1].set_xlim(0.0, sim_end_ms)
        axes[1].grid(True, alpha=0.3)

        fig.tight_layout()
        fig.savefig(os.path.join(output_dir, 'mimo_feedback_dci.png'), dpi=160)
        plt.close(fig)

    if channel_records:
        selected_records = [channel_records[0]]
        if len(channel_records) > 1:
            selected_records.append(channel_records[-1])

        for idx, rec in enumerate(selected_records, start=1):
            h = np.array(rec['coeffs'], dtype=np.complex128).reshape(rec['u_size'], rec['s_size'], rec['n_size'])
            mag = np.abs(h).mean(axis=0)  # média sobre u
            mag_db = 20.0 * np.log10(np.maximum(mag, 1e-15))

            fig, ax = plt.subplots(figsize=(9, 4))
            im = ax.imshow(mag_db, aspect='auto', origin='lower', cmap='viridis')
            ax.set_title(f"|H| dB (registro {idx}, t={rec['sim_time_ns'] / 1e6:.2f} ms)")
            ax.set_xlabel('Subportadora (n)')
            ax.set_ylabel('Antena TX (s)')
            cbar = fig.colorbar(im, ax=ax)
            cbar.set_label('|H| (dB)')
            fig.tight_layout()
            fig.savefig(os.path.join(output_dir, f'channel_heatmap_{idx}.png'), dpi=160)
            plt.close(fig)

    print(f'Gráficos salvos em: {output_dir}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='Parser de telemetria binária do BinMIMO')
    parser.add_argument('--base',
                        default=None,
                        help='Diretório base onde estão os arquivos binários (default: <dir do script>/build/scratch)')
    args = parser.parse_args()

    script_dir = os.path.dirname(os.path.abspath(__file__))
    base = args.base if args.base else os.path.join(script_dir, 'build', 'scratch')
    plot_dir = os.path.join(base, 'plots')

    srs_records = parse_srs(os.path.join(base, 'binmimo-srs.bin'))
    cqi_records, dci_records = parse_mimo(os.path.join(base, 'binmimo-mimo.bin'))
    channel_records = parse_channel(os.path.join(base, 'binmimo-channel.bin'))

    generate_plots(srs_records, cqi_records, dci_records, channel_records, plot_dir)

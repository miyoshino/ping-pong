"""3構成の各1回の結果からCDFを描く。実行間のデータ結合は行わない。

使い方: python3 plot_cdf.py results/保存先
"""

from pathlib import Path
import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt

from summarize import read_samples, summarize


def main():
    directory = Path(sys.argv[1])
    configurations = [
        ("nb-macvlan", "NetBlocks + macvlan"),
        ("udp-calico", "UDP + Calico"),
        ("udp-macvlan", "UDP + macvlan"),
    ]

    # 各ファイルは、1回の実行で得た10,000件。並べ替えだけを行う。
    results = {}
    payload_bytes = None
    for name, label in configurations:
        path = directory / f"{name}.txt"
        # 先頭行は "Payload: 64 bytes, warmup: 10, samples: 10000" の形式。
        current_bytes = int(path.read_text().splitlines()[0].split()[1])
        if payload_bytes is None:
            payload_bytes = current_bytes
        assert current_bytes == payload_bytes, "Payload sizes must match"
        samples = read_samples(path)
        assert len(samples) == 10000, f"{name}: expected 10000 samples"
        results[label] = sorted(samples)

    summary_lines = ["configuration,count,min_us,mean_us,p50_us,p95_us,max_us"]
    for label, samples in results.items():
        values = summarize(samples)
        summary_lines.append(
            f"{label},{len(samples)}," + ",".join(f"{value:.3f}" for value in values)
        )
    (directory / "cdf-summary.csv").write_text("\n".join(summary_lines) + "\n")

    # 1ファイルに1図。通常の目盛りと対数目盛りを別ファイルにする。
    for scale in ["linear", "log"]:
        figure, axis = plt.subplots(figsize=(8, 5), constrained_layout=True)
        for label, samples in results.items():
            # RTTがx以下だった割合を、速い順に1/N, 2/N, ... と積み上げる。
            cumulative = [0.0] + [(i + 1) / len(samples) for i in range(len(samples))]
            axis.step([samples[0]] + samples, cumulative, where="post", label=label)

        axis.set_xlabel("RTT (us)")
        axis.set_ylabel("CDF")
        axis.set_title(f"RTT CDF: {payload_bytes} bytes, 10,000 round trips per configuration")
        axis.set_xscale(scale)
        axis.set_ylim(0, 1)
        if scale == "linear":
            axis.set_xlim(left=0)
        axis.grid(True, which="both", alpha=0.3)
        axis.legend()
        output_path = directory / f"cdf-{scale}.png"
        figure.savefig(output_path, dpi=180)
        plt.close(figure)
        print(f"保存先: {output_path}")


if __name__ == "__main__":
    main()

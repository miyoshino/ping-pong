"""計測順とRTTの関係を描き、結果ディレクトリにPNGを保存する。

使い方: python3 plot.py results/実験ディレクトリ
一覧図も保存: 上のコマンドの末尾に --overview を付ける。
必要なライブラリ: matplotlib
"""

from pathlib import Path
import sys

import matplotlib

# GUIのない環境でも、画像ファイルを作れるようにする。
matplotlib.use("Agg")
import matplotlib.pyplot as plt

from summarize import read_samples


def read_runs(directory):
    """サイズごとに、各実行のRTTをまとめる。"""
    runs_by_size = {}
    for path in directory.glob("size-*-run-*.txt"):
        parts = path.stem.split("-")
        size_bytes = int(parts[1])
        run_number = int(parts[3])
        runs_by_size.setdefault(size_bytes, []).append(
            (run_number, read_samples(path))
        )
    return runs_by_size


def draw_rtt(axis, size_bytes, runs, scale):
    """1つの図に、同じサイズの各実行を重ねて描く。"""
    for run_number, samples in sorted(runs):
        sample_numbers = range(1, len(samples) + 1)
        axis.plot(sample_numbers, samples, marker=".",
                  linewidth=0.8, label=f"Run {run_number}")

    axis.set_title(f"{size_bytes} bytes ({scale} scale)")
    axis.set_xlabel("Sample number (after warmup)")
    axis.set_ylabel("RTT (us)")
    axis.set_yscale(scale)
    if scale == "linear":
        axis.set_ylim(bottom=0)
    axis.grid(True, which="both", alpha=0.3)
    axis.legend(fontsize=8)


def save_individual_plots(directory, runs_by_size):
    """標準の出力。サイズ・目盛りごとに1ファイルを保存する。"""
    for size_bytes, runs in sorted(runs_by_size.items()):
        for scale in ["linear", "log"]:
            figure, axis = plt.subplots(figsize=(7, 4), constrained_layout=True)
            draw_rtt(axis, size_bytes, runs, scale)
            output_path = directory / f"rtt-{size_bytes}-{scale}.png"
            figure.savefig(output_path, dpi=160)
            plt.close(figure)
            print(f"保存先: {output_path}")


def save_overview(directory, runs_by_size):
    """従来の一覧図。全サイズと両方の目盛りを1ファイルに保存する。"""

    # 左は通常の目盛り、右は対数目盛り。同じデータを両方に描く。
    # 対数目盛りでは、普段の数µsと大きな遅延を一緒に確認できる。
    figure, axes = plt.subplots(
        len(runs_by_size), 2,
        figsize=(12, 3 * len(runs_by_size)),
        squeeze=False,
        constrained_layout=True,
    )

    for row, size_bytes in enumerate(sorted(runs_by_size)):
        for column, scale in enumerate(["linear", "log"]):
            draw_rtt(axes[row, column], size_bytes, runs_by_size[size_bytes], scale)

    output_path = directory / "rtt.png"
    figure.savefig(output_path, dpi=160)
    plt.close(figure)
    print(f"保存先: {output_path}")


def main():
    directory = Path(sys.argv[1])
    runs_by_size = read_runs(directory)
    save_individual_plots(directory, runs_by_size)
    if "--overview" in sys.argv[2:]:
        save_overview(directory, runs_by_size)


if __name__ == "__main__":
    main()

"""senderの結果をファイルごとに集計する。時間の単位はすべてµs。

使い方: python3 summarize.py results/実験ディレクトリ
"""

import math
from pathlib import Path
import statistics
import sys


def read_samples(path):
    """sample行だけを読み、RTTの数値をリストにする。"""
    samples = []
    for line in path.read_text().splitlines():
        if line.startswith("sample="):
            # 例: sample=1, RTT = 4.680 us
            _, rtt_text = line.split("RTT =", 1)
            rtt_us = float(rtt_text.removesuffix("us").strip())
            samples.append(rtt_us)

    return samples


def summarize(samples):
    """平均・中央値・p95・最小・最大を計算する。"""
    sorted_samples = sorted(samples)

    # p95は、件数の95%を切り上げた順位の値（nearest rank）。
    # 100件なら速い順に95番目。リストの添字は0からなので1を引く。
    p95_index = math.ceil(len(samples) * 0.95) - 1
    return (
        sorted_samples[0],
        statistics.mean(samples),
        statistics.median(samples),
        sorted_samples[p95_index],
        sorted_samples[-1],
    )


def main():
    directory = Path(sys.argv[1])

    # ファイル名からサイズと実行番号を取り出し、数値の順に並べる。
    runs = []
    for path in directory.glob("size-*-run-*.txt"):
        # 例: size-64-run-1.txt → ["size", "64", "run", "1"]
        parts = path.stem.split("-")
        runs.append((int(parts[1]), int(parts[3]), path))

    print("時間の単位: us（マイクロ秒）")
    print(f"{'size':>6} {'run':>4} {'count':>6} {'min':>10} {'mean':>10} "
          f"{'p50':>10} {'p95':>10} {'max':>10}")
    for size_bytes, run_number, path in sorted(runs):
        samples = read_samples(path)
        min_us, mean_us, p50_us, p95_us, max_us = summarize(samples)
        print(f"{size_bytes:6d} {run_number:4d} {len(samples):6d} "
              f"{min_us:10.3f} {mean_us:10.3f} {p50_us:10.3f} "
              f"{p95_us:10.3f} {max_us:10.3f}")


if __name__ == "__main__":
    main()

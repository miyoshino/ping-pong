#!/usr/bin/env bash
# NetBlocks のプロトコルを schedule ごとに生成し、nb_app をビルドする。
# PLDI アーティファクトの build-all.sh と同じ流れ。
#
#   1. BuildIt をビルド
#   2. NetBlocks 本体（libnet_blocks.a）をビルド
#   3. schedule ごとに: 生成器をコンパイル → 実行してCコードを生成 → nb_app をビルド
#
# 出力先（Git対象外）:
#   build/buildit/                     BuildIt のライブラリ
#   build/net-blocks/                  NetBlocks 本体のライブラリ
#   build/schedules/<名前>/gen               生成器
#                         /nb_simple.c       生成されたプロトコル
#                         /gen_headers.h
#                         /metadata.h        nb_app 用の定数
#                         /proto.txt         ヘッダの並び
#                         /sender, receiver  nb_app（-static 付きは静的リンク版）
#
# 使い方: bash build-all.sh             （全 schedule）
#         bash build-all.sh udp-oe      （指定したものだけ）
set -euo pipefail

# このスクリプトの場所から、リポジトリのルートへ移動する。
cd "$(dirname "$0")"
root=$PWD
jobs=${JOBS:-$(nproc)}

# 1. BuildIt
make -C net-blocks/buildit -j"$jobs" \
    BUILD_DIR="$root/build/buildit" "$root/build/buildit/libbuildit.a"

# 2. NetBlocks 本体。生成物を submodule の中に作らないよう、出力先を build/ に向ける。
make -C net-blocks -j"$jobs" \
    BUILD_DIR="$root/build/net-blocks" \
    SCRATCH_DIR="$root/build/net-blocks/scratch" \
    BUILDIT_LIBRARY_PATH="$root/build/buildit" \
    "$root/build/net-blocks/libnet_blocks.a"

# 3. schedule ごとの生成とビルド
compile_schedule() {
    local name=$1
    local out=build/schedules/$name
    echo "Building schedule $name"
    mkdir -p "$out"

    # 生成器（C++）: schedule の設定を NetBlocks・BuildIt と一緒にコンパイルする。
    c++ -std=c++11 -O3 -o "$out/gen" "schedules/$name.cpp" \
        -I net-blocks/include -I net-blocks/buildit/include \
        build/net-blocks/libnet_blocks.a build/buildit/libbuildit.a -ldl

    # 生成器を実行して、プロトコルのCコードを書き出す。
    "$out/gen" "$out/gen_headers.h" "$out/nb_simple.c" "$out/metadata.h" > "$out/proto.txt"

    # 生成したプロトコルを nb_app にリンクする。
    make -s -C nb_app SCHEDULE="$name" all static
}

if [[ $# -gt 0 ]]; then
    schedules=("$@")
else
    schedules=(udp-like udp-oe inorder reliable signalling checksumming shrunk)
fi
for name in "${schedules[@]}"; do
    compile_schedule "$name"
done
echo "完了: build/schedules/"

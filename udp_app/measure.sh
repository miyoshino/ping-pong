#!/usr/bin/env bash
# receiverを起動した状態で実行する。既存の集計・描画と同じファイル名を使う。
set -euo pipefail
cd "$(dirname "$0")/.."
source microk8s-command.sh

output_dir=${1:-results/udp-$(date +%Y%m%d-%H%M%S)}
sender_pod=${SENDER_POD:-sender}
receiver_pod=${RECEIVER_POD:-receiver}
interface=${INTERFACE:-eth0}
mkdir -p "$(dirname "$output_dir")"
mkdir "$output_dir"
# net1を選ぶとmacvlanのIP、eth0を選ぶとCalicoのIPが宛先になる。
receiver_ip=$(microk8s_command kubectl -n ping-pong exec "$receiver_pod" -- \
  ip -o -4 addr show dev "$interface" | awk '{print $4}' | cut -d/ -f1)

# 後で実験条件を確認できるよう、Pod情報と使用したコードを記録する。
microk8s_command kubectl -n ping-pong get pods -o json > "$output_dir/pods.json"
microk8s_command kubectl -n ping-pong exec "$sender_pod" -- ps -ef > "$output_dir/sender-processes.txt"
microk8s_command kubectl -n ping-pong exec "$receiver_pod" -- ps -ef > "$output_dir/receiver-processes.txt"
for pod in "$sender_pod" "$receiver_pod"; do
  microk8s_command kubectl -n ping-pong exec "$pod" -- ip -4 addr > "$output_dir/$pod-addresses.txt"
  microk8s_command kubectl -n ping-pong exec "$pod" -- ip -4 route > "$output_dir/$pod-routes.txt"
done
microk8s_command kubectl -n ping-pong exec "$sender_pod" -- \
  ip route get "$receiver_ip" > "$output_dir/selected-route.txt"
printf 'transport=UDP\nport=8080\ninterface=%s\nreceiver_ip=%s\nwarmup=10\nsamples=10000\nrepeats=5\nreceive=blocking\n' \
  "$interface" "$receiver_ip" > "$output_dir/conditions.txt"
uname -a >> "$output_dir/conditions.txt"
sha256sum udp_app/*.[ch] build/udp_app/*-static > "$output_dir/hashes.txt"

for run in 1 2 3 4 5; do
  for size in 64 256 512; do
    microk8s_command kubectl -n ping-pong exec "$sender_pod" -- \
      /tmp/udp-sender "$receiver_ip" "$size" \
      > "$output_dir/size-${size}-run-${run}.txt"
  done
done

python3 summarize.py "$output_dir" | tee "$output_dir/summary.txt"
echo "保存先: $output_dir"

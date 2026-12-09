#!/usr/bin/env bash
# measure-cdf.sh と同じ条件で、UDP側だけ --polling（MSG_DONTWAIT で回し続ける）にして測る。
# NetBlocksとUDPの受信の待ち方をそろえて比べるためのもの。事前にビルドしておく。
set -euo pipefail
cd "$(dirname "$0")"
source microk8s-command.sh

output_dir=${1:-results/cdf-10000-64-polling-$(date +%Y%m%d-%H%M%S)}
message_bytes=${2:-64}
mkdir -p "$(dirname "$output_dir")"
mkdir "$output_dir"

kube() { microk8s_command kubectl -n ping-pong "$@"; }

calico_ip=$(kube get pod udp-receiver -o jsonpath='{.status.podIP}')
macvlan_ip=$(kube exec udp-receiver -- ip -o -4 addr show dev net1 | awk '{print $4}' | cut -d/ -f1)
kube get pods -o json > "$output_dir/pods.json"
for pod in udp-sender udp-receiver; do
  kube exec "$pod" -- ip -4 addr > "$output_dir/$pod-addresses.txt"
  kube exec "$pod" -- ip -4 route > "$output_dir/$pod-routes.txt"
  kube exec "$pod" -- ps -ef > "$output_dir/$pod-processes.txt"
done
kube exec udp-sender -- ip route get "$calico_ip" > "$output_dir/calico-route.txt"
kube exec udp-sender -- ip route get "$macvlan_ip" > "$output_dir/macvlan-route.txt"
printf 'payload_bytes=%s\nwarmup=10\nsamples=10000\nruns_per_configuration=1\norder=nb-macvlan,udp-calico,udp-macvlan\nnb_receive=polling\nudp_receive=polling\n' \
  "$message_bytes" > "$output_dir/conditions.txt"
uname -a >> "$output_dir/conditions.txt"
sha256sum {nb_app,udp_app}/*.[ch] \
  build/schedules/udp-oe/*-static build/udp_app/*-static > "$output_dir/hashes.txt"

kube cp build/schedules/udp-oe/sender-static udp-sender:/tmp/cdf-nb-sender
kube cp build/schedules/udp-oe/receiver-static udp-receiver:/tmp/cdf-nb-receiver
kube cp build/udp_app/sender-static udp-sender:/tmp/cdf-udp-sender
kube cp build/udp_app/receiver-static udp-receiver:/tmp/cdf-udp-receiver

# 今回起動したreceiverだけを停止する。失敗した場合もEXIT時に実行する。
stop_receiver() {
  kube exec udp-receiver -- sh -c 'if test -f /tmp/cdf-receiver.pid; then kill "$(cat /tmp/cdf-receiver.pid)" 2>/dev/null || true; rm /tmp/cdf-receiver.pid; fi'
}
trap stop_receiver EXIT

start_receiver() {
  kube exec udp-receiver -- sh -c 'nohup "$@" >/tmp/cdf-receiver.log 2>&1 </dev/null & echo $! > /tmp/cdf-receiver.pid' sh "$@"
  sleep 0.2
}

start_receiver /tmp/cdf-nb-receiver net1
kube exec udp-sender -- /tmp/cdf-nb-sender net1 "$message_bytes" > "$output_dir/nb-macvlan.txt"
stop_receiver

start_receiver /tmp/cdf-udp-receiver --polling
kube exec udp-sender -- /tmp/cdf-udp-sender "$calico_ip" "$message_bytes" --polling > "$output_dir/udp-calico.txt"
kube exec udp-sender -- /tmp/cdf-udp-sender "$macvlan_ip" "$message_bytes" --polling > "$output_dir/udp-macvlan.txt"
stop_receiver
trap - EXIT

echo "保存先: $output_dir"
echo "CDF作成: python3 plot_cdf.py $output_dir"

#!/usr/bin/env bash
# 2台のノードに sender と receiver を分けて置くための YAML を作る。
# deploy/ の元の YAML（1ノード用）は変えずに、ノード名と親 NIC だけ置き換えて build/deploy/ に書き出す。
#
# 使い方:
#   bash deploy/make-multinode.sh 送り側のノード 受け側のノード 親NIC
#   例: bash deploy/make-multinode.sh k8s-control k8s-worker-01 enp1s0f1np1
#
# 親 NIC は両方のノードで同じ名前である必要がある（macvlan の NAD は1つを両ノードで共有するため）。
set -euo pipefail
cd "$(dirname "$0")/.."

if [[ $# -ne 3 ]]; then
  echo "usage: $0 SENDER_NODE RECEIVER_NODE PARENT_NIC" >&2
  exit 1
fi
sender_node=$1
receiver_node=$2
nic=$3

out=build/deploy
mkdir -p "$out"

# NAD：親 NIC の名前だけ置き換える（"master": "eth0" → "master": "<NIC>"）
for f in networks.yaml udp-networks.yaml; do
  sed "s/\"master\": \"eth0\"/\"master\": \"$nic\"/" "deploy/$f" > "$out/$f"
done

# Pod：sender 系は送り側のノード、receiver 系は受け側のノードに置く。
# 元の YAML では両方 kobaslaptop なので、Pod の名前を見て置き換え先を決める。
for f in pods.yaml udp-pods.yaml; do
  awk -v s="$sender_node" -v r="$receiver_node" '
    /^  name: /            { node = ($2 ~ /receiver/) ? r : s }   # いまどの Pod の定義の中か
    /kubernetes.io\/hostname:/ { sub(/kobaslaptop/, node) }
    { print }
  ' "deploy/$f" > "$out/$f"
done

cp deploy/namespace.yaml "$out/"
echo "wrote $out/ (sender: $sender_node, receiver: $receiver_node, NIC: $nic)"
grep -n "hostname:\|\"master\"" "$out"/*.yaml

# UDP版のRTT計測

`nb_app`と同じく、準備運転10回・計測10,000回を1件ずつ送受信します。
OSのUDPソケットを使い、receiverは8080番で受け取ったデータを返信します。
senderは1秒の受信タイムアウトを持ち、サイズと内容が一致する返信だけを計測します。

## ビルドと実行

リポジトリのルートで実行します。既存の `ping-pong` NamespaceのPodを使います。
NetBlocksの生成コードやMAC設定は不要です。

```bash
make -C udp_app static
microk8s kubectl -n ping-pong cp \
  build/udp_app/receiver-static receiver:/tmp/udp-receiver
microk8s kubectl -n ping-pong cp \
  build/udp_app/sender-static sender:/tmp/udp-sender
```

端末1でreceiverを起動します。終了するときはCtrl+Cです。

```bash
microk8s kubectl -n ping-pong exec -it receiver -- /tmp/udp-receiver
```

端末2でreceiverの現在のIPを取得して送ります。サイズは1〜512バイト、省略時64バイトです。
アプリではインターフェースを指定せず、宛先IPに応じたPodの経路を使います。

```bash
receiver_ip=$(microk8s kubectl -n ping-pong get pod receiver -o jsonpath='{.status.podIP}')
microk8s kubectl -n ping-pong exec sender -- /tmp/udp-sender "$receiver_ip" 64
```

## まとめて計測

receiverを起動したまま、ホストで実行します。新しい保存先を指定してください。
以前のNetBlocks receiverやtcpdumpは停止しておきます。

```bash
mkdir -p results/ping-pong
bash udp_app/measure.sh results/udp-test-1
python3 plot.py results/udp-test-1
```

64・256・512バイトを各5回計測します。結果の形式は `nb_app` と同じで、
既存の `summarize.py` と `plot.py` が使えます。
Pod情報・実験条件・コードとバイナリのハッシュも結果ディレクトリに保存します。

通信を見る場合は別端末で次を実行します。計測するときはキャプチャを停止してください。

```bash
microk8s kubectl -n ping-pong exec -it receiver -- \
  tcpdump -p -i eth0 -e -nn 'udp port 8080'
```

NetBlocks版はmacvlan＋Raw Socket＋ポーリング受信、今回のUDP版はCalico＋UDP＋ブロッキング受信です。
経路と受信方式が違うため、RTTの差をプロトコルだけの効果とは解釈しません。
WSL上の予備測定として残し、次はmuBenchのNetBlocks対応へ進みます。

## 今回の結果（2026-11-13）

同じノードのPod IP間（Calico eth0）、WSL上で3サイズ×5回を実行しました。
全15回が完了し、計1,500件の計測と150件の準備運転で返信を確認しました。

| データサイズ | 各実行の中央値の範囲 | 各実行の平均値の範囲 |
|---|---:|---:|
| 64バイト | 33.102〜141.104 µs | 36.571〜404.657 µs |
| 256バイト | 96.030〜139.212 µs | 133.136〜225.348 µs |
| 512バイト | 16.674〜151.526 µs | 23.180〜425.419 µs |

数値は大きく変動しており、サイズによる性能差は断定しません。
生データ・条件・集計・グラフは `results/udp-calico-clean-20261113/` にあります。
最初の `udp-calico-20261113/` は以前のNetBlocks receiverとtcpdumpが残った状態での記録です。
取り直し後はこれらを停止し、最終記録には `clean` の付いたディレクトリを使います。
計測後はUDP receiverも停止しました。再計測するときは起動し直してください。

## UDPをmacvlanとCalicoで比較する

同じUDPアプリを、同じ2 Podの `eth0` と `net1` で比較します。
専用の `udp-sender` / `udp-receiver` を作るため、既存のsender / receiverは変更しません。
`net1` には `192.0.2.1/30` と `192.0.2.2/30` を割り当てます。
この固定IP設定は、指定した同一ノード上の2 Pod用です。

```bash
microk8s kubectl apply -f deploy/udp-networks.yaml
microk8s kubectl apply -f deploy/udp-pods.yaml
microk8s kubectl -n ping-pong wait --for=condition=Ready \
  pod/udp-sender pod/udp-receiver --timeout=120s

make -C udp_app static
microk8s kubectl -n ping-pong cp \
  build/udp_app/sender-static udp-sender:/tmp/udp-sender
microk8s kubectl -n ping-pong cp \
  build/udp_app/receiver-static udp-receiver:/tmp/udp-receiver
```

端末1でreceiverを起動します。

```bash
microk8s kubectl -n ping-pong exec -it udp-receiver -- /tmp/udp-receiver
```

端末2で計測します。`INTERFACE` はアプリのbind設定ではなく、宛先IPの選択に使います。
選ばれた経路は各結果の `selected-route.txt` に保存します。

```bash
SENDER_POD=udp-sender RECEIVER_POD=udp-receiver INTERFACE=eth0 \
  bash udp_app/measure.sh results/udp-calico-new
SENDER_POD=udp-sender RECEIVER_POD=udp-receiver INTERFACE=net1 \
  bash udp_app/measure.sh results/udp-macvlan-new
```

同じバイナリ・ブロッキング受信・計測回数で、IPの転送経路を変えた比較になります。
NetBlocks＋macvlanとの比較では、受信方式などの差が引き続き残ります。

### 同じ2 Podでの比較結果（2026-11-13）

両経路とも3サイズ×5回、計1,500件ずつの計測が完了しました。
下表は各実行の中央値を、さらに5回分で中央値にした値です。

| データサイズ | UDP＋Calico | UDP＋macvlan |
|---|---:|---:|
| 64バイト | 101.136 µs | 107.861 µs |
| 256バイト | 135.428 µs | 110.750 µs |
| 512バイト | 142.442 µs | 119.971 µs |

今回のUDPではmacvlanが一貫して大幅に速いという結果にはなりませんでした。
Calico→macvlanの順で計測しており、WSLの時間的な変動も含みます。
NetBlocksとのRTT差を、経路の違いだけで説明する根拠にはなりません。
ブロッキング受信とポーリング受信の違いなどは、別の要因として残っています。

結果・条件・選択経路・グラフの保存先：

- `results/udp-paired-calico-20261113/`
- `results/udp-paired-macvlan-20261113/`

`selected-route.txt` でCalicoは `eth0`、macvlanは `net1` を通ることを確認済みです。
同じコード・バイナリで計測し、キャプチャは動かしていません。
計測後はUDP receiverを停止し、比較用Podは手動確認のため残しています。

比較用Podを片付ける場合は、次を実行します。

```bash
microk8s kubectl delete -f deploy/udp-pods.yaml
microk8s kubectl delete -f deploy/udp-networks.yaml
```

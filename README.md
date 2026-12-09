# Kubernetesでsender / receiverを試す

## 今後の計測

- TCP・HTTPS・gRPCのping-pongを追加し、NetBlocks・UDPの結果と比較する。
- データサイズ・準備運転回数・計測回数・Pod配置をそろえ、RTTのCDFを記録する。
- 接続の再利用、HTTPSのTLSハンドシェイクを計測に含めるか、gRPCでTLSを使うかを明記する。

UDPソケットによる比較用アプリと実行手順は [udp_app/README.md](udp_app/README.md) にあります。

NetBlocksの独自Ethernetフレーム（EtherType `0x88b5`）を送り、receiverがそのまま返信します。
senderは準備運転10回の後、10,000回のRTTと最小・平均・最大値を表示します。
送信サイズは1〜512バイト、省略時は64バイト。返信が1秒以内に来なければ終了します。

- [sender.c](nb_app/sender.c) / [receiver.c](nb_app/receiver.c)：送受信と計測。
- [routing.c](nb_app/routing.c)：IPv4形式のIDを48ビットのMACに変換。
- [linux_runtime.c](nb_app/linux_runtime.c)：NetBlocksとRaw Socketの接続部分。

## フォルダ構成

```text
ping-pong/
├── net-blocks/        submodule：NetBlocks 本体（変更しない）
├── schedules/         プロトコルの注文書（PLDIアーティファクトと同じ7種類）＋共通部品 common.h
├── build-all.sh       全 schedule を生成し、nb_app をビルドする
├── nb_app/            NetBlocks版 sender / receiver
├── udp_app/           比較用のUDP版 sender / receiver
├── build/             ビルド結果（Git対象外）
│   ├── buildit/, net-blocks/   ライブラリ
│   ├── schedules/<名前>/       生成コードと nb_app の sender / receiver
│   └── udp_app/                udp_app の sender / receiver
├── deploy/            Kubernetesのマニフェスト（Multus・macvlan・Pod）
├── measure*.sh        計測スクリプト
├── results/           計測結果（Git対象外）
├── summarize.py, plot*.py   計測結果の集計・グラフ
└── microk8s-command.sh      計測スクリプトから使う補助関数
```

## schedule（プロトコルの種類）

[PLDIアーティファクト](https://github.com/BuildIt-lang/net-blocks-pldi24-artifacts) の
`schedules/` と同じ7種類。macvlan で動かすための追加（EtherType 0x88b5、metadata.h）は
[schedules/common.h](schedules/common.h) にまとめ、各ファイルでは `[macvlan用]` と印を付けている。

| schedule | 内容 | ヘッダ | veth での往復 |
|---|---|---:|---|
| udp-oe | 最小構成。**nb_app の既定** | 22 B | 成功 |
| udp-like | IP・UDP互換の並び＋routing | 42 B | 成功 |
| inorder | 順序制御 | 26 B | 成功 |
| reliable | 順序制御＋再送 | 30 B | 成功 |
| signalling | 接続通知 | 26 B | 成功 |
| checksumming | パケット全体のチェックサム | 28 B | 成功 |
| shrunk | 欄を縮めたヘッダ | 6 B | **不可**（MAC欄がないため。ビルドのみ） |

「veth での往復」は 2026-11-26 に `unshare -rn` で作った veth ペア上で、64 B を1万回往復させた確認。
性能の測定ではない。

```bash
bash build-all.sh              # 全 schedule（初回は BuildIt のビルドで十数分かかる）
bash build-all.sh reliable     # 1つだけ
```

`build/schedules/<名前>/` に、生成器 `gen`、生成コード `nb_simple.c`・`gen_headers.h`、
ヘッダの並び `proto.txt`、nb_app の `sender`・`receiver`（`-static` 付きは静的リンク版）ができる。
nb_app だけを作り直すときは `make -C nb_app SCHEDULE=reliable all static`。

## 取得

```bash
git clone --recursive https://github.com/miyoshino/ping-pong.git
# clone 済みなら: git submodule update --init --recursive
```

## 1. 環境を準備する

MicroK8sとDockerが利用できるLinux環境で、以降のホスト側コマンドはリポジトリのルートから実行します。
この手順は同一ノード上の2つのPodを使います。

```bash
cd ping-pong                # このリポジトリのルート
microk8s status --wait-ready
microk8s enable community
microk8s enable multus
```

既にMultusを導入済みなら、再度有効化する必要はありません。
WSLでMultusに `not a shared mount` のエラーが出た場合だけ、次を適用します。

```bash
microk8s kubectl patch ds kube-multus-ds -n kube-system --type strategic \
  --patch-file deploy/multus-wsl-patch.yaml
```

YAMLの設定は次の3ファイルです。別マシンではノード名と親NICを変更してください。

| ファイル | 設定 |
|---|---|
| [namespace.yaml](deploy/namespace.yaml) | 学習用Namespace `ping-pong` |
| [networks.yaml](deploy/networks.yaml) | 親NIC `eth0` のmacvlan、固定MAC、IP割り当てなし |
| [pods.yaml](deploy/pods.yaml) | ノード `kobaslaptop` に配置、Raw Socket用の `NET_RAW` 権限 |

## 2. macvlan用のMACでビルドする

現在のソースは比較用Pod（`udp-sender` / `udp-receiver`）の `net1` 用MACになっています。
macvlanで計測するときは、[routing.c](nb_app/routing.c) の2行を次に戻します。

```c
static const unsigned char sender_mac[6] = {0x02, 0x00, 0x00, 0x21, 0x00, 0x00};
static const unsigned char receiver_mac[6] = {0x02, 0x00, 0x00, 0x22, 0x00, 0x00};
```

初回はプロトコルを生成し、シェル・ip・tcpdump入りのイメージを作ります。

```bash
bash build-all.sh udp-oe    # プロトコル生成と nb_app（静的リンク版も）のビルド

docker build -f Dockerfile.debug \
  -t ping-pong-app:learning-v1 build/schedules/udp-oe
mkdir -p results/microk8s
docker save -o results/microk8s/ping-pong-app.tar ping-pong-app:learning-v1
sudo microk8s ctr images import "$PWD/results/microk8s/ping-pong-app.tar"
```

## 3. ネットワークとPodを作る

```bash
microk8s kubectl apply -f deploy/namespace.yaml
microk8s kubectl apply -f deploy/networks.yaml
microk8s kubectl apply -f deploy/pods.yaml
microk8s kubectl -n ping-pong wait --for=condition=Ready \
  pod/sender pod/receiver --timeout=120s
microk8s kubectl -n ping-pong get pods -o wide
```

PodのIPを識別用IDに使う場合は、[network.h](nb_app/network.h) を実際の値に合わせます。
例：`10.1.251.136` は `0x0a01fb88u`。Pod再作成時はIPとMACを確認してください。
このIDはMACを検索するキーであり、IPヘッダーを生成する設定ではありません。

コードを変更したら、実行中のアプリをCtrl+Cで止め、再ビルドしてコピーします。

```bash
make -C nb_app static
microk8s kubectl -n ping-pong cp \
  build/schedules/udp-oe/receiver-static receiver:/tmp/receiver
microk8s kubectl -n ping-pong cp \
  build/schedules/udp-oe/sender-static sender:/tmp/sender
```

`/tmp` のファイルはPod再作成で消えます。以降はこのコピー先を実行します。
イメージ内の `/sender`・`/receiver` には、後からコピーした変更は反映されません。

## 4. Podに入って実行する

端末1でreceiverのPodに入り、起動します。Ctrl+Cまで返信を続けます。

```bash
microk8s kubectl -n ping-pong exec -it receiver -- bash
ip a show net1
/tmp/receiver net1
```

端末2でsenderのPodに入り、サイズを変えて実行します。

```bash
microk8s kubectl -n ping-pong exec -it sender -- bash
ip a show net1
/tmp/sender net1 64
/tmp/sender net1 256
/tmp/sender net1 512
```

```mermaid
flowchart LR
    S["sender Pod<br/>Raw Socket → net1<br/>02:00:00:21:00:00"] <-->|"同じホストのmacvlan bridge<br/>親NIC: eth0"| R["receiver Pod<br/>net1 → Raw Socket<br/>02:00:00:22:00:00"]
```

各Podは別netnsです。上の `net1` 経路はCalicoのIPルーティングを通りません。

## 5. パケットを見る・計測結果を保存する

ホストの別端末でキャプチャを起動し、その後senderを実行します。

```bash
microk8s kubectl -n ping-pong exec -it receiver -- \
  tcpdump -p -i net1 -e -nn -X 'ether proto 0x88b5'
```

Wiresharkで見る場合は、tcpdumpに `-w /tmp/ping-pong.pcap` を付けて保存し、
Ctrl+Cで停止後にホストへコピーして開きます。表示フィルターは `eth.type == 0x88b5` です。

```bash
mkdir -p results/ping-pong
microk8s kubectl -n ping-pong cp \
  receiver:/tmp/ping-pong.pcap results/ping-pong.pcap
wireshark results/ping-pong.pcap
```

計測時はキャプチャを止め、receiverを起動したままホストで実行します。

```bash
bash measure.sh
python3 summarize.py results/<保存先ディレクトリ>
# グラフ作成にはmatplotlibが必要。
python3 plot.py results/<保存先ディレクトリ>
```

64・256・512バイトを各5回計測します。グラフは1ファイルに1図を保存し、
`plot.py` に `--overview` を付けると一覧図も保存します。結果はGit管理対象外です。

## Calicoのeth0で確認したこと

通常のPod IP宛てのpingは成功しました。一方、独自フレームはsenderの `eth0` で観測され、
receiverの `eth0` では観測されず、senderはタイムアウトしました。正確な破棄地点は未確認です。

再現する場合は、両Podの `ip -br link` でMACを確認し、`routing.c` のMACを `eth0` の値に変更します。
再ビルド・コピー後、両アプリと両端のtcpdumpでインターフェースに `eth0` を指定します。

Calicoの通常経路はIPをルーティングするため、このIPヘッダーのない独自L2通信はそのままでは転送されません。
IP形式のIDへの変更だけではIP通信になりません。Calico上で通信させるなら、UDPなどへの対応が次の作業です。

## 後片付け

今回の学習用Pod・ネットワーク設定を削除する場合だけ実行します。

```bash
microk8s kubectl delete namespace ping-pong
```

## 3構成を各1回・10,000往復でCDFにする

比較用の `deploy/udp-networks.yaml` と `deploy/udp-pods.yaml` を適用し、
`udp-sender` / `udp-receiver` がReadyの状態で実行します。
`nb_app/routing.c` のMACはこの比較用Podの `net1`（末尾の設定が31・32）に合わせます。
以前のreceiverやtcpdumpは停止しておきます。

```bash
make -C nb_app static
make -C udp_app static
bash measure-cdf.sh results/cdf-new 64
python3 plot_cdf.py results/cdf-new
```

同じ2 Podで、NetBlocks＋macvlan、UDP＋Calico、UDP＋macvlanの順に各1回実行します。
各構成は準備運転10回＋本計測10,000往復。5回分を結合する処理はありません。
receiverの起動・停止と実行ファイルのコピーはスクリプトが行います。
描画にはmatplotlibが必要です。出力は1ファイルに1図で、各図に3構成のCDFを重ねます。

- `nb-macvlan.txt` / `udp-calico.txt` / `udp-macvlan.txt`：各10,000件のRTT。
- `cdf-linear.png` / `cdf-log.png`：通常目盛り・対数目盛りのCDF。
- `cdf-summary.csv`：構成ごとの最小・平均・中央値・p95・最大値。
- `conditions.txt` / `hashes.txt` / 経路・Pod情報：実行条件。

CDFは「横軸のRTT以下だった割合」です。例えばCDFが0.95の位置はp95に対応します。
受信方式はNetBlocksがポーリング、UDPがブロッキングのため、その差も含む比較です。

2026-11-13の64バイト計測は `results/cdf-10000-64-20261113/` に保存しました。
各構成で連番の10,000件を確認済みです。以前の5回分のデータは使用していません。

| 構成 | 中央値 | p95 | 平均 |
|---|---:|---:|---:|
| NetBlocks＋macvlan | 4.964 µs | 9.172 µs | 9.113 µs |
| UDP＋Calico | 113.000 µs | 263.762 µs | 157.063 µs |
| UDP＋macvlan | 113.304 µs | 253.811 µs | 180.456 µs |

今回はUDPの2経路の中央値が近く、NetBlocksとは分布が離れていました。
各1回・固定順序・WSL上の結果であり、受信方式などの影響を切り分けた結果ではありません。

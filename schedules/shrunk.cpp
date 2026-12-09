/*
 * shrunk: ヘッダ縮小。IDや長さの取りうる範囲を狭め、欄のビット数を減らす。
 *
 * PLDI アーティファクトの schedules/shrunk.cpp が元。
 * 「[macvlan用]」の行が、このリポジトリで足した部分（common.h を参照）。
 *
 * 注意: macvlan / veth 上の nb_app では通信できない（ビルドと生成コードの観察用）。
 *   ホストIDが4bitに縮むため、ヘッダにMACアドレス（48bit）の欄がなくなる。
 *   macvlan は宛先MACで配送先を決めるので、このフレームは相手に届かない。
 *   PLDI では dummy0 や直結ケーブル上で、全フレームを受信する設定で動かしている。
 *   ヘッダは 6 バイト（build/schedules/shrunk/proto.txt）。
 */
#include "common.h"

using namespace net_blocks;

int main(int argc, char *argv[])
{
    if (argc < 4) {
        std::cerr << "Usage: " << argv[0] << " <gen header file> <gen src file> <metadata file>\n";
        return -1;
    }
    interface_module::instance.init_module();

    /* [macvlan用] Ethernet互換のヘッダにする（EtherType欄を作る）。 */
    framework::instance.compat_level = compat_level_t::ETH_COMPAT;

    /* ---- 各機能の設定 ---- */
    identifier_module::instance.configFlowIdentifier(identifier_module::flow_identifier_t::src_dst_identifier);
    routing_module::instance.configDisableRouting();
    inorder_module::instance.configInorderStrategy(inorder_module::no_inorder);
    reliable_module::instance.configDisableReliability();
    checksum_module::instance.configDisableChecksum();
    signaling_module::instance.configDisableSignaling();

    /* 範囲を狭めて欄を縮める（PLDI版はホスト 1.0.0.1〜1.0.0.16）。
     * [macvlan用] nb_app の ID（192.0.2.1 / 192.0.2.2）が入る範囲にしている。 */
    identifier_module::instance.set_host_range(ntohl(inet_addr("192.0.2.1")), ntohl(inet_addr("192.0.2.16")));
    identifier_module::instance.set_app_range(8079, 8095); /* アプリ番号 16種類 → 4bit */
    payload_module::instance.set_max_length(65535);        /* 長さ → 16bit */

    /* ---- 部品の登録（この順に送信処理、逆順に受信処理が組み立てられる） ---- */
    ExperimentalEtherType ether_type; /* [macvlan用] main の終わりまで生存させる */
    payload_module::instance.init_module();
    signaling_module::instance.init_module();
    inorder_module::instance.init_module();
    reliable_module::instance.init_module();
    identifier_module::instance.init_module();
    signaling_module_after::instance.init_module();
    routing_module::instance.init_module();
    ether_type.init_module(); /* [macvlan用] */
    checksum_module::instance.init_module();
    network_module::instance.init_module();

    /* ---- ヘッダの並びを確定して出力 ---- */
    net_packet.fix_layout();
    net_packet.print_layout(std::cout);
    if (!write_metadata(argv[3], "shrunk")) { /* [macvlan用] */
        return 1;
    }
    run_nb_pipeline(argv[1], argv[2]);
    return 0;
}

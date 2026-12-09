/*
 * checksumming: チェックサムあり。パケット全体のチェックサムで壊れたフレームを捨てる。
 *
 * PLDI アーティファクトの schedules/checksumming.cpp が元。
 * 「[macvlan用]」の行が、このリポジトリで足した部分（common.h を参照）。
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

    /* Ethernet互換のヘッダにする（PLDI版でも ETH_COMPAT）。 */
    framework::instance.compat_level = compat_level_t::ETH_COMPAT;

    /* ---- 各機能の設定 ---- */
    identifier_module::instance.configFlowIdentifier(identifier_module::flow_identifier_t::src_dst_identifier);
    routing_module::instance.configDisableRouting();
    inorder_module::instance.configInorderStrategy(inorder_module::hold_forever);
    reliable_module::instance.configDisableReliability();
    signaling_module::instance.configDisableSignaling();
    /* パケット全体のチェックサムを有効にする。 */
    checksum_module::instance.configEnableChecksum();
    checksum_module::instance.configChecksumType(checksum_module::checksum_type_t::full_packet);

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
    if (!write_metadata(argv[3], "checksumming")) { /* [macvlan用] */
        return 1;
    }
    run_nb_pipeline(argv[1], argv[2]);
    return 0;
}

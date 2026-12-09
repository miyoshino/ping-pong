#include "network.h"
#include <stdio.h>

static void echo_message(int event, nb__connection_t *connection)
{
    if (event != QUEUE_EVENT_READ_READY) {
        return;
    }

    /* 文字列として加工せず、受信したバイト数だけそのまま返信する。 */
    char message[MAX_MESSAGE_BYTES];
    int received_bytes = nb__read(connection, message, sizeof(message));
    if (received_bytes > 0) {
        nb__send(connection, message, received_bytes);
    }
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s INTERFACE\n", argv[0]);
        return 1;
    }

    nb__linux_runtime_init(argv[1]);
    nb__my_host_id = RECEIVER_ID;
    nb__net_init();

    /* 相手のID・相手のポート・自分のポート・受信コールバック。 */
    nb__establish(SENDER_ID, 8081, 8080, echo_message);

    /* 返信を繰り返す。手動で停止するときはCtrl+Cを使う。 */
    while (1) {
        nb__main_loop_step();
    }
}

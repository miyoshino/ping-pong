/* UDPで受け取り、送信元へ同じデータを返す。Ctrl+Cで停止する。
 * --polling を付けると、nb_appと同じく非ブロッキング受信を回し続ける。 */
#include "network.h"
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    int receive_flags = MSG_TRUNC;
    if (argc == 2 && strcmp(argv[1], "--polling") == 0) {
        /* データがなければ待たずに -1 / EAGAIN で戻る */
        receive_flags |= MSG_DONTWAIT;
    } else if (argc != 1) {
        fprintf(stderr, "Usage: %s [--polling]\n", argv[0]);
        return 1;
    }

    int socket_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_fd < 0) {
        perror("socket");
        return 1;
    }

    /* PodのIPアドレスを固定せず、UDP 8080番で待ち受ける。 */
    struct sockaddr_in address = {
        .sin_family = AF_INET,
        .sin_port = htons(RECEIVER_PORT),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    if (bind(socket_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("bind");
        close(socket_fd);
        return 1;
    }

    while (1) {
        char message[MAX_MESSAGE_BYTES];
        struct sockaddr_in sender;
        socklen_t address_bytes = sizeof(sender);
        int received_bytes = recvfrom(socket_fd, message, sizeof(message), receive_flags,
                                     (struct sockaddr *)&sender, &address_bytes);
        if (received_bytes < 0) {
            /* polling時はデータがないだけなので、すぐにもう一度試す */
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            perror("recvfrom");
            close(socket_fd);
            return 1;
        }
        /* 上限を超えたデータは、途中までの内容を返信せずに捨てる。 */
        if (received_bytes > MAX_MESSAGE_BYTES) {
            continue;
        }
        if (sendto(socket_fd, message, received_bytes, 0,
                   (struct sockaddr *)&sender, address_bytes) != received_bytes) {
            perror("sendto");
            close(socket_fd);
            return 1;
        }
    }
}

/* nb_appと同じ回数・出力形式で、OSのUDPソケットのRTTを測る。
 * --polling を付けると、nb_appと同じく非ブロッキング受信を回し続ける。 */
#include "network.h"
#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define WARMUP_COUNT 10
#define SAMPLE_COUNT 10000
#define REPLY_TIMEOUT_US 1000000.0

/* 2つの時刻の差をマイクロ秒で返す。 */
static double elapsed_us(const struct timespec *from, const struct timespec *to)
{
    return (to->tv_sec - from->tv_sec) * 1000000.0
        + (to->tv_nsec - from->tv_nsec) / 1000.0;
}

int main(int argc, char **argv)
{
    /* 最後の引数が --polling なら取り除き、残りを今までどおり解釈する。 */
    int polling = 0;
    if (argc > 1 && strcmp(argv[argc - 1], "--polling") == 0) {
        polling = 1;
        argc--;
    }
    if (argc != 2 && argc != 3) {
        fprintf(stderr, "Usage: %s RECEIVER_IP [BYTES (1-512, default: 64)] [--polling]\n",
                argv[0]);
        return 1;
    }
    /* blockingはOSの受信待ち、pollingは待たずにすぐ戻る。 */
    int receive_flags = MSG_TRUNC | (polling ? MSG_DONTWAIT : 0);

    int message_bytes = 64;
    /* サイズはデータ部分のバイト数。省略時は64バイト送る。 */
    if (argc == 3) {
        char *end;
        errno = 0;
        long requested_bytes = strtol(argv[2], &end, 10);
        if (errno != 0 || end == argv[2] || *end != '\0'
            || requested_bytes < 1 || requested_bytes > MAX_MESSAGE_BYTES) {
            fprintf(stderr, "BYTES must be an integer from 1 to %d\n", MAX_MESSAGE_BYTES);
            return 1;
        }
        message_bytes = (int)requested_bytes;
    }

    struct sockaddr_in receiver = {
        .sin_family = AF_INET,
        .sin_port = htons(RECEIVER_PORT),
    };
    if (inet_pton(AF_INET, argv[1], &receiver.sin_addr) != 1) {
        fprintf(stderr, "Invalid receiver IPv4 address: %s\n", argv[1]);
        return 1;
    }

    int socket_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_fd < 0) {
        perror("socket");
        return 1;
    }

    /* UDPのconnectは通信相手の指定。接続確立のパケットは送らない。 */
    struct timeval timeout = {.tv_sec = 1};
    if (connect(socket_fd, (struct sockaddr *)&receiver, sizeof(receiver)) < 0
        || setsockopt(socket_fd, SOL_SOCKET, SO_RCVTIMEO,
                      &timeout, sizeof(timeout)) < 0) {
        perror("UDP setup");
        close(socket_fd);
        return 1;
    }

    char message[MAX_MESSAGE_BYTES];
    char reply[MAX_MESSAGE_BYTES];
    memset(message, 'A', sizeof(message));
    double rtt_samples_us[SAMPLE_COUNT];

    for (int round = 0; round < WARMUP_COUNT + SAMPLE_COUNT; round++) {
        struct timespec sent_at, received_at;
        clock_gettime(CLOCK_MONOTONIC, &sent_at);
        if (send(socket_fd, message, message_bytes, 0) != message_bytes) {
            perror("send");
            close(socket_fd);
            return 1;
        }

        /* blockingは1周で終わる（SO_RCVTIMEOで1秒待つ）。
         * pollingはデータが来るまで回し、1秒をここで確認する。 */
        int received_bytes;
        int timed_out = 0;
        while (1) {
            received_bytes = recv(socket_fd, reply, sizeof(reply), receive_flags);
            clock_gettime(CLOCK_MONOTONIC, &received_at);
            if (received_bytes >= 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) {
                break;                     /* 受信できた、または本当のエラー */
            }
            if (!polling || elapsed_us(&sent_at, &received_at) >= REPLY_TIMEOUT_US) {
                timed_out = 1;
                break;
            }
        }
        if (received_bytes < 0) {
            if (timed_out) {
                fprintf(stderr, "Timeout: no reply within 1 second (round %d)\n", round + 1);
            } else {
                perror("recv");
            }
            close(socket_fd);
            return 1;
        }
        if (received_bytes != message_bytes
            || memcmp(message, reply, message_bytes) != 0) {
            fprintf(stderr, "Reply does not match the sent message\n");
            close(socket_fd);
            return 1;
        }

        /* 準備運転の結果は捨て、本計測の結果だけを保存する。 */
        if (round >= WARMUP_COUNT) {
            rtt_samples_us[round - WARMUP_COUNT] = elapsed_us(&sent_at, &received_at);
        }
    }

    double total_us = 0.0;
    double min_us = rtt_samples_us[0];
    double max_us = rtt_samples_us[0];

    /* 集計と画面出力は、計測に影響しないよう全往復が終わってから行う。 */
    printf("Payload: %d bytes, warmup: %d, samples: %d\n",
           message_bytes, WARMUP_COUNT, SAMPLE_COUNT);
    for (int sample = 0; sample < SAMPLE_COUNT; sample++) {
        double rtt_us = rtt_samples_us[sample];
        total_us += rtt_us;
        if (rtt_us < min_us) {
            min_us = rtt_us;
        }
        if (rtt_us > max_us) {
            max_us = rtt_us;
        }
        printf("sample=%d, RTT = %.3f us\n", sample + 1, rtt_us);
    }
    printf("RTT: min=%.3f us, mean=%.3f us, max=%.3f us\n",
           min_us, total_us / SAMPLE_COUNT, max_us);

    close(socket_fd);
    return 0;
}

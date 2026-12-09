#include "network.h"
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define WARMUP_COUNT 10
#define SAMPLE_COUNT 10000
#define REPLY_TIMEOUT_MS 1000

/* mainと受信コールバックで共有する、1往復分の状態。 */
static bool waiting_for_reply;
static struct timespec sent_at;
static double last_rtt_us;
static int message_bytes = 64;

static void receive_reply(int event, nb__connection_t *connection)
{
    if (event != QUEUE_EVENT_READ_READY) {
        return;
    }

    /* 表示やデータの読み出しより先に、返信の到着時刻を記録する。 */
    struct timespec received_at;
    clock_gettime(CLOCK_MONOTONIC, &received_at);

    char reply[MAX_MESSAGE_BYTES];
    int received_bytes = nb__read(connection, reply, sizeof(reply));
    if (received_bytes == 0) {
        return;
    }
    if (received_bytes != message_bytes) {
        fprintf(stderr, "Reply size mismatch: expected %d bytes, received %d bytes\n",
                message_bytes, received_bytes);
        exit(1);
    }

    last_rtt_us = (received_at.tv_sec - sent_at.tv_sec) * 1000000.0
        + (received_at.tv_nsec - sent_at.tv_nsec) / 1000.0;
    waiting_for_reply = false;
}

int main(int argc, char **argv)
{
    if (argc != 2 && argc != 3) {
        fprintf(stderr, "Usage: %s INTERFACE [BYTES (1-%d, default: 64)]\n",
                argv[0], MAX_MESSAGE_BYTES);
        return 1;
    }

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

    /* 指定したインターフェースを開き、NetBlocksを初期化する。 */
    nb__linux_runtime_init(argv[1]);
    nb__my_host_id = SENDER_ID;
    nb__net_init();

    /* 相手のID・相手のポート・自分のポート・受信コールバック。 */
    nb__connection_t *connection =
        nb__establish(RECEIVER_ID, 8080, 8081, receive_reply);

    /* 文字列の終端は付けず、指定したバイト数だけ送る。 */
    char message[MAX_MESSAGE_BYTES];
    memset(message, 'A', sizeof(message));
    double rtt_samples_us[SAMPLE_COUNT];

    for (int round = 0; round < WARMUP_COUNT + SAMPLE_COUNT; round++) {
        waiting_for_reply = true;
        clock_gettime(CLOCK_MONOTONIC, &sent_at);
        nb__send(connection, message, message_bytes);

        /* 同時に1件だけ送り、返信を受け取ってから次に進む */
        while (waiting_for_reply) {
            struct timespec now;
            clock_gettime(CLOCK_MONOTONIC, &now);
            double elapsed_ms = (now.tv_sec - sent_at.tv_sec) * 1000.0
                + (now.tv_nsec - sent_at.tv_nsec) / 1000000.0;

            /* 返信が来ない場合は、その場で終了 */
            if (elapsed_ms >= REPLY_TIMEOUT_MS) {
                fprintf(stderr, "Timeout: no reply within %d ms (round %d)\n",
                        REPLY_TIMEOUT_MS, round + 1);
                nb__destablish(connection);
                nb__linux_runtime_deinit();
                return 1;
            }
            nb__main_loop_step();
        }

        /* 準備運転の結果は捨て、本計測の結果だけを保存する。 */
        if (round >= WARMUP_COUNT) {
            rtt_samples_us[round - WARMUP_COUNT] = last_rtt_us;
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

    nb__destablish(connection);
    nb__linux_runtime_deinit();
    return 0;
}

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "protocol.h"
#include "uart.h"

#define DEMS_VERSION          "v0.1"
#define UART_DEVICE           "/dev/ttyS1"
#define UART_BAUDRATE         115200
#define TX_PERIOD_MS          1000U
#define RESPONSE_TIMEOUT_MS   100U
#define PING_MSG_LEN          5U
#define RX_BUF_SIZE           64U
#define DRAIN_MAX_ROUNDS      8U

/* 通信统计 */
typedef struct {
    uint32_t tx_count;
    uint32_t rx_count;
    uint32_t timeout_count;
    uint32_t invalid_count;

    uint64_t rtt_min_us;
    uint64_t rtt_max_us;
    uint64_t rtt_total_us;
} comm_stats_t;

typedef enum {
    WAIT_RESULT_PONG = 0,
    WAIT_RESULT_TIMEOUT,
    WAIT_RESULT_INTERRUPTED
} wait_result_t;

static const uint8_t ping_frame[PING_MSG_LEN] = {'P', 'I', 'N', 'G', '\n'};

/* 运行标志：收到 SIGINT/SIGTERM 后清零，主循环据此安全退出 */
static volatile sig_atomic_t g_running = 1;

static void on_signal(int signo)
{
    (void)signo;
    g_running = 0;
}

/* 获取 CLOCK_MONOTONIC 当前时间（微秒） */
static uint64_t now_us(void)
{
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0U;
    }
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000ULL;
}

/*
 * 睡眠到指定的绝对时刻（CLOCK_MONOTONIC，微秒）。
 * 返回 0 表示已到达，-1 表示因退出信号或被中断而中止。
 */
static int sleep_until_us(uint64_t deadline_us)
{
    struct timespec ts;

    ts.tv_sec = (time_t)(deadline_us / 1000000ULL);
    ts.tv_nsec = (long)((deadline_us % 1000000ULL) * 1000ULL);

    while (g_running) {
        int ret = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL);
        if (ret == 0) {
            return 0;
        }
        if (ret != EINTR) {
            return -1;
        }
        /* 被信号打断：若 g_running 仍为 1 则继续等待剩余时间 */
    }
    return -1;
}

/* 以两位小数打印毫秒值（微秒四舍五入到 0.01ms） */
static void print_rtt_ms(uint64_t rtt_us)
{
    uint64_t hundredths = (rtt_us + 5ULL) / 10ULL;

    printf("%llu.%02llu",
           (unsigned long long)(hundredths / 100ULL),
           (unsigned long long)(hundredths % 100ULL));
}

static void stats_init(comm_stats_t *stats)
{
    memset(stats, 0, sizeof(*stats));
    stats->rtt_min_us = UINT64_MAX;
}

/*
 * 丢弃休眠期间到达的过期数据（避免迟到的 PONG 被错配到下一次请求）。
 * 解析期间检测到的非法消息仍计入 invalid_count；迟到的 PING/PONG 忽略。
 */
static void drain_stale_input(int fd, protocol_parser_t *parser,
                              comm_stats_t *stats)
{
    uint8_t buf[RX_BUF_SIZE];
    unsigned int round;

    for (round = 0U; round < DRAIN_MAX_ROUNDS; round++) {
        ssize_t n = uart_recv(fd, buf, sizeof(buf), 0);
        ssize_t i;

        if (n <= 0) {
            break;
        }
        for (i = 0; i < n; i++) {
            proto_msg_t msg = protocol_parse_byte(parser, buf[i]);
            if (msg == PROTO_MSG_INVALID) {
                stats->invalid_count++;
            }
        }
    }
}

/*
 * 在截止时刻前等待 PONG。
 * 收到的字节逐字节送入协议解析器；收到 PONG 时记录 RTT 并返回成功。
 */
static wait_result_t wait_for_pong(int fd, protocol_parser_t *parser,
                                   comm_stats_t *stats, uint64_t send_us,
                                   uint64_t timeout_us, uint64_t *rtt_us)
{
    uint8_t buf[RX_BUF_SIZE];
    uint64_t deadline_us = send_us + timeout_us;

    while (g_running) {
        uint64_t now = now_us();
        uint64_t remain_us;
        int timeout_ms;
        ssize_t n;
        ssize_t i;

        if (now >= deadline_us) {
            return WAIT_RESULT_TIMEOUT;
        }

        remain_us = deadline_us - now;
        timeout_ms = (int)((remain_us + 999ULL) / 1000ULL);

        n = uart_recv(fd, buf, sizeof(buf), timeout_ms);
        if (n < 0) {
            /* 读错误：本周期按超时处理，下一周期继续 */
            return WAIT_RESULT_TIMEOUT;
        }
        if (n == 0) {
            continue; /* 继续检查截止时间与退出标志 */
        }

        for (i = 0; i < n; i++) {
            proto_msg_t msg = protocol_parse_byte(parser, buf[i]);

            if (msg == PROTO_MSG_PONG) {
                *rtt_us = now_us() - send_us;
                return WAIT_RESULT_PONG;
            }
            if (msg == PROTO_MSG_INVALID) {
                stats->invalid_count++;
            }
            /* PROTO_MSG_PING / PROTO_MSG_NONE 忽略 */
        }
    }

    return WAIT_RESULT_INTERRUPTED;
}

static void print_statistics(const comm_stats_t *stats)
{
    double success_rate = 0.0;

    if (stats->tx_count > 0U) {
        success_rate = (double)stats->rx_count * 100.0 / (double)stats->tx_count;
    }

    printf("========== Communication Statistics ==========\n");
    printf("TX packets        : %lu\n", (unsigned long)stats->tx_count);
    printf("RX packets        : %lu\n", (unsigned long)stats->rx_count);
    printf("Timeout           : %lu\n", (unsigned long)stats->timeout_count);
    printf("Invalid           : %lu\n", (unsigned long)stats->invalid_count);
    printf("Success rate      : %.2f%%\n", success_rate);
    printf("\n");

    if (stats->rx_count > 0U) {
        printf("Min RTT           : %.2f ms\n",
               (double)stats->rtt_min_us / 1000.0);
        printf("Max RTT           : %.2f ms\n",
               (double)stats->rtt_max_us / 1000.0);
        printf("Average RTT       : %.2f ms\n",
               ((double)stats->rtt_total_us / (double)stats->rx_count) / 1000.0);
    } else {
        printf("Min RTT           : N/A\n");
        printf("Max RTT           : N/A\n");
        printf("Average RTT       : N/A\n");
    }
    printf("==============================================\n");
    fflush(stdout);
}

int main(void)
{
    struct sigaction sa;
    protocol_parser_t parser;
    comm_stats_t stats;
    uint64_t next_tx_us;
    int fd;

    printf("========================================\n");
    printf("       DEMS Device Manager %s\n", DEMS_VERSION);
    printf("========================================\n");

    fd = uart_open(UART_DEVICE, UART_BAUDRATE);
    if (fd < 0) {
        perror("uart_open");
        return 1;
    }

    /* Ctrl+C / SIGTERM：仅置位标志，由主循环有序退出并释放资源 */
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    (void)sigaction(SIGINT, &sa, NULL);
    (void)sigaction(SIGTERM, &sa, NULL);

    protocol_init(&parser);
    stats_init(&stats);

    printf("[INFO] UART: %s\n", UART_DEVICE);
    printf("[INFO] Baudrate: %d\n", UART_BAUDRATE);
    printf("[INFO] Communication started\n\n");

    /* 第一条 PING 在初始化完成后立即发送 */
    next_tx_us = now_us();

    while (g_running) {
        uint64_t tx_start_us;
        uint64_t rtt_us = 0U;
        uint64_t now;
        ssize_t sent;
        wait_result_t result;

        /* 按绝对时刻睡眠，保证相邻两次发送起始间隔为 1000ms */
        if (sleep_until_us(next_tx_us) != 0) {
            break;
        }

        drain_stale_input(fd, &parser, &stats);
        protocol_reset(&parser);

        tx_start_us = now_us();
        stats.tx_count++;

        sent = uart_send(fd, ping_frame, sizeof(ping_frame));
        if (sent != (ssize_t)sizeof(ping_frame)) {
            result = WAIT_RESULT_TIMEOUT;
        } else {
            result = wait_for_pong(fd, &parser, &stats, tx_start_us,
                                   (uint64_t)RESPONSE_TIMEOUT_MS * 1000ULL,
                                   &rtt_us);
        }

        if (result == WAIT_RESULT_INTERRUPTED) {
            break;
        }

        if (result == WAIT_RESULT_PONG) {
            stats.rx_count++;
            if (rtt_us < stats.rtt_min_us) {
                stats.rtt_min_us = rtt_us;
            }
            if (rtt_us > stats.rtt_max_us) {
                stats.rtt_max_us = rtt_us;
            }
            stats.rtt_total_us += rtt_us;

            printf("[%04lu] TX PING | RX PONG | RTT ",
                   (unsigned long)stats.tx_count);
            print_rtt_ms(rtt_us);
            printf(" ms\n");
        } else {
            stats.timeout_count++;
            printf("[%04lu] TX PING | TIMEOUT\n", (unsigned long)stats.tx_count);
        }
        fflush(stdout);

        /* 下一周期以本周期发送起始时刻为基准；若处理已超时则不补发 */
        next_tx_us += (uint64_t)TX_PERIOD_MS * 1000ULL;
        now = now_us();
        if (next_tx_us < now) {
            next_tx_us = now;
        }
    }

    uart_close(fd);

    printf("\n");
    print_statistics(&stats);
    return 0;
}

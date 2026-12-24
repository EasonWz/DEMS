#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "frame.h"
#include "frame_decoder.h"
#include "ping_tracker.h"
#include "uart.h"

#define DEMS_VERSION          "v0.1"
#define UART_DEVICE           "/dev/ttyS1"
#define UART_BAUDRATE         115200
#define TX_PERIOD_MS          1000U
#define MAX_RETRIES           2U

/*
 * 初始序列号：默认 0。测试回绕时可用编译选项或 Makefile 变量覆盖，
 * 例如 make INITIAL_SEQ=65530（或 -DDEMS_INITIAL_SEQ=65530）。
 */
#ifndef DEMS_INITIAL_SEQ
#define DEMS_INITIAL_SEQ      0U
#endif

#define RX_BUF_SIZE           64U
#define DRAIN_MAX_ROUNDS      8U

/* 通信统计 */
typedef struct {
    uint32_t request_count;      /* 发起的逻辑请求次数 */
    uint32_t tx_count;           /* 实际发送帧数（含重传） */
    uint32_t success_count;      /* 成功完成的请求次数 */
    uint32_t retry_count;        /* 重传次数 */
    uint32_t timeout_count;      /* 最终超时次数 */
    uint32_t crc_error_count;    /* CRC 错误次数 */
    uint32_t invalid_frame_count;/* 其他非法帧次数 */
    uint32_t io_error_count;     /* 串口读写错误次数 */

    uint64_t rtt_min_us;
    uint64_t rtt_max_us;
    uint64_t rtt_total_us;
} comm_stats_t;

typedef enum {
    ATTEMPT_SUCCESS = 0,
    ATTEMPT_RETRY,
    ATTEMPT_TIMEOUT,
    ATTEMPT_INTERRUPTED
} attempt_result_t;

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

static uint64_t now_ms(void)
{
    return now_us() / 1000ULL;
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

static void count_decode_error(int rc, comm_stats_t *stats)
{
    if (rc == FRAME_DECODER_ERR_CRC) {
        stats->crc_error_count++;
    } else if (rc < 0) {
        stats->invalid_frame_count++;
    }
}

/*
 * 在休眠期间持续读取并逐字节送入帧解码器（保持字节流同步）。
 * 此时没有等待中的请求，解析出的完整帧直接忽略。
 */
static void drain_stale_input(int fd, frame_decoder_t *decoder,
                              comm_stats_t *stats)
{
    uint8_t buf[RX_BUF_SIZE];
    unsigned int round;

    for (round = 0U; round < DRAIN_MAX_ROUNDS; round++) {
        ssize_t n = uart_recv(fd, buf, sizeof(buf), 0);
        ssize_t i;

        if (n < 0) {
            stats->io_error_count++;
            break;
        }
        if (n == 0) {
            break;
        }
        for (i = 0; i < n; i++) {
            frame_t rx;
            int rc = frame_decode_byte(decoder, buf[i], &rx);
            if (rc < 0) {
                count_decode_error(rc, stats);
            }
            /* 当前无活动请求：完整帧忽略 */
        }
    }
}

/*
 * 在当前等待窗口内持续接收并逐字节解码响应。
 * 返回:
 *   ATTEMPT_SUCCESS   收到匹配的 PONG，rtt_us 输出本次发送到响应的时延
 *   ATTEMPT_RETRY     本次等待窗口超时，可重传（SEQ 保持不变）
 *   ATTEMPT_TIMEOUT   重传次数已用尽，最终超时
 *   ATTEMPT_INTERRUPTED 收到退出信号
 */
static attempt_result_t wait_response(int fd, ping_tracker_t *tracker,
                                      frame_decoder_t *decoder,
                                      comm_stats_t *stats,
                                      uint64_t attempt_send_us,
                                      uint64_t *rtt_us)
{
    uint8_t buf[RX_BUF_SIZE];

    for (;;) {
        uint64_t now;
        uint64_t deadline_us;
        uint64_t remain_us;
        int timeout_ms;
        ssize_t n;
        ssize_t i;

        if (!g_running) {
            return ATTEMPT_INTERRUPTED;
        }

        now = now_us();
        deadline_us = (tracker->start_ms
                       + (uint64_t)PING_TRACKER_TIMEOUT_MS) * 1000ULL;
        if (now >= deadline_us) {
            int chk = ping_check(tracker, now_ms(), NULL);

            if (chk == PING_TRACKER_RESULT_RETRY) {
                return ATTEMPT_RETRY;
            }
            if (chk == PING_TRACKER_RESULT_TIMEOUT) {
                return ATTEMPT_TIMEOUT;
            }
            /* 极端情况（时钟误差）：短暂等待后再次检查，避免忙循环 */
            if (sleep_until_us(now + 1000ULL) != 0) {
                return ATTEMPT_INTERRUPTED;
            }
            continue;
        }

        remain_us = deadline_us - now;
        timeout_ms = (int)((remain_us + 999ULL) / 1000ULL);

        n = uart_recv(fd, buf, sizeof(buf), timeout_ms);
        if (n < 0) {
            /* 串口读错误：计数并等到本窗口结束，再交由 ping_check 判定 */
            stats->io_error_count++;
            if (sleep_until_us(deadline_us) != 0) {
                return ATTEMPT_INTERRUPTED;
            }
            continue;
        }
        if (n == 0) {
            continue; /* 超时或暂无数据：回到循环顶部检查截止时间 */
        }

        for (i = 0; i < n; i++) {
            frame_t rx;
            int rc = frame_decode_byte(decoder, buf[i], &rx);

            if (rc == FRAME_DECODER_FRAME_READY) {
                int chk = ping_check(tracker, now_ms(), &rx);

                if (chk == PING_TRACKER_RESULT_SUCCESS) {
                    *rtt_us = now_us() - attempt_send_us;
                    return ATTEMPT_SUCCESS;
                }
                if (chk == PING_TRACKER_RESULT_RETRY) {
                    return ATTEMPT_RETRY;
                }
                if (chk == PING_TRACKER_RESULT_TIMEOUT) {
                    return ATTEMPT_TIMEOUT;
                }
                /* WAIT: 错误序列号/无关报文，过滤后继续等待 */
            } else if (rc < 0) {
                count_decode_error(rc, stats);
            }
        }
    }
}

static void print_statistics(const comm_stats_t *stats)
{
    double success_rate = 0.0;

    if (stats->request_count > 0U) {
        success_rate = (double)stats->success_count * 100.0
                       / (double)stats->request_count;
    }

    printf("========== Communication Statistics ==========\n");
    printf("Request Count     : %lu\n", (unsigned long)stats->request_count);
    printf("TX Count          : %lu\n", (unsigned long)stats->tx_count);
    printf("Success Count     : %lu\n", (unsigned long)stats->success_count);
    printf("Retry Count       : %lu\n", (unsigned long)stats->retry_count);
    printf("Timeout Count     : %lu\n", (unsigned long)stats->timeout_count);
    printf("CRC Error         : %lu\n", (unsigned long)stats->crc_error_count);
    printf("Invalid Frame     : %lu\n", (unsigned long)stats->invalid_frame_count);
    printf("IO Error          : %lu\n", (unsigned long)stats->io_error_count);
    printf("Success Rate      : %.2f%%\n", success_rate);
    printf("\n");

    if (stats->success_count > 0U) {
        printf("Min RTT           : %.2f ms\n",
               (double)stats->rtt_min_us / 1000.0);
        printf("Max RTT           : %.2f ms\n",
               (double)stats->rtt_max_us / 1000.0);
        printf("Average RTT       : %.2f ms\n",
               ((double)stats->rtt_total_us
                / (double)stats->success_count) / 1000.0);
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
    ping_tracker_t tracker;
    frame_decoder_t decoder;
    comm_stats_t stats;
    uint64_t next_request_us;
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

    stats_init(&stats);
    ping_tracker_init(&tracker, (uint16_t)DEMS_INITIAL_SEQ);
    ping_tracker_set_max_retries(&tracker, (uint8_t)MAX_RETRIES);
    frame_decoder_init(&decoder);

    printf("[INFO] UART: %s\n", UART_DEVICE);
    printf("[INFO] Baudrate: %d\n", UART_BAUDRATE);
    printf("[INFO] Communication started\n\n");

    /* 第一条请求在初始化完成后立即发送 */
    next_request_us = now_us();

    while (g_running) {
        uint64_t request_start_us;
        uint64_t attempt_send_us = 0U;
        uint64_t rtt_us = 0U;
        uint16_t seq = 0U;

        /* 按绝对时刻睡眠，保证相邻逻辑请求起始间隔为 1000ms */
        if (sleep_until_us(next_request_us) != 0) {
            break;
        }
        if (!g_running) {
            break;
        }

        /* 处理休眠期间到达的字节，保持帧解码器持续同步 */
        drain_stale_input(fd, &decoder, &stats);
        if (!g_running) {
            break;
        }

        request_start_us = now_us();
        if (ping_start(&tracker, request_start_us / 1000ULL, &seq) != 0) {
            /* 理论上不会发生；跳到下一周期避免忙循环 */
            next_request_us = request_start_us
                              + (uint64_t)TX_PERIOD_MS * 1000ULL;
            continue;
        }
        stats.request_count++;

        /* 本次逻辑请求的发送/重传尝试循环 */
        for (;;) {
            uint8_t wire[FRAME_MAX_SIZE];
            int frame_len;
            ssize_t sent;
            attempt_result_t result;

            frame_len = frame_encode(PING_TRACKER_TYPE_PING, seq, NULL, 0U,
                                     wire, sizeof(wire));
            if (frame_len > 0) {
                attempt_send_us = now_us();
                sent = uart_send(fd, wire, (size_t)frame_len);
                if (sent != (ssize_t)frame_len) {
                    stats.io_error_count++;
                } else {
                    stats.tx_count++;
                }
            } else {
                stats.invalid_frame_count++;
                attempt_send_us = now_us();
            }

            result = wait_response(fd, &tracker, &decoder, &stats,
                                   attempt_send_us, &rtt_us);

            if (result == ATTEMPT_INTERRUPTED) {
                g_running = 0;
                break;
            }

            if (result == ATTEMPT_SUCCESS) {
                stats.success_count++;
                if (rtt_us < stats.rtt_min_us) {
                    stats.rtt_min_us = rtt_us;
                }
                if (rtt_us > stats.rtt_max_us) {
                    stats.rtt_max_us = rtt_us;
                }
                stats.rtt_total_us += rtt_us;

                printf("[%04lu] SEQ=%u | RX PONG | RTT ",
                       (unsigned long)stats.request_count, (unsigned)seq);
                print_rtt_ms(rtt_us);
                printf(" ms\n");
                break;
            }

            if (result == ATTEMPT_RETRY) {
                stats.retry_count++;
                printf("[%04lu] SEQ=%u | RETRY %u/%u\n",
                       (unsigned long)stats.request_count, (unsigned)seq,
                       (unsigned)tracker.retries_used,
                       (unsigned)tracker.max_retries);
                fflush(stdout);
                /* 超时后立即重传，SEQ 保持不变 */
                continue;
            }

            /* ATTEMPT_TIMEOUT: 重传次数用尽，本次请求失败 */
            stats.timeout_count++;
            printf("[%04lu] SEQ=%u | TIMEOUT\n",
                   (unsigned long)stats.request_count, (unsigned)seq);
            break;
        }

        if (!g_running) {
            break;
        }
        fflush(stdout);

        /* 下一逻辑请求以本次请求起始时刻为基准；若已落后则不补发 */
        next_request_us = request_start_us + (uint64_t)TX_PERIOD_MS * 1000ULL;
        {
            uint64_t now = now_us();
            if (next_request_us < now) {
                next_request_us = now;
            }
        }
    }

    uart_close(fd);

    printf("\n");
    print_statistics(&stats);
    return 0;
}

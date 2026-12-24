/*
 * DEMS V0.2 Task 04   单个 PING 的请求与响应匹配
 * cc -std=c11 -Wall -Wextra -O2 -Icommon common/ping_tracker.c tests/ping_tracker_test.c -o ping_test
 * ./ping_test
 *
 * common/ping_tracker.h 引入 frame_decoder.h，定义 ping_tracker_t 和以下接口。
 * void ping_tracker_init(ping_tracker_t *t, uint16_t first_seq);
 * int ping_start(ping_tracker_t *t, uint64_t now_ms, uint16_t *seq_out);
 * int ping_check(ping_tracker_t *t, uint64_t now_ms, const frame_t *rx);
 *
 * init 设为闲置，指定第一条 PING 的序号。时钟单调递增，单位为毫秒。
 * start 成功返回 0 并写入序号。每开始一条新请求，下一序号加一，65535 后为 0。
 * 已有请求等待处理时返回 -1，原请求和 seq_out 不变。请求只由 check 结束。
 * check 输入一帧已通过 CRC 的数据，或传 NULL 表示只检查时间。
 *   闲置、继续等或忽略无关帧返回 0。
 *   未满 100 ms 时，空载荷 PONG (type=2) 且序号相同，返回 1，结束等待。
 *   从 start 起已满 100 ms，优先返回 -1，结束等待。无关帧不延长超时。
 * 模块不读取真实时间，也不做串口收发。测试中只有 rx 可以是 NULL。
 */
#include <stdint.h>
#include <stdio.h>
#include "frame_decoder.h"
#include "ping_tracker.h"

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "FAIL %s line %d: %s\n", __func__, __LINE__, #expr); \
    return 0; \
} } while (0)

static frame_t pong(uint16_t seq)
{
    frame_t f = {0};
    f.type = 2;
    f.seq = seq;
    return f;
}

static int match_once(void)
{
    ping_tracker_t t;
    frame_t f = pong(42);
    uint16_t seq = 0;
    ping_tracker_init(&t, 42);
    CHECK(ping_check(&t, 0, &f) == 0);
    CHECK(ping_start(&t, 1000, &seq) == 0 && seq == 42);
    CHECK(ping_check(&t, 1099, &f) == 1);
    CHECK(ping_check(&t, 1100, &f) == 0);
    CHECK(ping_check(&t, 1200, NULL) == 0);
    return 1;
}

static int late_previous_pong(void)
{
    ping_tracker_t t;
    uint16_t seq = 0;
    frame_t old = pong(41), current = pong(42);
    ping_tracker_init(&t, 41);
    CHECK(ping_start(&t, 0, &seq) == 0 && seq == 41);
    CHECK(ping_check(&t, 100, NULL) == -1);
    CHECK(ping_start(&t, 1000, &seq) == 0 && seq == 42);
    CHECK(ping_check(&t, 1005, &old) == 0);
    CHECK(ping_check(&t, 1012, &current) == 1);
    return 1;
}

static int reject_wrong_message(void)
{
    ping_tracker_t t;
    uint16_t seq = 0;
    frame_t f = pong(10);
    ping_tracker_init(&t, 10);
    CHECK(ping_start(&t, 0, &seq) == 0);
    f.type = 1;
    CHECK(ping_check(&t, 5, &f) == 0);
    f.type = 3;
    CHECK(ping_check(&t, 10, &f) == 0);
    f.type = 2;
    f.len = 1;
    CHECK(ping_check(&t, 15, &f) == 0);
    f.len = 0;
    CHECK(ping_check(&t, 20, &f) == 1);
    return 1;
}

static int no_extension(void)
{
    ping_tracker_t t;
    uint16_t seq = 0;
    frame_t f = pong(88);
    ping_tracker_init(&t, 87);
    CHECK(ping_start(&t, 500, &seq) == 0);
    CHECK(ping_check(&t, 595, &f) == 0);
    CHECK(ping_check(&t, 599, NULL) == 0);
    CHECK(ping_check(&t, 600, NULL) == -1);
    CHECK(ping_check(&t, 601, NULL) == 0);
    return 1;
}

static int deadline_wins(void)
{
    ping_tracker_t t;
    uint16_t seq = 0;
    frame_t f = pong(7);
    ping_tracker_init(&t, 7);
    CHECK(ping_start(&t, 123, &seq) == 0);
    CHECK(ping_check(&t, 223, &f) == -1);
    CHECK(ping_check(&t, 224, &f) == 0);
    CHECK(ping_start(&t, 300, &seq) == 0 && seq == 8);
    f.seq = 8;
    CHECK(ping_check(&t, 410, &f) == -1);
    return 1;
}

static int busy_keeps_request(void)
{
    ping_tracker_t t;
    uint16_t seq = 0, untouched = 999;
    frame_t f = pong(1234);
    ping_tracker_init(&t, 1234);
    CHECK(ping_start(&t, 1, &seq) == 0 && seq == 1234);
    CHECK(ping_start(&t, 90, &untouched) == -1 && untouched == 999);
    CHECK(ping_check(&t, 91, &f) == 1);
    CHECK(ping_start(&t, 92, &seq) == 0 && seq == 1235);
    CHECK(ping_start(&t, 110, &untouched) == -1);
    CHECK(ping_check(&t, 192, NULL) == -1);
    return 1;
}

static int wraparound(void)
{
    ping_tracker_t t;
    uint16_t seq = 0;
    frame_t f = pong(65535);
    ping_tracker_init(&t, 65535);
    CHECK(ping_start(&t, 0, &seq) == 0 && seq == 65535);
    CHECK(ping_check(&t, 1, &f) == 1);
    CHECK(ping_start(&t, 2, &seq) == 0 && seq == 0);
    CHECK(ping_check(&t, 3, &f) == 0);
    f.seq = 0;
    CHECK(ping_check(&t, 4, &f) == 1);
    return 1;
}

static int independent_trackers(void)
{
    ping_tracker_t a, b;
    uint16_t seq = 0;
    frame_t f = pong(5);
    ping_tracker_init(&a, 5);
    ping_tracker_init(&b, 6);
    CHECK(ping_start(&a, 100, &seq) == 0 && seq == 5);
    CHECK(ping_start(&b, 120, &seq) == 0 && seq == 6);
    CHECK(ping_check(&b, 150, &f) == 0);
    CHECK(ping_check(&a, 150, &f) == 1);
    CHECK(ping_check(&b, 220, NULL) == -1);
    return 1;
}

int main(void)
{
    const struct { const char *name; int (*test)(void); } tests[] = {
        {"unsolicited, on-time, duplicate", match_once},
        {"delayed PONG from previous request", late_previous_pong},
        {"wrong type or payload", reject_wrong_message},
        {"unrelated input does not extend timeout", no_extension},
        {"at or after the deadline", deadline_wins},
        {"busy does not overwrite request", busy_keeps_request},
        {"sequence 65535 -> 0", wraparound},
        {"independent instances", independent_trackers}
    };
    unsigned passed = 0;
    const unsigned total = (unsigned)(sizeof tests / sizeof tests[0]);
    for (unsigned i = 0; i < total; ++i) {
        int ok = tests[i].test();
        printf("[%s] %s\n", ok ? "PASS" : "FAIL", tests[i].name);
        passed += (unsigned)ok;
    }
    printf("%u passed, %u failed\n", passed, total - passed);
    return passed == total ? 0 : 1;
}

/*
 * DEMS V0.2 Task 05-A - ping_tracker 超时重传测试（用例 01~10）。
 * 从仓库根目录编译运行:
 *   cc -std=c11 -O2 -Wall -Wextra -Icommon \
 *      common/ping_tracker.c tests/ping_tracker_retry_test.c -o ping_tracker_retry_test
 *   ./ping_tracker_retry_test
 */
#include <stdio.h>
#include <string.h>

#include "ping_tracker.h"

#define CHECK(cond) do { \
    if (!(cond)) { \
        printf("  FAIL %s:%d: %s\n", __func__, __LINE__, #cond); \
        return 0; \
    } \
} while (0)

static frame_t make_pong(uint16_t seq)
{
    frame_t rx;
    memset(&rx, 0, sizeof rx);
    rx.type = PING_TRACKER_TYPE_PONG;
    rx.seq  = seq;
    rx.len  = 0U;
    return rx;
}

/* 01 首次发送正常响应 */
static int t01_first_success(void)
{
    ping_tracker_t t;
    uint16_t seq = 0;
    frame_t rx;

    ping_tracker_init(&t, 10);
    ping_tracker_set_max_retries(&t, 2);
    CHECK(ping_start(&t, 0, &seq) == 0 && seq == 10);
    rx = make_pong(10);
    CHECK(ping_check(&t, 50, &rx) == PING_TRACKER_RESULT_SUCCESS);
    /* 重复响应不重复计成功 */
    CHECK(ping_check(&t, 51, &rx) == PING_TRACKER_RESULT_WAIT);
    /* 下一次请求序列号正常递增 */
    CHECK(ping_start(&t, 52, &seq) == 0 && seq == 11);
    return 1;
}

/* 02 第一次超时，重传后成功 */
static int t02_retry_once(void)
{
    ping_tracker_t t;
    uint16_t seq = 0;
    frame_t rx;
    unsigned retries = 0;

    ping_tracker_init(&t, 10);
    ping_tracker_set_max_retries(&t, 2);
    CHECK(ping_start(&t, 0, &seq) == 0 && seq == 10);
    CHECK(ping_check(&t, 99, NULL) == PING_TRACKER_RESULT_WAIT);
    CHECK(ping_check(&t, 100, NULL) == PING_TRACKER_RESULT_RETRY);
    retries++;
    /* 同一时刻重复检查不会重复触发重传 */
    CHECK(ping_check(&t, 100, NULL) == PING_TRACKER_RESULT_WAIT);
    /* 重传后等待窗口从 100ms 起重新计时 */
    CHECK(ping_check(&t, 150, NULL) == PING_TRACKER_RESULT_WAIT);
    rx = make_pong(10);
    CHECK(ping_check(&t, 180, &rx) == PING_TRACKER_RESULT_SUCCESS);
    CHECK(retries == 1);
    return 1;
}

/* 03 第二次重传后成功 */
static int t03_retry_twice(void)
{
    ping_tracker_t t;
    uint16_t seq = 0;
    frame_t rx;
    unsigned retries = 0;

    ping_tracker_init(&t, 10);
    ping_tracker_set_max_retries(&t, 2);
    CHECK(ping_start(&t, 0, &seq) == 0 && seq == 10);
    CHECK(ping_check(&t, 100, NULL) == PING_TRACKER_RESULT_RETRY);
    retries++;
    CHECK(ping_check(&t, 199, NULL) == PING_TRACKER_RESULT_WAIT);
    CHECK(ping_check(&t, 200, NULL) == PING_TRACKER_RESULT_RETRY);
    retries++;
    CHECK(ping_check(&t, 250, NULL) == PING_TRACKER_RESULT_WAIT);
    CHECK(ping_check(&t, 299, NULL) == PING_TRACKER_RESULT_WAIT);
    rx = make_pong(10);
    CHECK(ping_check(&t, 300, &rx) == PING_TRACKER_RESULT_TIMEOUT); /* 达到 100ms 超时优先 */
    CHECK(retries == 2);

    /* 同一流程在窗口内收到响应则成功 */
    ping_tracker_init(&t, 10);
    ping_tracker_set_max_retries(&t, 2);
    CHECK(ping_start(&t, 0, &seq) == 0);
    CHECK(ping_check(&t, 100, NULL) == PING_TRACKER_RESULT_RETRY);
    CHECK(ping_check(&t, 200, NULL) == PING_TRACKER_RESULT_RETRY);
    CHECK(ping_check(&t, 299, &rx) == PING_TRACKER_RESULT_SUCCESS);
    return 1;
}

/* 04 所有响应均丢失：发送 3 次，最终超时 */
static int t04_all_lost(void)
{
    ping_tracker_t t;
    uint16_t seq = 0;
    unsigned retries = 0;
    unsigned timeouts = 0;

    ping_tracker_init(&t, 10);
    ping_tracker_set_max_retries(&t, 2);
    CHECK(ping_start(&t, 0, &seq) == 0 && seq == 10);
    CHECK(ping_check(&t, 100, NULL) == PING_TRACKER_RESULT_RETRY);
    retries++;
    CHECK(ping_check(&t, 200, NULL) == PING_TRACKER_RESULT_RETRY);
    retries++;
    CHECK(ping_check(&t, 299, NULL) == PING_TRACKER_RESULT_WAIT);
    CHECK(ping_check(&t, 300, NULL) == PING_TRACKER_RESULT_TIMEOUT);
    timeouts++;
    /* 1 次首次发送 + 2 次重传 = 共 3 次发送；重传通知 2 次 + 最终超时 1 次 */
    CHECK(retries == 2 && timeouts == 1);
    return 1;
}

/* 05 重传过程中检查 SEQ：始终保持一致 */
static int t05_seq_stable(void)
{
    ping_tracker_t t;
    uint16_t seq = 0;
    frame_t wrong;
    frame_t ok;

    ping_tracker_init(&t, 0x1234);
    ping_tracker_set_max_retries(&t, 2);
    CHECK(ping_start(&t, 0, &seq) == 0 && seq == 0x1234);

    CHECK(ping_check(&t, 100, NULL) == PING_TRACKER_RESULT_RETRY);
    wrong = make_pong(0x1235);
    CHECK(ping_check(&t, 120, &wrong) == PING_TRACKER_RESULT_WAIT);
    ok = make_pong(0x1234);
    CHECK(ping_check(&t, 150, &ok) == PING_TRACKER_RESULT_SUCCESS);

    /* 下一次请求只递增 1，重传不会额外消耗序列号 */
    CHECK(ping_start(&t, 200, &seq) == 0 && seq == 0x1235);
    CHECK(ping_check(&t, 300, NULL) == PING_TRACKER_RESULT_RETRY);
    CHECK(ping_check(&t, 400, NULL) == PING_TRACKER_RESULT_RETRY);
    wrong = make_pong(0x1234);
    CHECK(ping_check(&t, 450, &wrong) == PING_TRACKER_RESULT_WAIT);
    ok = make_pong(0x1235); /* 两次重传后仍使用原 SEQ */
    CHECK(ping_check(&t, 480, &ok) == PING_TRACKER_RESULT_SUCCESS);
    return 1;
}

/* 06 重传过程中收到错误 SEQ：继续等待 */
static int t06_wrong_seq_keeps_waiting(void)
{
    ping_tracker_t t;
    uint16_t seq = 0;
    frame_t wrong;
    frame_t ok;

    ping_tracker_init(&t, 5);
    ping_tracker_set_max_retries(&t, 2);
    CHECK(ping_start(&t, 0, &seq) == 0 && seq == 5);

    CHECK(ping_check(&t, 100, NULL) == PING_TRACKER_RESULT_RETRY);
    wrong = make_pong(6);
    CHECK(ping_check(&t, 150, &wrong) == PING_TRACKER_RESULT_WAIT);
    CHECK(ping_check(&t, 199, NULL) == PING_TRACKER_RESULT_WAIT);
    /* 错误 SEQ 不重置超时计时：200ms 时第二次重传 */
    CHECK(ping_check(&t, 200, &wrong) == PING_TRACKER_RESULT_RETRY);
    CHECK(ping_check(&t, 200, NULL) == PING_TRACKER_RESULT_WAIT);
    ok = make_pong(5);
    CHECK(ping_check(&t, 250, &ok) == PING_TRACKER_RESULT_SUCCESS);
    return 1;
}

/* 07 重传过程中发起新请求：拒绝 */
static int t07_reject_new_request_during_retry(void)
{
    ping_tracker_t t;
    uint16_t seq = 0;
    uint16_t other = 0xBEEF;

    ping_tracker_init(&t, 0);
    ping_tracker_set_max_retries(&t, 2);
    CHECK(ping_start(&t, 0, &seq) == 0 && seq == 0);

    CHECK(ping_start(&t, 50, &other) == -1 && other == 0xBEEF);
    CHECK(ping_check(&t, 100, NULL) == PING_TRACKER_RESULT_RETRY);
    CHECK(ping_start(&t, 110, &other) == -1 && other == 0xBEEF);
    CHECK(ping_check(&t, 200, NULL) == PING_TRACKER_RESULT_RETRY);
    CHECK(ping_start(&t, 210, &other) == -1 && other == 0xBEEF);
    CHECK(ping_check(&t, 300, NULL) == PING_TRACKER_RESULT_TIMEOUT);
    CHECK(ping_start(&t, 310, &seq) == 0 && seq == 1);
    return 1;
}

/* 08 最终超时后再次检查：不重复上报失败 */
static int t08_timeout_reported_once(void)
{
    ping_tracker_t t;
    uint16_t seq = 0;
    frame_t rx;

    ping_tracker_init(&t, 20);
    ping_tracker_set_max_retries(&t, 2);
    CHECK(ping_start(&t, 0, &seq) == 0 && seq == 20);
    CHECK(ping_check(&t, 100, NULL) == PING_TRACKER_RESULT_RETRY);
    CHECK(ping_check(&t, 200, NULL) == PING_TRACKER_RESULT_RETRY);
    CHECK(ping_check(&t, 300, NULL) == PING_TRACKER_RESULT_TIMEOUT);
    CHECK(ping_check(&t, 300, NULL) == PING_TRACKER_RESULT_WAIT);
    CHECK(ping_check(&t, 301, NULL) == PING_TRACKER_RESULT_WAIT);
    rx = make_pong(20);
    CHECK(ping_check(&t, 305, &rx) == PING_TRACKER_RESULT_WAIT);
    CHECK(ping_check(&t, 1000, NULL) == PING_TRACKER_RESULT_WAIT);
    return 1;
}

/* 09 最终超时后发起新请求：SEQ 正常递增（含回绕） */
static int t09_new_request_after_timeout(void)
{
    ping_tracker_t t;
    uint16_t seq = 0;
    frame_t rx;

    ping_tracker_init(&t, 65535);
    ping_tracker_set_max_retries(&t, 2);
    CHECK(ping_start(&t, 0, &seq) == 0 && seq == 65535);
    CHECK(ping_check(&t, 100, NULL) == PING_TRACKER_RESULT_RETRY);
    CHECK(ping_check(&t, 200, NULL) == PING_TRACKER_RESULT_RETRY);
    CHECK(ping_check(&t, 300, NULL) == PING_TRACKER_RESULT_TIMEOUT);

    CHECK(ping_start(&t, 400, &seq) == 0 && seq == 0);
    rx = make_pong(0);
    CHECK(ping_check(&t, 450, &rx) == PING_TRACKER_RESULT_SUCCESS);

    CHECK(ping_start(&t, 500, &seq) == 0 && seq == 1);
    return 1;
}

/* 10 在同一时刻连续检查多次：不重复触发重传/超时 */
static int t10_repeated_checks_same_time(void)
{
    ping_tracker_t t;
    uint16_t seq = 0;
    unsigned retries = 0;
    unsigned timeouts = 0;
    unsigned i;

    ping_tracker_init(&t, 30);
    ping_tracker_set_max_retries(&t, 2);
    CHECK(ping_start(&t, 0, &seq) == 0 && seq == 30);

    for (i = 0; i < 5; i++) {
        int rc = ping_check(&t, 100, NULL);
        if (i == 0) {
            CHECK(rc == PING_TRACKER_RESULT_RETRY);
            retries++;
        } else {
            CHECK(rc == PING_TRACKER_RESULT_WAIT);
        }
    }
    for (i = 0; i < 5; i++) {
        int rc = ping_check(&t, 200, NULL);
        if (i == 0) {
            CHECK(rc == PING_TRACKER_RESULT_RETRY);
            retries++;
        } else {
            CHECK(rc == PING_TRACKER_RESULT_WAIT);
        }
    }
    for (i = 0; i < 5; i++) {
        int rc = ping_check(&t, 300, NULL);
        if (i == 0) {
            CHECK(rc == PING_TRACKER_RESULT_TIMEOUT);
            timeouts++;
        } else {
            CHECK(rc == PING_TRACKER_RESULT_WAIT);
        }
    }
    CHECK(retries == 2 && timeouts == 1);
    return 1;
}

/* 兼容性检查: 默认关闭重传时行为与旧版一致（首次 100ms 超时直接 -1） */
static int compat_retry_disabled(void)
{
    ping_tracker_t t;
    uint16_t seq = 0;

    ping_tracker_init(&t, 40);
    CHECK(ping_start(&t, 0, &seq) == 0 && seq == 40);
    CHECK(ping_check(&t, 99, NULL) == PING_TRACKER_RESULT_WAIT);
    CHECK(ping_check(&t, 100, NULL) == PING_TRACKER_RESULT_TIMEOUT);
    CHECK(ping_check(&t, 101, NULL) == PING_TRACKER_RESULT_WAIT);
    return 1;
}

int main(void)
{
    static const struct {
        const char *id;
        const char *name;
        int (*fn)(void);
    } cases[] = {
        {"01", "首次发送正常响应", t01_first_success},
        {"02", "第一次超时，重传后成功", t02_retry_once},
        {"03", "第二次重传后成功", t03_retry_twice},
        {"04", "所有响应均丢失，最终超时", t04_all_lost},
        {"05", "重传过程中检查SEQ始终保持一致", t05_seq_stable},
        {"06", "重传过程中收到错误SEQ继续等待", t06_wrong_seq_keeps_waiting},
        {"07", "重传过程中发起新请求被拒绝", t07_reject_new_request_during_retry},
        {"08", "最终超时后再次检查不重复上报", t08_timeout_reported_once},
        {"09", "最终超时后发起新请求SEQ正常递增", t09_new_request_after_timeout},
        {"10", "同一时刻连续检查多次不重复触发重传", t10_repeated_checks_same_time},
        {"--", "兼容: 默认关闭重传", compat_retry_disabled}
    };
    unsigned total = (unsigned)(sizeof cases / sizeof cases[0]);
    unsigned passed = 0;
    unsigned i;

    for (i = 0; i < total; i++) {
        int ok = cases[i].fn();
        printf("[%s] %s %s\n", ok ? "PASS" : "FAIL", cases[i].id, cases[i].name);
        passed += (unsigned)ok;
    }
    printf("%u passed, %u failed\n", passed, total - passed);
    return passed == total ? 0 : 1;
}

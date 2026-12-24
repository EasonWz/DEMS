/*
 * DEMS V0.2 Task 05-B - 接收端请求处理/去重测试（用例 11~15）。
 * 从仓库根目录编译运行:
 *   cc -std=c11 -O2 -Wall -Wextra -Icommon \
 *      common/request_handler.c tests/request_handler_test.c -o request_handler_test
 *   ./request_handler_test
 */
#include <stdio.h>
#include <string.h>

#include "request_handler.h"

#define CHECK(cond) do { \
    if (!(cond)) { \
        printf("  FAIL %s:%d: %s\n", __func__, __LINE__, #cond); \
        return 0; \
    } \
} while (0)

static frame_t make_request(uint8_t type, uint16_t seq, uint16_t len)
{
    frame_t f;
    memset(&f, 0, sizeof f);
    f.type = type;
    f.seq  = seq;
    f.len  = len;
    return f;
}

static int is_pong_for(const frame_t *resp, uint16_t seq)
{
    return resp->type == REQUEST_HANDLER_TYPE_PONG &&
           resp->seq == seq &&
           resp->len == 0U;
}

/* 11 首次收到请求：执行业务并回复 */
static int t11_first_request(void)
{
    request_handler_t h;
    frame_t req;
    frame_t resp;

    request_handler_init(&h);
    req = make_request(REQUEST_HANDLER_TYPE_PING, 10, 0);
    memset(&resp, 0xCC, sizeof resp);
    CHECK(request_handler_handle(&h, &req, &resp) == REQUEST_HANDLER_NEW);
    CHECK(h.business_count == 1U);
    CHECK(is_pong_for(&resp, 10));
    return 1;
}

/* 12 连续收到三次相同请求：执行 1 次，回复 3 次 */
static int t12_three_duplicates(void)
{
    request_handler_t h;
    frame_t req;
    frame_t resp;
    int i;

    request_handler_init(&h);
    req = make_request(REQUEST_HANDLER_TYPE_PING, 10, 0);
    for (i = 0; i < 3; i++) {
        memset(&resp, 0xCC, sizeof resp);
        if (i == 0) {
            CHECK(request_handler_handle(&h, &req, &resp) == REQUEST_HANDLER_NEW);
        } else {
            CHECK(request_handler_handle(&h, &req, &resp) == REQUEST_HANDLER_DUPLICATE);
        }
        /* 每一次都必须给出正确响应 */
        CHECK(is_pong_for(&resp, 10));
        CHECK(h.business_count == 1U);
    }
    return 1;
}

/* 13 连续收到不同 SEQ 的请求：分别执行 */
static int t13_different_seq(void)
{
    request_handler_t h;
    frame_t resp;
    unsigned i;
    const uint16_t seqs[3] = {10, 11, 12};

    request_handler_init(&h);
    for (i = 0; i < 3; i++) {
        frame_t req = make_request(REQUEST_HANDLER_TYPE_PING, seqs[i], 0);
        memset(&resp, 0xCC, sizeof resp);
        CHECK(request_handler_handle(&h, &req, &resp) == REQUEST_HANDLER_NEW);
        CHECK(is_pong_for(&resp, seqs[i]));
        CHECK(h.business_count == i + 1U);
    }
    /* 重复最后一次请求仍然去重 */
    {
        frame_t req = make_request(REQUEST_HANDLER_TYPE_PING, 12, 0);
        CHECK(request_handler_handle(&h, &req, &resp) == REQUEST_HANDLER_DUPLICATE);
        CHECK(is_pong_for(&resp, 12));
        CHECK(h.business_count == 3U);
    }
    return 1;
}

/* 14 SEQ 从 65535 回绕至 0：正常处理新请求 */
static int t14_seq_wrap(void)
{
    request_handler_t h;
    frame_t req;
    frame_t resp;

    request_handler_init(&h);

    req = make_request(REQUEST_HANDLER_TYPE_PING, 65535, 0);
    CHECK(request_handler_handle(&h, &req, &resp) == REQUEST_HANDLER_NEW);
    CHECK(is_pong_for(&resp, 65535));
    CHECK(h.business_count == 1U);

    CHECK(request_handler_handle(&h, &req, &resp) == REQUEST_HANDLER_DUPLICATE);
    CHECK(h.business_count == 1U);

    req = make_request(REQUEST_HANDLER_TYPE_PING, 0, 0);
    CHECK(request_handler_handle(&h, &req, &resp) == REQUEST_HANDLER_NEW);
    CHECK(is_pong_for(&resp, 0));
    CHECK(h.business_count == 2U);

    CHECK(request_handler_handle(&h, &req, &resp) == REQUEST_HANDLER_DUPLICATE);
    CHECK(h.business_count == 2U);

    /* 全新实例首条请求 SEQ=0 也不能被误判为重复 */
    {
        request_handler_t fresh;
        request_handler_init(&fresh);
        req = make_request(REQUEST_HANDLER_TYPE_PING, 0, 0);
        CHECK(request_handler_handle(&fresh, &req, &resp) == REQUEST_HANDLER_NEW);
        CHECK(fresh.business_count == 1U && is_pong_for(&resp, 0));
    }
    return 1;
}

/* 15 多实例独立运行：去重记录互不影响 */
static int t15_multiple_instances(void)
{
    request_handler_t h1;
    request_handler_t h2;
    frame_t req100;
    frame_t req101;
    frame_t resp1;
    frame_t resp2;

    request_handler_init(&h1);
    request_handler_init(&h2);
    req100 = make_request(REQUEST_HANDLER_TYPE_PING, 100, 0);
    req101 = make_request(REQUEST_HANDLER_TYPE_PING, 101, 0);

    /* 相同 SEQ 在两个实例中都是首次请求 */
    CHECK(request_handler_handle(&h1, &req100, &resp1) == REQUEST_HANDLER_NEW);
    CHECK(request_handler_handle(&h2, &req100, &resp2) == REQUEST_HANDLER_NEW);
    CHECK(h1.business_count == 1U && h2.business_count == 1U);
    CHECK(is_pong_for(&resp1, 100) && is_pong_for(&resp2, 100));

    /* 各自的重复请求互不影响 */
    CHECK(request_handler_handle(&h1, &req100, &resp1) == REQUEST_HANDLER_DUPLICATE);
    CHECK(request_handler_handle(&h2, &req100, &resp2) == REQUEST_HANDLER_DUPLICATE);
    CHECK(h1.business_count == 1U && h2.business_count == 1U);

    /* 一个新请求只更新对应实例 */
    CHECK(request_handler_handle(&h1, &req101, &resp1) == REQUEST_HANDLER_NEW);
    CHECK(request_handler_handle(&h2, &req100, &resp2) == REQUEST_HANDLER_DUPLICATE);
    CHECK(h1.business_count == 2U && h2.business_count == 1U);
    CHECK(is_pong_for(&resp1, 101) && is_pong_for(&resp2, 100));
    return 1;
}

/* 附加检查: 非 PING 请求/非法参数被忽略且不修改响应 */
static int extra_ignored_requests(void)
{
    request_handler_t h;
    frame_t req;
    frame_t resp;
    frame_t sentinel;

    request_handler_init(&h);
    memset(&sentinel, 0x5A, sizeof sentinel);
    resp = sentinel;

    req = make_request(REQUEST_HANDLER_TYPE_PONG, 1, 0);
    CHECK(request_handler_handle(&h, &req, &resp) == REQUEST_HANDLER_IGNORED);
    CHECK(memcmp(&resp, &sentinel, sizeof resp) == 0);

    req = make_request(REQUEST_HANDLER_TYPE_PING, 1, 1); /* PING 带载荷非法 */
    CHECK(request_handler_handle(&h, &req, &resp) == REQUEST_HANDLER_IGNORED);
    CHECK(memcmp(&resp, &sentinel, sizeof resp) == 0);
    CHECK(h.business_count == 0U);

    CHECK(request_handler_handle(NULL, &req, &resp) == REQUEST_HANDLER_IGNORED);
    CHECK(request_handler_handle(&h, NULL, &resp) == REQUEST_HANDLER_IGNORED);
    CHECK(request_handler_handle(&h, &req, NULL) == REQUEST_HANDLER_IGNORED);
    return 1;
}

int main(void)
{
    static const struct {
        const char *id;
        const char *name;
        int (*fn)(void);
    } cases[] = {
        {"11", "首次收到请求执行业务并回复", t11_first_request},
        {"12", "连续收到三次相同请求执行1次回复3次", t12_three_duplicates},
        {"13", "连续收到不同SEQ的请求分别执行", t13_different_seq},
        {"14", "SEQ从65535回绕至0正常处理新请求", t14_seq_wrap},
        {"15", "多实例独立运行去重记录互不影响", t15_multiple_instances},
        {"--", "附加: 非PING请求与非法参数被忽略", extra_ignored_requests}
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

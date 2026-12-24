/*
 * DEMS V0.2 Task 05 - 双端通信模拟测试（用例 16~18）。
 * 使用真实的 frame_encode / frame_decoder / ping_tracker / request_handler，
 * 在内存中模拟串口收发并注入丢包故障。
 *
 * 从仓库根目录编译运行:
 *   cc -std=c11 -O2 -Wall -Wextra -Icommon \
 *      common/frame.c common/frame_decoder.c common/ping_tracker.c \
 *      common/request_handler.c tests/comm_sim_test.c -o comm_sim_test
 *   ./comm_sim_test
 */
#include <stdio.h>
#include <string.h>

#include "frame.h"
#include "frame_decoder.h"
#include "ping_tracker.h"
#include "request_handler.h"

#define PING_TYPE  PING_TRACKER_TYPE_PING
#define PONG_TYPE  PING_TRACKER_TYPE_PONG

#define CHECK(cond) do { \
    if (!(cond)) { \
        printf("  FAIL %s:%d: %s\n", __func__, __LINE__, #cond); \
        return 0; \
    } \
} while (0)

typedef struct {
    ping_tracker_t tracker;      /* 发送端请求跟踪器 */
    frame_decoder_t tx_decoder;  /* 发送端响应解码器 */
    frame_decoder_t rx_decoder;  /* 接收端请求解码器 */
    request_handler_t handler;   /* 接收端请求处理器 */
    unsigned tx_frames;          /* 上层实际发送 PING 的次数 */
    uint16_t tx_seqs[8];         /* 每次发送使用的 SEQ */
    unsigned replies;            /* 接收端生成响应的次数 */
} sim_t;

static void sim_init(sim_t *s, uint16_t first_seq)
{
    memset(s, 0, sizeof *s);
    ping_tracker_init(&s->tracker, first_seq);
    ping_tracker_set_max_retries(&s->tracker, 2);
    frame_decoder_init(&s->tx_decoder);
    frame_decoder_init(&s->rx_decoder);
    request_handler_init(&s->handler);
}

/* 逐字节送入解码器，返回完整帧数量；解析错误返回 -1 */
static int decode_wire(frame_decoder_t *d, const uint8_t *wire, size_t len,
                       frame_t *out)
{
    int count = 0;
    size_t i;

    for (i = 0; i < len; i++) {
        int rc = frame_decode_byte(d, wire[i], out);
        if (rc == FRAME_DECODER_FRAME_READY) {
            count++;
        } else if (rc < 0) {
            return -1;
        }
    }
    return count;
}

/* 模拟上层发送一帧 PING（记录发送次数与 SEQ），返回编码后长度 */
static int encode_ping(sim_t *s, uint16_t seq, uint8_t *wire, size_t cap)
{
    if (s->tx_frames >= 8U) {
        return -1;
    }
    s->tx_seqs[s->tx_frames++] = seq;
    return frame_encode(PING_TYPE, seq, NULL, 0, wire, cap);
}

/*
 * 把一帧 PING 交给接收端：解码 -> 业务处理 -> 编码响应。
 * 返回响应帧长度；被忽略/无响应返回 0；错误返回 -1。
 * 注意：本函数不把响应送回发送端，由测试决定是否注入"丢弃响应"。
 */
static int receiver_process(sim_t *s, const uint8_t *wire, size_t len,
                            uint8_t *resp_wire, size_t resp_cap)
{
    frame_t req;
    frame_t resp;
    int got;
    int rc;
    int n;

    memset(&req, 0, sizeof req);
    got = decode_wire(&s->rx_decoder, wire, len, &req);
    if (got != 1) {
        return -1;
    }

    rc = request_handler_handle(&s->handler, &req, &resp);
    if (rc < 0) {
        return 0;
    }

    s->replies++;
    n = frame_encode(resp.type, resp.seq,
                     resp.len > 0U ? resp.payload : NULL,
                     resp.len, resp_wire, resp_cap);
    return n;
}

/* 把响应帧字节送入发送端解码器，返回完整帧数量（期望 1），错误返回 -1 */
static int sender_receive(sim_t *s, const uint8_t *wire, size_t len,
                          frame_t *rx)
{
    memset(rx, 0, sizeof *rx);
    return decode_wire(&s->tx_decoder, wire, len, rx);
}

/* 16 丢弃第一次请求：重传恢复 */
static int t16_drop_first_request(void)
{
    sim_t s;
    uint16_t seq = 0;
    frame_t rx;
    uint8_t wire[32];
    uint8_t resp[32];
    int n;
    int nresp;

    sim_init(&s, 10);

    /* 0ms: 首次发送 SEQ=10，故障注入: 请求丢失（不交给接收端） */
    CHECK(ping_start(&s.tracker, 0, &seq) == 0 && seq == 10);
    n = encode_ping(&s, seq, wire, sizeof wire);
    CHECK(n == (int)FRAME_MIN_SIZE);

    /* 100ms: 第一次等待超时，上层收到重传通知 */
    CHECK(ping_check(&s.tracker, 100, NULL) == PING_TRACKER_RESULT_RETRY);

    /* 立即重传，SEQ 不变，这次请求正常到达接收端 */
    n = encode_ping(&s, seq, wire, sizeof wire);
    CHECK(n == (int)FRAME_MIN_SIZE);
    nresp = receiver_process(&s, wire, (size_t)n, resp, sizeof resp);
    CHECK(nresp == (int)FRAME_MIN_SIZE);
    CHECK(s.handler.business_count == 1U);

    /* 响应送回发送端 */
    CHECK(sender_receive(&s, resp, (size_t)nresp, &rx) == 1);
    CHECK(ping_check(&s.tracker, 100, &rx) == PING_TRACKER_RESULT_SUCCESS);

    CHECK(s.tx_frames == 2U);
    CHECK(s.tx_seqs[0] == 10U && s.tx_seqs[1] == 10U);
    CHECK(s.handler.business_count == 1U);
    CHECK(rx.type == PONG_TYPE && rx.seq == 10U && rx.len == 0U);
    return 1;
}

/* 17 丢弃第一次响应：重传恢复，业务只执行一次（重点） */
static int t17_drop_first_response(void)
{
    sim_t s;
    uint16_t seq = 0;
    frame_t rx;
    uint8_t wire[32];
    uint8_t resp[32];
    int n;
    int nresp;

    sim_init(&s, 20);

    /* 0ms: 首次发送 SEQ=20，接收端正常处理并生成响应 */
    CHECK(ping_start(&s.tracker, 0, &seq) == 0 && seq == 20);
    n = encode_ping(&s, seq, wire, sizeof wire);
    CHECK(n == (int)FRAME_MIN_SIZE);
    nresp = receiver_process(&s, wire, (size_t)n, resp, sizeof resp);
    CHECK(nresp == (int)FRAME_MIN_SIZE);
    CHECK(s.handler.business_count == 1U);
    CHECK(s.replies == 1U);
    /* 故障注入: 丢弃第一次响应，不送入发送端 */

    /* 100ms: 发送端超时并要求重传 */
    CHECK(ping_check(&s.tracker, 100, NULL) == PING_TRACKER_RESULT_RETRY);
    n = encode_ping(&s, seq, wire, sizeof wire);
    CHECK(n == (int)FRAME_MIN_SIZE);

    /* 接收端收到相同 SEQ 的重复请求：不重复执行业务，但仍然回复 */
    nresp = receiver_process(&s, wire, (size_t)n, resp, sizeof resp);
    CHECK(nresp == (int)FRAME_MIN_SIZE);
    CHECK(s.handler.business_count == 1U);
    CHECK(s.replies == 2U);

    /* 这次响应正常到达发送端 */
    CHECK(sender_receive(&s, resp, (size_t)nresp, &rx) == 1);
    CHECK(ping_check(&s.tracker, 101, &rx) == PING_TRACKER_RESULT_SUCCESS);

    CHECK(s.tx_frames == 2U);
    CHECK(s.tx_seqs[0] == 20U && s.tx_seqs[1] == 20U);
    CHECK(s.handler.business_count == 1U);
    CHECK(rx.type == PONG_TYPE && rx.seq == 20U && rx.len == 0U);
    return 1;
}

/* 18 丢弃全部响应：发送端最终超时，接收端业务只执行一次（重点） */
static int t18_drop_all_responses(void)
{
    sim_t s;
    uint16_t seq = 0;
    uint8_t wire[32];
    uint8_t resp[32];
    int n;
    int nresp;

    sim_init(&s, 30);

    /* 0ms: 首次发送 → 接收端执行业务（计数 1），响应丢弃 */
    CHECK(ping_start(&s.tracker, 0, &seq) == 0 && seq == 30);
    n = encode_ping(&s, seq, wire, sizeof wire);
    CHECK(n == (int)FRAME_MIN_SIZE);
    nresp = receiver_process(&s, wire, (size_t)n, resp, sizeof resp);
    CHECK(nresp == (int)FRAME_MIN_SIZE);
    CHECK(s.handler.business_count == 1U);

    /* 100ms: 重传 1 → 接收端识别为重复请求，业务计数保持 1，响应丢弃 */
    CHECK(ping_check(&s.tracker, 100, NULL) == PING_TRACKER_RESULT_RETRY);
    n = encode_ping(&s, seq, wire, sizeof wire);
    CHECK(n == (int)FRAME_MIN_SIZE);
    nresp = receiver_process(&s, wire, (size_t)n, resp, sizeof resp);
    CHECK(nresp == (int)FRAME_MIN_SIZE);
    CHECK(s.handler.business_count == 1U);

    /* 200ms: 重传 2 → 仍为重复请求，响应丢弃 */
    CHECK(ping_check(&s.tracker, 200, NULL) == PING_TRACKER_RESULT_RETRY);
    n = encode_ping(&s, seq, wire, sizeof wire);
    CHECK(n == (int)FRAME_MIN_SIZE);
    nresp = receiver_process(&s, wire, (size_t)n, resp, sizeof resp);
    CHECK(nresp == (int)FRAME_MIN_SIZE);
    CHECK(s.handler.business_count == 1U);

    /* 300ms: 发送端最终超时，且只上报一次 */
    CHECK(ping_check(&s.tracker, 299, NULL) == PING_TRACKER_RESULT_WAIT);
    CHECK(ping_check(&s.tracker, 300, NULL) == PING_TRACKER_RESULT_TIMEOUT);
    CHECK(ping_check(&s.tracker, 301, NULL) == PING_TRACKER_RESULT_WAIT);

    CHECK(s.tx_frames == 3U); /* 首次 + 2 次重传 */
    CHECK(s.tx_seqs[0] == 30U && s.tx_seqs[1] == 30U && s.tx_seqs[2] == 30U);
    CHECK(s.replies == 3U);   /* 每次相同请求都应回复，共 3 次 */
    CHECK(s.handler.business_count == 1U); /* 业务只执行 1 次 */
    return 1;
}

int main(void)
{
    static const struct {
        const char *id;
        const char *name;
        int (*fn)(void);
    } cases[] = {
        {"16", "丢弃第一次请求: 重传恢复", t16_drop_first_request},
        {"17", "丢弃第一次响应: 重传恢复且业务只执行一次", t17_drop_first_response},
        {"18", "丢弃全部响应: 发送端最终超时且业务只执行一次", t18_drop_all_responses}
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

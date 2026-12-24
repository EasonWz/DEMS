#include <stddef.h>

#include "ping_tracker.h"

void ping_tracker_init(ping_tracker_t *t, uint16_t first_seq)
{
    if (t == NULL) {
        return;
    }

    t->state       = PING_TRACKER_STATE_IDLE;
    t->current_seq = 0U;
    t->next_seq    = first_seq;
    t->start_ms    = 0U;
}

int ping_start(ping_tracker_t *t, uint64_t now_ms, uint16_t *seq_out)
{
    if (t == NULL || seq_out == NULL) {
        return -1;
    }
    if (t->state != PING_TRACKER_STATE_IDLE) {
        /* 上一次请求尚未结束，拒绝新请求，且不消耗序列号 */
        return -1;
    }

    t->current_seq = t->next_seq;
    t->next_seq    = (uint16_t)(t->next_seq + 1U); /* 65535 之后自然回绕到 0 */
    t->start_ms    = now_ms;
    t->state       = PING_TRACKER_STATE_WAIT;
    *seq_out       = t->current_seq;

    return 0;
}

int ping_check(ping_tracker_t *t, uint64_t now_ms, const frame_t *rx)
{
    if (t == NULL) {
        return 0;
    }
    if (t->state != PING_TRACKER_STATE_WAIT) {
        /* 当前没有等待中的请求：忽略（含重复响应、重复超时检查） */
        return 0;
    }

    /* 超时判断优先：等待达到 100ms 即超时 */
    if ((uint64_t)(now_ms - t->start_ms) >= (uint64_t)PING_TRACKER_TIMEOUT_MS) {
        t->state = PING_TRACKER_STATE_IDLE;
        return -1;
    }

    /* rx == NULL 或无匹配响应：继续等待，且不改变起始时刻 */
    if (rx == NULL) {
        return 0;
    }

    if (rx->type == (uint8_t)PING_TRACKER_TYPE_PONG &&
        rx->seq  == t->current_seq &&
        rx->len  == 0U) {
        t->state = PING_TRACKER_STATE_IDLE;
        return 1;
    }

    /* 无关报文（类型/序列号/LEN 不匹配）：忽略并继续等待 */
    return 0;
}

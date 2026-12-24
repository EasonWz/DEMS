#include <stddef.h>

#include "ping_tracker.h"

void ping_tracker_init(ping_tracker_t *t, uint16_t first_seq)
{
    if (t == NULL) {
        return;
    }

    t->state        = PING_TRACKER_STATE_IDLE;
    t->current_seq  = 0U;
    t->next_seq     = first_seq;
    t->start_ms     = 0U;
    t->max_retries  = (uint8_t)PING_TRACKER_DEFAULT_MAX_RETRIES;
    t->retries_used = 0U;
}

void ping_tracker_set_max_retries(ping_tracker_t *t, uint8_t max_retries)
{
    if (t == NULL) {
        return;
    }
    t->max_retries = max_retries;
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

    t->current_seq  = t->next_seq;
    t->next_seq     = (uint16_t)(t->next_seq + 1U); /* 65535 之后自然回绕到 0 */
    t->start_ms     = now_ms;
    t->retries_used = 0U;
    t->state        = PING_TRACKER_STATE_WAIT;
    *seq_out        = t->current_seq;

    return 0;
}

int ping_check(ping_tracker_t *t, uint64_t now_ms, const frame_t *rx)
{
    if (t == NULL) {
        return PING_TRACKER_RESULT_WAIT;
    }
    if (t->state != PING_TRACKER_STATE_WAIT) {
        /* 当前没有等待中的请求：忽略（含重复响应、重复超时检查） */
        return PING_TRACKER_RESULT_WAIT;
    }

    /* 超时判断优先：当前等待窗口达到 100ms */
    if ((uint64_t)(now_ms - t->start_ms) >= (uint64_t)PING_TRACKER_TIMEOUT_MS) {
        if (t->retries_used < t->max_retries) {
            /* 还有重传机会：立即重传，新的等待窗口从当前时刻开始 */
            t->retries_used++;
            t->start_ms = now_ms;
            return PING_TRACKER_RESULT_RETRY;
        }

        /* 重传次数已用尽，本次请求最终失败 */
        t->state = PING_TRACKER_STATE_IDLE;
        return PING_TRACKER_RESULT_TIMEOUT;
    }

    /* 尚未超时：检查是否有匹配的响应 */
    if (rx == NULL) {
        return PING_TRACKER_RESULT_WAIT;
    }

    if (rx->type == (uint8_t)PING_TRACKER_TYPE_PONG &&
        rx->seq  == t->current_seq &&
        rx->len  == 0U) {
        t->state = PING_TRACKER_STATE_IDLE;
        return PING_TRACKER_RESULT_SUCCESS;
    }

    /* 无关报文（类型/序列号/LEN 不匹配）：忽略并继续等待，不重置计时 */
    return PING_TRACKER_RESULT_WAIT;
}

#ifndef PING_TRACKER_H
#define PING_TRACKER_H

#include <stdint.h>

#include "frame_decoder.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 二进制协议消息类型（与 frame 编解码测试向量一致） */
#define PING_TRACKER_TYPE_PING   0x01U
#define PING_TRACKER_TYPE_PONG   0x02U

/* 固定响应超时时间（毫秒） */
#define PING_TRACKER_TIMEOUT_MS  100U

/* 请求跟踪器状态 */
typedef enum {
    PING_TRACKER_STATE_IDLE = 0, /* 空闲：可以开始新请求 */
    PING_TRACKER_STATE_WAIT      /* 等待响应：已发出请求，尚未超时或匹配成功 */
} ping_tracker_state_t;

/*
 * 请求跟踪器实例：所有状态保存在实例内，不使用全局变量与动态内存，
 * 不依赖操作系统，当前时间由调用者通过 now_ms 传入。
 * 同一时刻只允许存在一个等待响应的请求。
 */
typedef struct {
    ping_tracker_state_t state;       /* 当前状态 */
    uint16_t current_seq;             /* 正在等待响应的请求序列号 */
    uint16_t next_seq;                /* 下一条请求将使用的序列号 */
    uint64_t start_ms;                /* 当前请求的开始时刻（毫秒） */
} ping_tracker_t;

/**
 * @brief  初始化请求跟踪器
 * @param  t          跟踪器实例，为 NULL 时忽略
 * @param  first_seq  第一条请求使用的序列号
 */
void ping_tracker_init(ping_tracker_t *t, uint16_t first_seq);

/**
 * @brief  开始一次请求
 * @param  t        跟踪器实例
 * @param  now_ms   当前时刻（毫秒）
 * @param  seq_out  输出本次请求的序列号
 * @retval 0   成功开始一次请求；序列号在成功后自动递增（65535 之后回到 0）
 * @retval -1  上一次请求尚未结束（或参数非法），拒绝新请求
 */
int ping_start(ping_tracker_t *t, uint64_t now_ms, uint16_t *seq_out);

/**
 * @brief  检查响应及超时（超时判定优先于响应匹配）
 * @param  t       跟踪器实例
 * @param  now_ms  当前时刻（毫秒）
 * @param  rx      已通过解码器校验的完整报文；为 NULL 表示当前未收到报文
 * @retval 0   继续等待、忽略无关消息，或当前没有进行中的请求
 * @retval 1   收到匹配响应（TYPE=PONG、SEQ 匹配、LEN=0），本次请求结束
 * @retval -1  等待时间达到 100ms，本次请求超时并结束
 *
 * 说明:
 *   - 等待时间达到 PING_TRACKER_TIMEOUT_MS（>=100ms）即判定超时，即使
 *     同时有匹配响应也按超时处理；
 *   - 无关报文（类型不符、序列号不符、LEN 非 0）不会结束请求，也不会
 *     重置超时计时；
 *   - 请求结束后（匹配成功或超时）状态回到 IDLE，重复响应不会再次报告
 *     成功，超时也只会报告一次。
 */
int ping_check(ping_tracker_t *t, uint64_t now_ms, const frame_t *rx);

#ifdef __cplusplus
}
#endif

#endif /* PING_TRACKER_H */

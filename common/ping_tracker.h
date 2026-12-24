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

/* 单次响应超时时间（毫秒） */
#define PING_TRACKER_TIMEOUT_MS  100U

/* 默认最大重传次数：0 表示关闭重传，保持与 V0.1 行为兼容 */
#define PING_TRACKER_DEFAULT_MAX_RETRIES 0U

/* ping_check 返回值约定 */
#define PING_TRACKER_RESULT_WAIT       0  /* 继续等待 / 忽略无关消息 / 当前无请求 */
#define PING_TRACKER_RESULT_SUCCESS    1  /* 匹配响应，本次请求成功结束 */
#define PING_TRACKER_RESULT_RETRY      2  /* 单次等待超时，需要重传（SEQ 保持不变） */
#define PING_TRACKER_RESULT_TIMEOUT  (-1) /* 重传次数用尽后的最终超时 */

/* 请求跟踪器状态 */
typedef enum {
    PING_TRACKER_STATE_IDLE = 0, /* 空闲：可以开始新请求 */
    PING_TRACKER_STATE_WAIT      /* 等待响应：已发出请求，尚未超时或匹配成功 */
} ping_tracker_state_t;

/*
 * 请求跟踪器实例：所有状态保存在实例内，不使用全局变量与动态内存，
 * 不依赖操作系统，当前时间由调用者通过 now_ms 传入。
 * 同一时刻只允许存在一个等待响应的请求。
 *
 * 重传机制:
 *   - max_retries 表示最大重传次数（0 表示关闭重传，最大发送 1 次）；
 *   - 每次等待达到 PING_TRACKER_TIMEOUT_MS（100ms）时：
 *       * 若已重传次数 < max_retries，则返回 RETRY，并从当前时刻开始
 *         新的 100ms 等待窗口（上层收到 RETRY 后应立即发送重传帧）；
 *       * 否则返回 TIMEOUT，本次请求最终失败并回到 IDLE；
 *   - 重传期间序列号 current_seq 保持不变；每次超时检查最多产生一次
 *     RETRY/TIMEOUT（同一时刻重复调用不会重复触发）。
 */
typedef struct {
    ping_tracker_state_t state;       /* 当前状态 */
    uint16_t current_seq;             /* 本次请求序列号（重传期间不变） */
    uint16_t next_seq;                /* 下一条新请求将使用的序列号 */
    uint64_t start_ms;                /* 当前等待窗口的起始时刻（毫秒） */
    uint8_t  max_retries;             /* 允许的最大重传次数（0=关闭重传） */
    uint8_t  retries_used;            /* 本次请求已重传的次数 */
} ping_tracker_t;

/**
 * @brief  初始化请求跟踪器（默认关闭重传，最大重传次数为 0）
 * @param  t         跟踪器实例，为 NULL 时忽略
 * @param  first_seq 第一条请求使用的序列号
 */
void ping_tracker_init(ping_tracker_t *t, uint16_t first_seq);

/**
 * @brief  设置最大重传次数（建议在 ping_start 之前调用）
 * @param  t           跟踪器实例，为 NULL 时忽略
 * @param  max_retries 最大重传次数（如 2 表示首次发送 + 最多 2 次重传 = 最多 3 次发送）
 *
 * 关闭重传（max_retries=0）时行为与旧版一致：首次等待 100ms 超时即返回 TIMEOUT。
 */
void ping_tracker_set_max_retries(ping_tracker_t *t, uint8_t max_retries);

/**
 * @brief  开始一次请求
 * @param  t        跟踪器实例
 * @param  now_ms   当前时刻（毫秒）
 * @param  seq_out  输出本次请求的序列号
 * @retval 0   成功开始一次请求；序列号在成功后自动递增（65535 之后回到 0）
 * @retval -1  上一次请求尚未结束（或参数非法），拒绝新请求，不消耗序列号
 */
int ping_start(ping_tracker_t *t, uint64_t now_ms, uint16_t *seq_out);

/**
 * @brief  检查响应及超时（超时判定优先于响应匹配）
 * @param  t       跟踪器实例
 * @param  now_ms  当前时刻（毫秒）
 * @param  rx      已通过解码器校验的完整报文；为 NULL 表示当前未收到报文
 * @retval PING_TRACKER_RESULT_WAIT     继续等待 / 忽略无关消息 / 当前没有请求
 * @retval PING_TRACKER_RESULT_SUCCESS  收到匹配响应（TYPE=PONG、SEQ 匹配、LEN=0）
 * @retval PING_TRACKER_RESULT_RETRY    本次等待达到 100ms，需要立即重传（SEQ 不变）
 * @retval PING_TRACKER_RESULT_TIMEOUT  重传次数已用尽，本次请求最终超时
 *
 * 说明:
 *   - 等待时间达到 PING_TRACKER_TIMEOUT_MS（>=100ms）即判定超时，即使
 *     同一时刻有匹配响应也按超时/重传处理；
 *   - 无关报文（类型不符、序列号不符、LEN 非 0）不会结束请求，也不会
 *     重置超时计时或消耗重传次数；
 *   - 请求结束后（匹配成功或最终超时）状态回到 IDLE，重复响应不会再次
 *     报告成功，最终超时也只会报告一次。
 */
int ping_check(ping_tracker_t *t, uint64_t now_ms, const frame_t *rx);

#ifdef __cplusplus
}
#endif

#endif /* PING_TRACKER_H */

#ifndef REQUEST_HANDLER_H
#define REQUEST_HANDLER_H

#include <stdint.h>

#include "frame_decoder.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 二进制协议消息类型（与 frame 编解码测试向量一致） */
#define REQUEST_HANDLER_TYPE_PING  0x01U
#define REQUEST_HANDLER_TYPE_PONG  0x02U

/* request_handler_handle 返回值约定 */
#define REQUEST_HANDLER_NEW        1  /* 新请求：执行业务并填充响应 */
#define REQUEST_HANDLER_DUPLICATE  0  /* 重复请求：跳过业务，但仍填充响应 */
#define REQUEST_HANDLER_IGNORED  (-1) /* 非法参数或非 PING 请求，忽略，不修改响应 */

/*
 * 接收端请求处理 / 去重实例。
 *
 * 单主控、单请求顺序通信场景：只记录最近一次处理过的请求。
 *   - 首次收到某请求：执行业务（business_count 加 1），记录该请求，返回响应；
 *   - 再次收到与最近一次相同的请求（type 与 seq 均相同）：不执行业务，
 *     仍返回相同序列号的响应；
 *   - 收到新的请求（seq 不同）：执行业务，更新记录，返回响应。
 * 不使用全局变量与动态内存，不依赖操作系统，支持多实例。
 */
typedef struct {
    uint8_t  has_last;        /* 0=尚无记录, 1=已记录最近一次请求 */
    uint8_t  last_type;       /* 最近一次处理的请求类型 */
    uint16_t last_seq;        /* 最近一次处理的请求序列号 */
    uint32_t business_count;  /* 模拟业务执行次数（用于验证是否被重复执行） */
} request_handler_t;

/**
 * @brief  初始化接收端请求处理器（清空去重记录与业务计数）
 * @param  h 处理器实例，为 NULL 时忽略
 */
void request_handler_init(request_handler_t *h);

/**
 * @brief  处理一条已通过解码器校验的请求报文
 * @param  h        处理器实例
 * @param  request  收到的请求报文
 * @param  response 输出响应报文（仅返回 NEW/DUPLICATE 时填充，新请求与
 *                  重复请求都会生成响应，响应序列号与请求序列号一致）
 * @retval REQUEST_HANDLER_NEW        新请求：业务已执行，response 已填充
 * @retval REQUEST_HANDLER_DUPLICATE  重复请求：业务未执行，response 已填充
 * @retval REQUEST_HANDLER_IGNORED    非法参数或非 PING 请求，忽略且不修改 response
 *
 * 说明:
 *   - 仅处理 TYPE=PING 且 LEN=0 的请求，响应为 TYPE=PONG、SEQ 相同、LEN=0；
 *   - 去重依据为 (TYPE, SEQ)，只保留最近一次请求记录；
 *   - 业务动作以 business_count 自增模拟，便于验证重复请求不会重复执行。
 */
int request_handler_handle(request_handler_t *h, const frame_t *request,
                           frame_t *response);

#ifdef __cplusplus
}
#endif

#endif /* REQUEST_HANDLER_H */

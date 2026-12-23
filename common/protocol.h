#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * DEMS 简单文本协议（逐字节解析，平台无关，不依赖任何硬件/OS）：
 *   PING\n  (5 字节)
 *   PONG\n  (5 字节)
 */

/* 消息类型 */
typedef enum {
    PROTO_MSG_NONE = 0,   /* 尚未形成完整消息 / 已忽略的字节 */
    PROTO_MSG_PING,       /* 完整接收到 "PING\n" */
    PROTO_MSG_PONG,       /* 完整接收到 "PONG\n" */
    PROTO_MSG_INVALID     /* 检测到非法输入 */
} proto_msg_t;

/* 解析器有限状态机状态 */
typedef enum {
    PROTO_STATE_IDLE = 0,     /* 等待消息起始字符 'P' */
    PROTO_STATE_WAIT_I_OR_O,  /* 已收到 'P'，等待 'I' 或 'O' */
    PROTO_STATE_WAIT_N,       /* 等待 'N' */
    PROTO_STATE_WAIT_G,       /* 等待 'G' */
    PROTO_STATE_WAIT_LF,      /* 等待结束符 '\n' */
    PROTO_STATE_ERROR         /* 非法消息，丢弃到 '\n' 为止 */
} proto_state_t;

/*
 * 协议解析器实例。
 * 由调用者分配，不依赖全局变量，可同时创建多个实例。
 */
typedef struct {
    proto_state_t state;  /* 当前状态 */
    bool          is_pong; /* 候选消息标识: false=PING, true=PONG */
} protocol_parser_t;

/**
 * @brief  初始化解析器（回到 IDLE 状态）
 * @param  parser 解析器实例，为 NULL 时忽略
 */
void protocol_init(protocol_parser_t *parser);

/**
 * @brief  逐字节解析输入
 * @param  parser 解析器实例
 * @param  byte   输入字节（可来自 UART、TCP 或内存数组）
 * @retval PROTO_MSG_NONE    尚未形成完整消息
 * @retval PROTO_MSG_PING    完整识别到 PING\n
 * @retval PROTO_MSG_PONG    完整识别到 PONG\n
 * @retval PROTO_MSG_INVALID 检测到非法输入（在首个非法字节处返回；
 *                           此后剩余字节被丢弃直到 '\n'，不再重复报错）
 *
 * 非法输入处理:
 *   - 任何与当前期望字符不符的字节都会使解析器报 INVALID；
 *   - 若该字节是 '\n'，非法消息即结束，解析器回到 IDLE；
 *   - 否则解析器进入 ERROR 状态并丢弃后续字节，直到遇到 '\n' 才回到 IDLE，
 *     从而保证非法消息的剩余部分不会被误识别为合法消息；
 *   - IDLE 状态下单独出现的 '\n'（空行）被忽略，不报 INVALID。
 */
proto_msg_t protocol_parse_byte(protocol_parser_t *parser, uint8_t byte);

/**
 * @brief  复位解析器（丢弃当前未完成的消息，回到 IDLE 状态）
 * @param  parser 解析器实例，为 NULL 时忽略
 */
void protocol_reset(protocol_parser_t *parser);

#ifdef __cplusplus
}
#endif

#endif /* PROTOCOL_H */

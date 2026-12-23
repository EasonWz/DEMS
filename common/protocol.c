#include <stddef.h>

#include "protocol.h"

/*
 * 进入非法输入处理：
 *   - 若当前字节是 '\n'，该非法消息已结束，直接回到 IDLE；
 *   - 否则进入 ERROR 状态，丢弃后续字节直到 '\n'。
 * 返回 PROTO_MSG_INVALID，表示在此字节处检测到非法输入。
 */
static proto_msg_t protocol_enter_error(protocol_parser_t *parser, uint8_t byte)
{
    if (byte == (uint8_t)'\n') {
        parser->state = PROTO_STATE_IDLE;
    } else {
        parser->state = PROTO_STATE_ERROR;
    }
    parser->is_pong = false;
    return PROTO_MSG_INVALID;
}

void protocol_init(protocol_parser_t *parser)
{
    if (parser == NULL) {
        return;
    }
    parser->state   = PROTO_STATE_IDLE;
    parser->is_pong = false;
}

proto_msg_t protocol_parse_byte(protocol_parser_t *parser, uint8_t byte)
{
    if (parser == NULL) {
        return PROTO_MSG_NONE;
    }

    switch (parser->state) {
    case PROTO_STATE_IDLE:
        if (byte == (uint8_t)'P') {
            parser->is_pong = false;
            parser->state = PROTO_STATE_WAIT_I_OR_O;
            return PROTO_MSG_NONE;
        }
        if (byte == (uint8_t)'\n') {
            /* 空行，忽略 */
            return PROTO_MSG_NONE;
        }
        return protocol_enter_error(parser, byte);

    case PROTO_STATE_WAIT_I_OR_O:
        if (byte == (uint8_t)'I') {
            parser->is_pong = false;
            parser->state = PROTO_STATE_WAIT_N;
            return PROTO_MSG_NONE;
        }
        if (byte == (uint8_t)'O') {
            parser->is_pong = true;
            parser->state = PROTO_STATE_WAIT_N;
            return PROTO_MSG_NONE;
        }
        return protocol_enter_error(parser, byte);

    case PROTO_STATE_WAIT_N:
        if (byte == (uint8_t)'N') {
            parser->state = PROTO_STATE_WAIT_G;
            return PROTO_MSG_NONE;
        }
        return protocol_enter_error(parser, byte);

    case PROTO_STATE_WAIT_G:
        if (byte == (uint8_t)'G') {
            parser->state = PROTO_STATE_WAIT_LF;
            return PROTO_MSG_NONE;
        }
        return protocol_enter_error(parser, byte);

    case PROTO_STATE_WAIT_LF:
        if (byte == (uint8_t)'\n') {
            bool pong = parser->is_pong;
            parser->state   = PROTO_STATE_IDLE;
            parser->is_pong = false;
            return pong ? PROTO_MSG_PONG : PROTO_MSG_PING;
        }
        return protocol_enter_error(parser, byte);

    case PROTO_STATE_ERROR:
    default:
        /* 丢弃非法消息剩余部分，遇到 '\n' 结束 */
        if (byte == (uint8_t)'\n') {
            parser->state = PROTO_STATE_IDLE;
        }
        return PROTO_MSG_NONE;
    }
}

void protocol_reset(protocol_parser_t *parser)
{
    protocol_init(parser);
}

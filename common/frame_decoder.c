#include <string.h>

#include "frame_decoder.h"

#define HEADER_FIELD_SIZE  (FRAME_HEADER_SIZE - 2U)   /* VER..LEN，共 6 字节 */
#define FRAME_OVERHEAD     (FRAME_HEADER_SIZE + FRAME_CRC_SIZE) /* SOF..CRC 固定开销 10 字节 */

#define SOF1_BYTE          ((uint8_t)((FRAME_SOF >> 8) & 0xFFU)) /* 0xA5 */
#define SOF2_BYTE          ((uint8_t)(FRAME_SOF & 0xFFU))        /* 0x5A */

/* 候选帧评估结果（内部使用） */
typedef enum {
    CAND_NEED_MORE = 0,   /* 数据不足，仍需继续接收 */
    CAND_VALID,           /* 完整且 CRC 校验通过 */
    CAND_ERR_SOF,         /* SOF 第二字节不匹配（同步噪声） */
    CAND_ERR_VERSION,     /* 版本不支持 */
    CAND_ERR_LENGTH,      /* 载荷长度非法 */
    CAND_ERR_CRC          /* CRC 校验失败 */
} cand_status_t;

/*
 * 评估从 buf[start] 开始的候选帧（调用者保证 start < len）。
 * out 为 NULL 时仅返回状态。
 */
static cand_status_t candidate_check(const frame_decoder_t *decoder,
                                     uint16_t start,
                                     uint16_t *frame_len_out)
{
    const uint8_t *p = &decoder->buf[start];
    uint16_t avail = (uint16_t)(decoder->len - start);
    uint16_t payload_len;
    uint16_t frame_len;
    uint16_t crc_calc;
    uint16_t crc_rx;

    if (avail < 2U) {
        return CAND_NEED_MORE;
    }
    if (p[1] != SOF2_BYTE) {
        return CAND_ERR_SOF;
    }

    if (avail < 3U) {
        return CAND_NEED_MORE;
    }
    if (p[2] != (uint8_t)FRAME_VER) {
        return CAND_ERR_VERSION;
    }

    if (avail < (uint16_t)FRAME_HEADER_SIZE) {
        return CAND_NEED_MORE;
    }

    payload_len = (uint16_t)(((uint16_t)p[6] << 8) | (uint16_t)p[7]);
    if (payload_len > (uint16_t)FRAME_MAX_PAYLOAD) {
        return CAND_ERR_LENGTH;
    }

    frame_len = (uint16_t)((uint16_t)FRAME_OVERHEAD + payload_len);
    if (avail < frame_len) {
        return CAND_NEED_MORE;
    }

    /* CRC 覆盖 VER 到 PAYLOAD 的全部字节 */
    crc_calc = crc16_ccitt(&p[2], (size_t)HEADER_FIELD_SIZE + (size_t)payload_len);
    crc_rx = (uint16_t)(((uint16_t)p[FRAME_HEADER_SIZE + payload_len] << 8)
                        | (uint16_t)p[FRAME_HEADER_SIZE + payload_len + 1U]);
    if (crc_calc != crc_rx) {
        return CAND_ERR_CRC;
    }

    if (frame_len_out != NULL) {
        *frame_len_out = frame_len;
    }
    return CAND_VALID;
}

/* 从缓冲区头部丢弃 n 个字节，保留剩余字节 */
static void decoder_consume(frame_decoder_t *decoder, uint16_t n)
{
    if (n >= decoder->len) {
        decoder->len = 0U;
        return;
    }
    memmove(decoder->buf, &decoder->buf[n], (size_t)(decoder->len - n));
    decoder->len = (uint16_t)(decoder->len - n);
}

/*
 * 从 start 位置开始，在已接收字节中寻找下一个仍可能构成合法帧的
 * SOF 起点（0xA5），并丢弃其前面的字节。
 *   - 数据不足（NEED_MORE）或已构成合法完整帧（VALID）的候选会被保留；
 *   - 已确定非法的候选（SOF 不匹配/版本错/长度错/CRC 错）会被跳过，
 *     继续向后寻找。
 * 循环单调前进，必然终止，不使用递归。
 */
static void decoder_keep_next_candidate(frame_decoder_t *decoder, uint16_t start)
{
    while (start < decoder->len) {
        if (decoder->buf[start] == SOF1_BYTE) {
            cand_status_t st = candidate_check(decoder, start, NULL);
            if (st == CAND_NEED_MORE || st == CAND_VALID) {
                break;
            }
        }
        start++;
    }

    if (start >= decoder->len) {
        decoder->len = 0U;
        return;
    }
    decoder_consume(decoder, start);
}

void frame_decoder_init(frame_decoder_t *decoder)
{
    if (decoder == NULL) {
        return;
    }
    memset(decoder, 0, sizeof(*decoder));
}

int frame_decode_byte(frame_decoder_t *decoder, uint8_t byte, frame_t *out)
{
    if (decoder == NULL || out == NULL) {
        return FRAME_DECODER_ERR_PARAM;
    }

    /* 缓冲区为空：等待帧起始字节 0xA5 */
    if (decoder->len == 0U) {
        if (byte == SOF1_BYTE) {
            decoder->buf[0] = byte;
            decoder->len = 1U;
        }
        return FRAME_DECODER_OK;
    }

    /* 防御：正常流程下缓冲区长度不会超过 FRAME_MAX_SIZE */
    if (decoder->len >= (uint16_t)FRAME_MAX_SIZE) {
        frame_decoder_init(decoder);
        return FRAME_DECODER_ERR_STATE;
    }

    decoder->buf[decoder->len] = byte;
    decoder->len++;

    for (;;) {
        uint16_t frame_len = 0U;
        cand_status_t st;

        if (decoder->len == 0U) {
            return FRAME_DECODER_OK;
        }

        /* 防御：保证候选帧以 SOF 首字节开头 */
        if (decoder->buf[0] != SOF1_BYTE) {
            decoder_keep_next_candidate(decoder, 0U);
            continue;
        }

        st = candidate_check(decoder, 0U, &frame_len);

        if (st == CAND_NEED_MORE) {
            return FRAME_DECODER_OK;
        }

        if (st == CAND_ERR_SOF) {
            /* SOF 第二字节不匹配：属于同步噪声，静默丢弃并继续 */
            decoder_keep_next_candidate(decoder, 1U);
            continue;
        }

        if (st == CAND_VALID) {
            uint16_t payload_len = (uint16_t)(((uint16_t)decoder->buf[6] << 8)
                                              | (uint16_t)decoder->buf[7]);

            out->type = decoder->buf[3];
            out->seq  = (uint16_t)(((uint16_t)decoder->buf[4] << 8)
                                   | (uint16_t)decoder->buf[5]);
            out->len  = payload_len;
            if (payload_len > 0U) {
                memcpy(out->payload, &decoder->buf[FRAME_HEADER_SIZE],
                       (size_t)payload_len);
            }

            decoder_consume(decoder, frame_len);

            /* 剩余字节中若有下一帧数据则尽量保留（丢弃其前面的噪声） */
            if (decoder->len > 0U) {
                decoder_keep_next_candidate(decoder, 0U);
            }
            return FRAME_DECODER_FRAME_READY;
        }

        /* 帧头/CRC 错误：保留已收到的可能属于下一帧的数据，再返回错误码 */
        decoder_keep_next_candidate(decoder, 1U);

        if (st == CAND_ERR_VERSION) {
            return FRAME_DECODER_ERR_VERSION;
        }
        if (st == CAND_ERR_LENGTH) {
            return FRAME_DECODER_ERR_LENGTH;
        }
        if (st == CAND_ERR_CRC) {
            return FRAME_DECODER_ERR_CRC;
        }
        return FRAME_DECODER_ERR_STATE;
    }
}

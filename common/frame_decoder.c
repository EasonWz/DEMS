#include <string.h>

#include "frame_decoder.h"

#define HEADER_FIELD_SIZE   (FRAME_HEADER_SIZE - 2U) /* VER..LEN 共 6 字节 */

static void decoder_reset_state(frame_decoder_t *decoder)
{
    decoder->state       = FRAME_DECODER_STATE_WAIT_SOF1;
    decoder->header_pos  = 0U;
    decoder->payload_len = 0U;
    decoder->payload_pos = 0U;
    decoder->crc_pos     = 0U;
}

void frame_decoder_init(frame_decoder_t *decoder)
{
    if (decoder == NULL) {
        return;
    }
    memset(decoder, 0, sizeof(*decoder));
    decoder->state = FRAME_DECODER_STATE_WAIT_SOF1;
}

int frame_decode_byte(frame_decoder_t *decoder, uint8_t byte, frame_t *out)
{
    if (decoder == NULL || out == NULL) {
        return FRAME_DECODER_ERR_PARAM;
    }

    switch (decoder->state) {
    case FRAME_DECODER_STATE_WAIT_SOF1:
        if (byte == (uint8_t)((FRAME_SOF >> 8) & 0xFFU)) {
            decoder->state = FRAME_DECODER_STATE_WAIT_SOF2;
        }
        /* 其他字节视为噪声丢弃 */
        return FRAME_DECODER_OK;

    case FRAME_DECODER_STATE_WAIT_SOF2:
        if (byte == (uint8_t)(FRAME_SOF & 0xFFU)) {
            decoder->state      = FRAME_DECODER_STATE_READ_HEADER;
            decoder->header_pos = 0U;
        } else if (byte == (uint8_t)((FRAME_SOF >> 8) & 0xFFU)) {
            /* 连续收到多个 SOF 首字节：继续等待 0x5A */
            decoder->state = FRAME_DECODER_STATE_WAIT_SOF2;
        } else {
            decoder->state = FRAME_DECODER_STATE_WAIT_SOF1;
        }
        return FRAME_DECODER_OK;

    case FRAME_DECODER_STATE_READ_HEADER:
        decoder->raw[decoder->header_pos] = byte;
        decoder->header_pos++;
        if (decoder->header_pos < HEADER_FIELD_SIZE) {
            return FRAME_DECODER_OK;
        }

        /* 帧头收齐：检查版本与载荷长度 */
        if (decoder->raw[0] != (uint8_t)FRAME_VER) {
            decoder_reset_state(decoder);
            return FRAME_DECODER_ERR_VERSION;
        }

        decoder->payload_len = (uint16_t)(((uint16_t)decoder->raw[4] << 8)
                                          | (uint16_t)decoder->raw[5]);
        if (decoder->payload_len > (uint16_t)FRAME_MAX_PAYLOAD) {
            decoder_reset_state(decoder);
            return FRAME_DECODER_ERR_LENGTH;
        }

        decoder->payload_pos = 0U;
        decoder->crc_pos     = 0U;
        if (decoder->payload_len == 0U) {
            /* 零长度载荷：直接进入 CRC 接收阶段 */
            decoder->state = FRAME_DECODER_STATE_READ_CRC;
        } else {
            decoder->state = FRAME_DECODER_STATE_READ_PAYLOAD;
        }
        return FRAME_DECODER_OK;

    case FRAME_DECODER_STATE_READ_PAYLOAD:
        decoder->raw[HEADER_FIELD_SIZE + decoder->payload_pos] = byte;
        decoder->payload_pos++;
        if (decoder->payload_pos >= decoder->payload_len) {
            decoder->state   = FRAME_DECODER_STATE_READ_CRC;
            decoder->crc_pos = 0U;
        }
        return FRAME_DECODER_OK;

    case FRAME_DECODER_STATE_READ_CRC:
        decoder->crc_received[decoder->crc_pos] = byte;
        decoder->crc_pos++;
        if (decoder->crc_pos < 2U) {
            return FRAME_DECODER_OK;
        }

        {
            uint16_t crc_calc;
            uint16_t crc_rx;

            crc_calc = crc16_ccitt(decoder->raw,
                                   (size_t)HEADER_FIELD_SIZE
                                       + (size_t)decoder->payload_len);
            crc_rx = (uint16_t)(((uint16_t)decoder->crc_received[0] << 8)
                                | (uint16_t)decoder->crc_received[1]);

            if (crc_calc != crc_rx) {
                decoder_reset_state(decoder);
                return FRAME_DECODER_ERR_CRC;
            }

            out->type = decoder->raw[1];
            out->seq  = (uint16_t)(((uint16_t)decoder->raw[2] << 8)
                                   | (uint16_t)decoder->raw[3]);
            out->len  = decoder->payload_len;
            if (decoder->payload_len > 0U) {
                memcpy(out->payload, &decoder->raw[HEADER_FIELD_SIZE],
                       decoder->payload_len);
            }
            decoder_reset_state(decoder);
            return FRAME_DECODER_FRAME_READY;
        }

    default:
        decoder_reset_state(decoder);
        return FRAME_DECODER_ERR_STATE;
    }
}

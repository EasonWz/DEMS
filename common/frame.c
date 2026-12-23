#include <string.h>

#include "frame.h"

#define CRC16_POLY   0x1021U
#define CRC16_INIT   0xFFFFU

uint16_t crc16_ccitt(const uint8_t *data, size_t len)
{
    uint16_t crc = CRC16_INIT;
    size_t i;

    if (data == NULL || len == 0U) {
        return crc;
    }

    for (i = 0U; i < len; i++) {
        uint8_t bit;

        crc ^= (uint16_t)((uint16_t)data[i] << 8);
        for (bit = 0U; bit < 8U; bit++) {
            if ((crc & 0x8000U) != 0U) {
                crc = (uint16_t)((crc << 1) ^ CRC16_POLY);
            } else {
                crc = (uint16_t)(crc << 1);
            }
        }
    }

    return crc;
}

int frame_encode(uint8_t type, uint16_t seq, const uint8_t *payload,
                 size_t len, uint8_t *out, size_t cap)
{
    size_t frame_len;
    size_t crc_offset;
    uint16_t crc;

    /* 先完成全部参数校验，失败时不修改 out */
    if (out == NULL) {
        return FRAME_ERR_PARAM;
    }
    if (len > (size_t)FRAME_MAX_PAYLOAD) {
        return FRAME_ERR_TOO_LONG;
    }
    if (payload == NULL && len > 0U) {
        return FRAME_ERR_PARAM;
    }

    frame_len = (size_t)FRAME_HEADER_SIZE + len + (size_t)FRAME_CRC_SIZE;
    if (cap < frame_len) {
        return FRAME_ERR_NO_SPACE;
    }

    /* SOF: 0xA55A（大端） */
    out[0] = (uint8_t)((FRAME_SOF >> 8) & 0xFFU);
    out[1] = (uint8_t)(FRAME_SOF & 0xFFU);
    /* VER */
    out[2] = (uint8_t)FRAME_VER;
    /* TYPE */
    out[3] = type;
    /* SEQ（大端） */
    out[4] = (uint8_t)((seq >> 8) & 0xFFU);
    out[5] = (uint8_t)(seq & 0xFFU);
    /* LEN（大端） */
    out[6] = (uint8_t)(((uint16_t)len >> 8) & 0xFFU);
    out[7] = (uint8_t)((uint16_t)len & 0xFFU);
    /* PAYLOAD */
    if (len > 0U) {
        memcpy(&out[FRAME_HEADER_SIZE], payload, len);
    }

    /* CRC 覆盖 VER 到 PAYLOAD 的全部字节 */
    crc_offset = (size_t)FRAME_HEADER_SIZE + len;
    crc = crc16_ccitt(&out[2], (size_t)(FRAME_HEADER_SIZE - 2U) + len);
    out[crc_offset] = (uint8_t)((crc >> 8) & 0xFFU);
    out[crc_offset + 1U] = (uint8_t)(crc & 0xFFU);

    return (int)frame_len;
}

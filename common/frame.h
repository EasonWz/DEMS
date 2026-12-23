#ifndef FRAME_H
#define FRAME_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * DEMS 二进制协议帧格式（多字节字段均为大端字节序）:
 *
 *   SOF(2B) | VER(1B) | TYPE(1B) | SEQ(2B) | LEN(2B) | PAYLOAD(0~256B) | CRC16(2B)
 *
 *   SOF     : 固定 0xA55A
 *   VER     : 协议版本，固定 0x01
 *   TYPE    : 消息类型（1 字节，由调用者定义）
 *   SEQ     : 消息序列号（0~65535）
 *   LEN     : 有效载荷长度（0~256）
 *   PAYLOAD : 任意二进制数据
 *   CRC16   : CRC-16/CCITT-FALSE，覆盖 VER 到 PAYLOAD 的全部字节
 *             （不包含 SOF 和 CRC 本身），大端存放
 *
 * 最短帧 10 字节（LEN=0），最长帧 266 字节（LEN=256）。
 */

#define FRAME_SOF            0xA55AU   /* 帧起始标志 */
#define FRAME_VER            0x01U     /* 协议版本 */
#define FRAME_HEADER_SIZE    8U        /* SOF+VER+TYPE+SEQ+LEN */
#define FRAME_CRC_SIZE       2U        /* CRC16 长度 */
#define FRAME_MIN_SIZE       10U       /* 零长度载荷时的帧长 */
#define FRAME_MAX_PAYLOAD    256U      /* 最大有效载荷长度 */
#define FRAME_MAX_SIZE       (FRAME_HEADER_SIZE + FRAME_MAX_PAYLOAD + FRAME_CRC_SIZE)

/* frame_encode 错误返回值（成功时返回帧长度 > 0） */
#define FRAME_ERR_PARAM      (-1)      /* NULL 指针等非法参数 */
#define FRAME_ERR_TOO_LONG   (-2)      /* payload 长度超过 256 */
#define FRAME_ERR_NO_SPACE   (-3)      /* 输出缓冲区容量不足 */

/**
 * @brief  CRC-16/CCITT-FALSE 计算
 *         poly=0x1021, init=0xFFFF, refin=false, refout=false, xorout=0x0000
 * @param  data 数据指针（len 为 0 时允许为 NULL）
 * @param  len  数据长度
 * @retval 16 位 CRC 值
 */
uint16_t crc16_ccitt(const uint8_t *data, size_t len);

/**
 * @brief  编码一个二进制协议帧
 * @param  type    消息类型
 * @param  seq     消息序列号
 * @param  payload 有效载荷指针（len 为 0 时允许为 NULL）
 * @param  len     有效载荷长度（0~256）
 * @param  out     输出缓冲区（与 payload 不重叠）
 * @param  cap     输出缓冲区容量
 * @retval >= 0    成功，返回完整帧长度（len + 10）
 * @retval < 0     失败，返回 FRAME_ERR_* 错误码，且不修改 out
 */
int frame_encode(uint8_t type, uint16_t seq, const uint8_t *payload,
                 size_t len, uint8_t *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* FRAME_H */

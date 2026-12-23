#ifndef FRAME_DECODER_H
#define FRAME_DECODER_H

#include <stdint.h>

#include "frame.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 解码后的业务数据结构（不保存 SOF 与 CRC） */
typedef struct {
    uint8_t  type;
    uint16_t seq;
    uint16_t len;
    uint8_t  payload[FRAME_MAX_PAYLOAD];
} frame_t;

/* frame_decode_byte 返回值约定 */
#define FRAME_DECODER_OK             0  /* 当前帧尚未接收完成 */
#define FRAME_DECODER_FRAME_READY    1  /* 成功解析出一条完整且校验通过的消息 */
#define FRAME_DECODER_ERR_PARAM    (-1) /* NULL 指针等非法参数 */
#define FRAME_DECODER_ERR_VERSION  (-2) /* 协议版本不支持 */
#define FRAME_DECODER_ERR_LENGTH   (-3) /* 载荷长度超过 FRAME_MAX_PAYLOAD */
#define FRAME_DECODER_ERR_CRC      (-4) /* CRC16 校验失败 */
#define FRAME_DECODER_ERR_STATE    (-5) /* 内部状态异常 */

/* 解码器有限状态机状态 */
typedef enum {
    FRAME_DECODER_STATE_WAIT_SOF1 = 0, /* 等待 0xA5 */
    FRAME_DECODER_STATE_WAIT_SOF2,     /* 等待 0x5A */
    FRAME_DECODER_STATE_READ_HEADER,   /* 接收 VER/TYPE/SEQ/LEN */
    FRAME_DECODER_STATE_READ_PAYLOAD,  /* 接收 PAYLOAD */
    FRAME_DECODER_STATE_READ_CRC       /* 接收 CRC16 */
} frame_decoder_state_t;

/*
 * 解码器实例：所有状态保存在实例内，不依赖全局变量，
 * 可同时创建多个实例，不使用动态内存。
 */
typedef struct {
    frame_decoder_state_t state;       /* 当前状态 */
    uint8_t  header_pos;               /* 已接收的帧头字节数（0~6） */
    uint16_t payload_len;              /* 帧头解析出的载荷长度 */
    uint16_t payload_pos;              /* 已接收的载荷字节数 */
    uint8_t  crc_pos;                  /* 已接收的 CRC 字节数（0~2） */
    uint8_t  crc_received[2];          /* 接收到的 CRC16（大端） */
    /*
     * 帧内容缓存，连续存放以便一次性计算 CRC:
     *   raw[0..5]  = VER, TYPE, SEQ(2B), LEN(2B)
     *   raw[6..]   = PAYLOAD
     */
    uint8_t  raw[FRAME_HEADER_SIZE - 2U + FRAME_MAX_PAYLOAD];
} frame_decoder_t;

/**
 * @brief  初始化解码器（回到等待 SOF 的状态）
 * @param  decoder 解码器实例，为 NULL 时忽略
 */
void frame_decoder_init(frame_decoder_t *decoder);

/**
 * @brief  逐字节解码输入数据
 * @param  decoder 解码器实例
 * @param  byte    输入字节
 * @param  out     解析结果输出（仅在返回 1 时写入）
 * @retval 0       当前帧尚未接收完成（或正在同步帧头，字节被忽略）
 * @retval 1       成功解析出一条完整且 CRC 校验通过的消息，out 已填充
 * @retval < 0     解析错误（不同错误对应不同错误码），解码器已复位到
 *                 等待 SOF 状态，可继续处理后续字节
 *
 * 说明:
 *   - 同步阶段（WAIT_SOF1/WAIT_SOF2）收到的不匹配字节被丢弃，不视为错误；
 *   - 连续收到多个 0xA5 后再收到 0x5A，按最新的 0xA5 作为帧起始；
 *   - 载荷内容按原始字节保存，不进行帧头扫描，因此载荷中可出现任意数据
 *     （包括 0xA5 0x5A）；
 *   - 零长度载荷帧（LEN=0）会跳过 PAYLOAD 阶段直接接收 CRC16；
 *   - 只在帧完整且 CRC 通过后才写入 out；错误时不修改 out。
 */
int frame_decode_byte(frame_decoder_t *decoder, uint8_t byte, frame_t *out);

#ifdef __cplusplus
}
#endif

#endif /* FRAME_DECODER_H */

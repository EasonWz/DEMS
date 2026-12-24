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

/*
 * 解码器实例：所有状态保存在实例内，不依赖全局变量与动态内存，
 * 可同时创建多个实例。
 *
 * 实现上使用一个容量为 FRAME_MAX_SIZE 的重同步缓冲区，保存从候选帧
 * SOF 开始的已接收字节。发生版本、长度或 CRC 错误后，会在已接收字节
 * 中寻找下一个仍可能构成合法帧的 0xA5 起点并保留其后的全部字节，
 * 因此已经收到的下一帧数据不会被丢弃。
 */
typedef struct {
    uint8_t  buf[FRAME_MAX_SIZE]; /* 重同步缓冲区（buf[0] 为候选帧 SOF 首字节） */
    uint16_t len;                 /* buf 中有效字节数（0 ~ FRAME_MAX_SIZE） */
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
 * @retval 0       当前帧尚未接收完成（或同步阶段丢弃了噪声字节）
 * @retval 1       成功解析出一条完整且 CRC 校验通过的消息，out 已填充
 * @retval < 0     解析错误（不同错误对应不同错误码）
 *
 * 重同步说明:
 *   - 发生版本、长度或 CRC 错误时返回对应负错误码，同时从已接收字节中
 *     的下一个候选 0xA5 起保留数据，后续继续送入字节即可恢复解析；
 *   - 同步阶段的噪声（非 0xA5 字节、SOF 第二字节不匹配）静默丢弃，返回 0；
 *   - 连续收到多个 0xA5 后再收到 0x5A，按最新的 SOF 处理；
 *   - 载荷按原始字节保存，不进行帧头扫描，载荷中可出现任意数据；
 *   - 零长度载荷帧（LEN=0）跳过 PAYLOAD 直接接收 CRC16；
 *   - 只在帧完整且 CRC 通过后才写入 out；错误或未完成时不修改 out；
 *   - 重新解析使用有界循环，不使用递归。
 */
int frame_decode_byte(frame_decoder_t *decoder, uint8_t byte, frame_t *out);

#ifdef __cplusplus
}
#endif

#endif /* FRAME_DECODER_H */

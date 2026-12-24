#ifndef SENSOR_DATA_H
#define SENSOR_DATA_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 传感器业务数据 TLV 约定:
 *   0x01 温度      int16_t   0.01℃      （16 位补码，大端，2 字节）
 *   0x02 湿度      uint16_t  0.01%RH     （大端，2 字节）
 *   0x03 光照      uint16_t  1 Lux       （大端，2 字节）
 *   0x04 ADC采样值 uint16_t  原始值      （大端，2 字节）
 *   0x05 按键状态  uint8_t   0=释放 1=按下（1 字节）
 *
 * 所有数据封装为通用 TLV（见 tlv.h）后放入协议帧 PAYLOAD。
 */
#define SENSOR_TYPE_TEMPERATURE  0x01U
#define SENSOR_TYPE_HUMIDITY     0x02U
#define SENSOR_TYPE_LIGHT        0x03U
#define SENSOR_TYPE_ADC          0x04U
#define SENSOR_TYPE_KEY          0x05U

/* present 位图：表示哪些传感器数据存在 */
#define SENSOR_PRESENT_TEMPERATURE  0x01U
#define SENSOR_PRESENT_HUMIDITY     0x02U
#define SENSOR_PRESENT_LIGHT        0x04U
#define SENSOR_PRESENT_ADC          0x08U
#define SENSOR_PRESENT_KEY          0x10U
#define SENSOR_PRESENT_ALL          0x1FU

/* 返回值约定 */
#define SENSOR_OK              0
#define SENSOR_ERR_PARAM     (-1) /* NULL 指针等非法参数 */
#define SENSOR_ERR_NO_SPACE  (-2) /* 输出缓冲区容量不足 */
#define SENSOR_ERR_TLV       (-3) /* TLV 格式错误（头部不完整/Length 越界） */
#define SENSOR_ERR_LENGTH    (-4) /* 已知传感器类型的数据长度错误 */
#define SENSOR_ERR_DUPLICATE (-5) /* 同一帧内出现重复的已知传感器类型 */

/*
 * 解码/编码使用的业务数据结构。
 * 使用 present 位图标记哪些字段有效，支持只携带部分传感器数据；
 * 未携带的字段编码时忽略，解码后为 0。
 */
typedef struct {
    uint8_t  present;      /* SENSOR_PRESENT_* 位图 */
    int16_t  temperature;  /* 温度，单位 0.01℃ */
    uint16_t humidity;     /* 湿度，单位 0.01%RH */
    uint16_t light;        /* 光照，单位 Lux */
    uint16_t adc;          /* ADC 原始采样值 */
    uint8_t  key;          /* 按键状态: 0=释放, 1=按下 */
} sensor_data_t;

/**
 * @brief  将传感器业务数据编码为 TLV 字节流
 * @param  data 业务数据（按 present 位图仅编码存在的数据项）
 * @param  buf  输出缓冲区
 * @param  cap  输出缓冲区容量
 * @retval >= 0 成功，返回编码后的总字节数（TLV 长度之和）
 * @retval < 0  失败，返回 SENSOR_ERR_*；失败时不保证 buf 内容未变（调用方忽略即可）
 */
int sensor_data_encode(const sensor_data_t *data, uint8_t *buf, size_t cap);

/**
 * @brief  从 TLV 字节流解码传感器业务数据
 * @param  buf 输入 TLV 数据
 * @param  len 输入数据长度（len 为 0 时允许 buf 为 NULL）
 * @param  out 解码结果（仅成功时写入；失败时完全不修改 *out）
 * @retval SENSOR_OK          成功
 * @retval < 0                失败:
 *                              SENSOR_ERR_PARAM      非法参数
 *                              SENSOR_ERR_TLV        TLV 格式错误
 *                              SENSOR_ERR_LENGTH     已知类型长度错误
 *                              SENSOR_ERR_DUPLICATE  重复的已知类型
 *
 * 说明:
 *   - 支持任意顺序的 TLV；未知类型会被跳过（仍按 Length 正确越过）；
 *   - 同一帧内同一已知类型只能出现一次；
 *   - 已知类型长度必须符合约定（温度/湿度/光照/ADC 为 2 字节，按键为 1 字节）；
 *   - 解码过程使用临时结果，全部成功后才写入 out，避免交付不完整结果。
 */
int sensor_data_decode(const uint8_t *buf, size_t len, sensor_data_t *out);

#ifdef __cplusplus
}
#endif

#endif /* SENSOR_DATA_H */

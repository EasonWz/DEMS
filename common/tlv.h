#ifndef TLV_H
#define TLV_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 通用 TLV 格式（与具体业务无关）:
 *
 *   Type(1B) | Length(1B) | Value(Length B)
 *
 *   Type   : 1 字节类型，任意值（未知类型由上层决定忽略或处理）
 *   Length : Value 的字节数，范围 0~255
 *   Value  : 任意二进制数据，可为 0 字节
 *
 * 单条 TLV 最短 2 字节（空 Value），最长 257 字节（Value 255 字节）。
 * 不使用动态内存，不依赖操作系统。
 */

#define TLV_HEADER_SIZE   2U
#define TLV_MAX_VALUE     255U

/* 读取/写入结果码 */
#define TLV_OK             0   /* 成功解析一条 TLV / 写入成功 */
#define TLV_END            1   /* 读取结束（已无剩余数据） */
#define TLV_ERR_PARAM    (-1)  /* 非法参数（NULL、非零长度但 value 为 NULL 等） */
#define TLV_ERR_TOO_LONG (-2)  /* Value 长度超过 255 */
#define TLV_ERR_NO_SPACE (-3)  /* 输出缓冲区剩余容量不足 */
#define TLV_ERR_HEADER   (-4)  /* 读取时 TLV 头部不完整（只剩 1 字节） */
#define TLV_ERR_LENGTH   (-5)  /* 读取时 Length 超过实际剩余数据长度 */

/* TLV 写入器（追加模式） */
typedef struct {
    uint8_t *buf;   /* 输出缓冲区 */
    size_t   cap;   /* 缓冲区总容量 */
    size_t   len;   /* 已写入字节数 */
} tlv_writer_t;

/* TLV 读取器（顺序遍历） */
typedef struct {
    const uint8_t *data; /* 输入数据 */
    size_t         len;  /* 输入数据总长度 */
    size_t         pos;  /* 当前解析位置 */
} tlv_reader_t;

/* 解析出的一条 TLV（value 指向输入缓冲区内部，不拷贝数据） */
typedef struct {
    uint8_t        type;  /* 类型 */
    uint8_t        len;   /* Value 长度（0~255） */
    const uint8_t *value; /* 指向 Value 起始位置 */
} tlv_t;

/**
 * @brief  初始化 TLV 写入器（从缓冲区起始位置开始追加）
 * @param  w   写入器实例
 * @param  buf 输出缓冲区，为 NULL 时无法写入
 * @param  cap 输出缓冲区容量
 */
void tlv_writer_init(tlv_writer_t *w, uint8_t *buf, size_t cap);

/**
 * @brief  获取写入器中已写入的字节数
 */
size_t tlv_writer_size(const tlv_writer_t *w);

/**
 * @brief  获取写入器缓冲区剩余可用容量
 */
size_t tlv_writer_remaining(const tlv_writer_t *w);

/**
 * @brief  向缓冲区追加一条 TLV
 * @param  w         写入器实例
 * @param  type      TLV 类型（任意 1 字节值）
 * @param  value     Value 指针（value_len 为 0 时允许为 NULL）
 * @param  value_len Value 字节数（0~255）
 * @retval >= 0      成功，返回写入的字节数（2 + value_len）
 * @retval < 0       失败，返回 TLV_ERR_*；失败时不修改缓冲区与写入位置
 */
int tlv_write(tlv_writer_t *w, uint8_t type, const uint8_t *value,
              size_t value_len);

/**
 * @brief  初始化 TLV 读取器
 * @param  r    读取器实例
 * @param  data 输入数据（len 为 0 时允许为 NULL）
 * @param  len  输入数据长度
 */
void tlv_reader_init(tlv_reader_t *r, const uint8_t *data, size_t len);

/**
 * @brief  获取读取器尚未解析的剩余字节数
 */
size_t tlv_reader_remaining(const tlv_reader_t *r);

/**
 * @brief  依次解析下一条 TLV
 * @param  r   读取器实例
 * @param  out 解析结果（成功时 value 指向输入缓冲区内部，不拷贝数据）
 * @retval TLV_OK           成功解析出一条 TLV
 * @retval TLV_END          数据已全部正常解析完毕（正常结束）
 * @retval TLV_ERR_HEADER   剩余数据不足 2 字节，TLV 头部不完整
 * @retval TLV_ERR_LENGTH   Length 超过实际剩余数据长度
 * @retval TLV_ERR_PARAM    非法参数
 *
 * 出错时读取器位置保持不变。
 */
int tlv_read_next(tlv_reader_t *r, tlv_t *out);

#ifdef __cplusplus
}
#endif

#endif /* TLV_H */

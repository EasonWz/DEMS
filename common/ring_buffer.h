#ifndef RING_BUFFER_H
#define RING_BUFFER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 返回值定义 */
#define RB_OK          0   /* 操作成功 */
#define RB_ERR_PARAM  (-1) /* 非法参数 */
#define RB_ERR_FULL   (-2) /* 缓冲区已满 */
#define RB_ERR_EMPTY  (-3) /* 缓冲区为空 */

/*
 * 环形缓冲区控制块。
 * 存储区由调用者在外部提供，所有状态均保存在实例内，
 * 不依赖全局变量，不使用动态内存，支持多实例。
 */
typedef struct {
    uint8_t *buf;    /* 存储区指针（由调用者提供） */
    size_t   size;   /* 存储区容量（字节） */
    size_t   head;   /* 读位置索引 */
    size_t   tail;   /* 写位置索引 */
    size_t   count;  /* 当前有效数据量 */
} ring_buffer_t;

/**
 * @brief  初始化环形缓冲区
 * @param  rb    控制块
 * @param  buf   外部存储区
 * @param  size  存储区容量（必须大于 0）
 * @retval RB_OK 成功；RB_ERR_PARAM 参数非法
 */
int rb_init(ring_buffer_t *rb, uint8_t *buf, size_t size);

/**
 * @brief  写入一个字节（O(1)）
 * @retval RB_OK 成功；RB_ERR_FULL 已满；RB_ERR_PARAM 参数非法
 */
int rb_push(ring_buffer_t *rb, uint8_t data);

/**
 * @brief  读取一个字节（O(1)）
 * @param  data  读取到的数据输出位置
 * @retval RB_OK 成功；RB_ERR_EMPTY 为空；RB_ERR_PARAM 参数非法
 */
int rb_pop(ring_buffer_t *rb, uint8_t *data);

/**
 * @brief  获取当前有效数据量（O(1)）
 */
size_t rb_available(const ring_buffer_t *rb);

/**
 * @brief  获取剩余可写空间（O(1)）
 */
size_t rb_free(const ring_buffer_t *rb);

/**
 * @brief  判断缓冲区是否为空
 */
bool rb_is_empty(const ring_buffer_t *rb);

/**
 * @brief  判断缓冲区是否已满
 */
bool rb_is_full(const ring_buffer_t *rb);

/**
 * @brief  清空缓冲区（保留存储区与容量配置）
 */
void rb_reset(ring_buffer_t *rb);

#ifdef __cplusplus
}
#endif

#endif /* RING_BUFFER_H */

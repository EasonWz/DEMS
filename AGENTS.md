# 总体任务：实现stm32中的环形缓冲区

# 代码位置

仅增加/改动以下代码
common/
├── ring_buffer.c
└── ring_buffer.h


# 接口设计 

typedef struct {
    /* 自行设计 */
} ring_buffer_t;
int rb_init(ring_buffer_t *rb, uint8_t *buf, size_t size);

int rb_push(ring_buffer_t *rb, uint8_t data);

int rb_pop(ring_buffer_t *rb, uint8_t *data);

size_t rb_available(const ring_buffer_t *rb);

size_t rb_free(const ring_buffer_t *rb);

bool rb_is_empty(const ring_buffer_t *rb);

bool rb_is_full(const ring_buffer_t *rb);

void rb_reset(ring_buffer_t *rb);
接口	功能
rb_init	初始化
rb_push	写入一个字节
rb_pop	读取一个字节
rb_available	获取当前有效数据量
rb_free	获取剩余可写空间
rb_is_empty	判断是否为空
rb_is_full	判断是否已满
rb_reset	清空缓冲区




# 设计约束
- 不使用 malloc() 和 free()。
- 不使用全局变量保存读写位置。
- 不依赖任何具体硬件平台。
- 支持同时创建多个环形缓冲区实例。
- 缓冲区满时拒绝新数据，返回错误，保留已有数据。
- 缓冲区为空时读取返回错误。
- 读写操作时间复杂度为 O(1)。
- 支持任意字节，包括 0x00





# 测试

| 测试项目 | 预期结果 |
|---|---|
| 初始化 | 缓冲区为空 |
| 单字节读写 | 数据一致 |
| 多字节读写 | 先进先出 |
| 写满后继续写入 | 返回错误 |
| 空缓冲区读取 | 返回错误 |
| 跨数组末尾读写 | 顺序正确 |
| 反复读写10000次 | 数据一致 |
| 两个独立实例 | 互不干扰 |
| Reset | 恢复为空 |
| 非法初始化参数 | 返回错误 |
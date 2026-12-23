# 功能需求
实现
PC                         STM32
 │                           │
 │────── PING\n ────────────>│
 │                           │
 │<───── PONG\n ─────────────│
 │                           │

# 调整后的架构：
UART 中断
    ↓
Ring Buffer
    ↓
主循环
    ↓
协议解析模块（Protocol）
    ↓
消息类型识别
    ↓
业务处理模块（Application）
    ↓
UART 发送
目前的 UART 中断和环形缓冲区基本不需要修改。

# 模块设计

在 common/ 中新增协议解析模块，让后续 Linux 和 STM32 可以共用。
common/
├── ring_buffer.c
├── ring_buffer.h
├── protocol.c          ← 新增
└── protocol.h          ← 新增
1. 消息类型定义
typedef enum {
    PROTO_MSG_NONE = 0,
    PROTO_MSG_PING,
    PROTO_MSG_PONG,
    PROTO_MSG_INVALID
} proto_msg_t;
2. 协议解析器
typedef struct {
    /* 自行设计 */
} protocol_parser_t;
3. 对外接口
void protocol_init(protocol_parser_t *parser);

proto_msg_t protocol_parse_byte(protocol_parser_t *parser,
                                uint8_t byte);

void protocol_reset(protocol_parser_t *parser);
注意，这次我要求你采用逐字节解析的方式。

例如：
输入字节	函数返回值
P	PROTO_MSG_NONE
I	PROTO_MSG_NONE
N	PROTO_MSG_NONE
G	PROTO_MSG_NONE
\n	PROTO_MSG_PING


这样设计后，协议模块完全不需要知道数据来自 UART、TCP，还是一个普通的内存数组。
# 引入有限状态机
有限状态机
                IDLE
                  │
                 'P'
                  ↓
               WAIT_I_O
              /        \
            'I'        'O'
             ↓          ↓
          WAIT_N      WAIT_N
             │          │
            'N'        'N'
             ↓          ↓
          WAIT_G      WAIT_G
             │          │
            'G'        'G'
             ↓          ↓
          WAIT_LF     WAIT_LF
             │          │
            '\n'       '\n'
             ↓          ↓
           PING        PONG
还需要自行补充非法输入后的状态转移，保证非法消息剩余部分不会被误识别为合法消息。


# 主循环中的使用方式
最终我希望你在主循环中能够这样使用协议模块：
if (ret == RB_OK)
{
    proto_msg_t msg = protocol_parse_byte(&parser, data);

    switch (msg)
    {
        case PROTO_MSG_PING:
            // 回复 PONG\n
            break;

        case PROTO_MSG_PONG:
            break;

        case PROTO_MSG_INVALID:
            // 非法消息计数
            break;

        case PROTO_MSG_NONE:
        default:
            break;
    }
}
这里有一个重要的设计原则。

协议模块负责识别消息，业务模块负责决定收到消息后做什么。

因此，protocol.c 中不应该出现：
HAL_UART_Transmit()
HAL_UART_Receive_IT()
printf()
也不应该包含 STM32 相关的头文件。


建议额外维护三个统计变量，方便调试。
uint32_t ping_count;
uint32_t pong_tx_count;
uint32_t invalid_msg_count;

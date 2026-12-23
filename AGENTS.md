# 状态机设计
继续采用你 V0.1 已经使用过的有限状态机。
             ┌─────────────────┐
             │   WAIT_SOF1     │ 等待 0xA5
             └────────┬────────┘
                      ↓
             ┌─────────────────┐
             │   WAIT_SOF2     │ 等待 0x5A
             └────────┬────────┘
                      ↓
             ┌─────────────────┐
             │   READ_HEADER   │ 接收 VER、TYPE、SEQ、LEN
             └────────┬────────┘
                      ↓
             ┌─────────────────┐
             │  CHECK_HEADER   │ 检查版本和载荷长度
             └────────┬────────┘
                      ↓
                LEN 是否为 0？
                 /          \
               否            是
               ↓             │
      ┌────────────────┐     │
      │ READ_PAYLOAD   │     │
      └────────┬───────┘     │
               └──────┬──────┘
                      ↓
             ┌─────────────────┐
             │    READ_CRC     │
             └────────┬────────┘
                      ↓
             ┌─────────────────┐
             │    CHECK_CRC    │
             └────────┬────────┘
                      ↓
                  校验是否成功？
                  /         \
                是           否
                ↓            ↓
             输出完整帧     返回错误
                │            │
                └─────┬──────┘
                      ↓
                  WAIT_SOF1
这是参考设计，你可以自行合并部分状态。例如，检查帧头的操作可以在接收完帧头时直接完成。
# 工程结构
common/
├── ring_buffer.c
├── ring_buffer.h
├── protocol.c
├── protocol.h
├── frame.c
├── frame.h
├── frame_decoder.c       ← 新增
└── frame_decoder.h       ← 新增
编码器和解码器共用 frame.h 中已经定义好的协议常量和 CRC 函数。
# 接口设计
1. 解码后的业务数据结构
在 frame_decoder.h 中定义：
typedef struct {
    uint8_t  type;
    uint16_t seq;
    uint16_t len;
    uint8_t  payload[FRAME_MAX_PAYLOAD];
} frame_t;
这里没有保存 SOF 和 CRC，因为它们在协议层完成校验后，业务层通常不需要再关心。
2. 解码器实例
typedef struct {
    /* 自行设计 */
} frame_decoder_t;
你需要思考这个结构体应该保存哪些信息。

例如：
- 当前状态。
- 已接收的字节数量。
- 期望接收的载荷长度。
- 尚未解析完成的数据。
- CRC 校验所需的信息。
3. 对外接口
void frame_decoder_init(frame_decoder_t *decoder);
int frame_decode_byte(frame_decoder_t *decoder,
                      uint8_t byte,
                      frame_t *out);
返回值约定：
返回值	含义
0	当前帧尚未接收完成
1	成功解析出一条完整且校验通过的消息
< 0	解析错误
建议给不同的错误定义不同的错误码


# 本次设计中需要特别注意的问题
1. 零长度载荷

2. 非法载荷长度

3. 载荷中包含帧头

4. 连续收到两个帧头的第一个字节

5. CRC 校验失败



# Linux 主控程序开发
这次我们要把前面开发的模块真正组合起来。
                     Linux main()
                          │
              ┌───────────┴───────────┐
              │                       │
           uart.c                 protocol.c
              │                       │
         字节收发                  消息解析
              │                       │
              └───────────┬───────────┘
                          │
                     STM32 业务板
1. 工程要求
修改以下文件：
linux/
├── src/
│   ├── main.c           ← 修改
│   └── uart.c
├── include/
│   └── uart.h
└── Makefile             ← 引入 common/protocol.c
直接复用你已经写好的 common/protocol.c，无需在 Linux 端重新实现协议解析器。
2. 功能要求
功能	要求
通信串口	/dev/ttyS1
波特率	115200
发送周期	1000ms
响应超时	100ms
发送内容	PING\n
期望应答	PONG\n
超时重传	暂不支持
通信异常	继续下一周期
程序退出	Ctrl+C 正常释放资源
3. 增加通信性能统计
建议定义一个统计结构体：
typedef struct {
    uint32_t tx_count;
    uint32_t rx_count;
    uint32_t timeout_count;
    uint32_t invalid_count;

    uint64_t rtt_min_us;
    uint64_t rtt_max_us;
    uint64_t rtt_total_us;
} comm_stats_t;
这里引入一个通信领域常用的概念——RTT（Round Trip Time，往返时延）。
RK3506                              STM32

 t1 ─────────── PING ──────────────►
     │
     │                            处理
     │
 t2 ◄────────── PONG ───────────────

 RTT = t2 - t1
建议使用 clock_gettime(CLOCK_MONOTONIC, ...) 测量。
4. 预期运行效果
========================================
       DEMS Device Manager v0.1
========================================
[INFO] UART: /dev/ttyS1
[INFO] Baudrate: 115200
[INFO] Communication started

[0001] TX PING | RX PONG | RTT 1.25 ms
[0002] TX PING | RX PONG | RTT 1.18 ms
[0003] TX PING | RX PONG | RTT 1.32 ms
[0004] TX PING | TIMEOUT
[0005] TX PING | RX PONG | RTT 1.21 ms
按下 Ctrl+C 后：
========== Communication Statistics ==========
TX packets        : 100
RX packets        : 99
Timeout           : 1
Invalid           : 0
Success rate      : 99.00%

Min RTT           : 1.02 ms
Max RTT           : 2.36 ms
Average RTT       : 1.25 ms
==============================================
以上数值只是预期显示示例，最终以实际测量结果为准。




# 验收标准

| 测试项 | 预期结果 |
|---|---|
| 连续通信1000次 | 稳定运行，记录成功率 |
| 通信过程中断开串口信号线 | 正确报告超时 |
| 恢复串口连接 | 自动恢复通信 |
| STM32 中途复位 | 自动恢复通信 |
| STM32 未启动 | Linux 程序保持运行 |
| 收到非法消息 | 正确统计 |
| Ctrl+C 退出 | 打印统计信息并释放资源 |
| 发送周期 | 正常负载下保持 1000ms ±20ms |
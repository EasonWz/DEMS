# 开发任务

Task 07-A 二进制协议双板通信
1. 开发目标
将现有的：
PING\n
PONG\n
升级为我们自己设计的二进制协议，实现带有序列号、CRC校验、超时重传和重复请求处理的双板通信。
2. RK3506 端要求
修改 Linux 应用程序，集成之前开发的模块。
       周期性发送任务
              ↓
        ping_tracker
              ↓
         frame_encode
              ↓
          uart_send
              ↓
        ═══ UART ═══
              ↓
          uart_recv
              ↓
        frame_decoder
              ↓
         ping_tracker
              ↓
        通信结果与统计
通信参数沿用之前的约定。
参数	取值
串口设备	/dev/ttyS1
波特率	115200
串口格式	8N1
请求周期	1000ms
单次等待超时	100ms
最大重传次数	2
最大并发请求数	1
初始SEQ	自行指定
要求：
- 使用单调时钟计时。
- 支持超时重传。
- 支持错误响应过滤。
- 支持持续接收和逐字节解码。
- 区分串口读写错误、协议解析错误和请求超时。
- 保留 Ctrl+C 退出及统计功能。
3. STM32 端要求
         USART1接收中断
                ↓
           ring_buffer
                ↓
             主循环
                ↓
          frame_decoder
                ↓
         request_handler
                ↓
           frame_encode
                ↓
        HAL_UART_Transmit
要求：
- 保留原有中断接收与环形缓冲区机制。
- 中断中不进行协议解析和阻塞发送。
- 收到合法PING后回复相同SEQ的PONG。
- 重复PING仍然回复，但业务计数不重复增加。
- 错误帧不回复。
- 保留环形缓冲区溢出统计。
- 暂时允许使用阻塞式串口发送。
4. 通信统计要求
Linux 端至少统计以下内容。
统计项	含义
Request Count	发起的逻辑请求次数
TX Count	实际发送帧数，包含重传
Success Count	成功完成的请求次数
Retry Count	重传次数
Timeout Count	最终超时次数
CRC Error	CRC错误次数
Invalid Frame	其他非法帧次数
IO Error	串口读写错误次数
Success Rate	请求成功率
RTT	最小、最大、平均响应时间
注意区分逻辑请求次数和物理发送次数。

假设发起100次请求，其中5次需要重传一次，最后全部成功。
Request Count    100
TX Count         105
Success Count    100
Retry Count        5
Timeout Count      0
Success Rate     100%

# 测试需求

根据下面几项要求编写测试文件放在/test，无需运行，后续我自行运行测试
5. 测试需求
这次开始进行真实硬件测试。
编号	测试场景	验收标准
01	正常连续通信100次	成功率100%
02	从SEQ=65530开始通信	正常回绕至0
03	STM32人为丢弃第一次响应	重传恢复，业务不重复执行
04	STM32人为丢弃前两次响应	第二次重传恢复
05	STM32丢弃某次请求的全部响应	最终超时，下一请求正常
06	STM32发送错误SEQ	Linux正确忽略
07	STM32发送CRC错误的响应	Linux检测错误并重传
08	运行过程中复位STM32	复位完成后自动恢复通信
09	暂时断开一根串口信号线再恢复	程序不崩溃，通信恢复
10	Ctrl+C退出	正确打印统计并释放资源
故障注入可以通过 STM32 端的软件测试开关实现，不需要频繁修改底层通信模块。

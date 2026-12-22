## 实现接口

int uart_open(const char *device, int baudrate);

ssize_t uart_send(int fd, const void *buf, size_t len);

ssize_t uart_recv(int fd, void *buf, size_t len, int timeout_ms);

int uart_close(int fd);
接口	功能	返回值
uart_open	打开并配置串口	成功返回 fd，失败返回 -1
uart_send	发送数据	实际发送的字节数，失败返回 -1
uart_recv	接收数据	实际接收的字节数，超时返回 0，失败返回 -1
uart_close	关闭串口	成功返回 0，失败返回 -1


## 技术要求
1. uart_open
使用以下系统接口：
open()
tcgetattr()
cfmakeraw()
cfsetispeed()
cfsetospeed()
tcsetattr()
要求：
- 支持 9600、115200 两种波特率。
- 8N1，无流控。
- 原始数据模式。
- 关闭回显。
- 初始化过程中出现错误时，正确释放已申请的资源。
2. uart_send
使用：
write()
重点考虑两个问题：
- write() 返回的字节数小于期望发送长度时怎么办？
- write() 被信号中断时怎么办？
3. uart_recv
使用：
poll()
read()
支持毫秒级超时等待。

timeout_ms	行为
-1	无限等待
0	立即返回
>0	最多等待指定毫秒数


4. uart_close
使用：
close()

## 模块设计约束
这部分是本次训练的重点。
- 不使用全局变量保存串口 fd。
- 不在 UART 模块中写死 /dev/ttyS1。
- 不使用 system() 调用 stty。
- 不使用 sleep() 实现接收超时。
- 不在 UART 模块中解析 PING/PONG。
- 支持任意二进制数据收发，包括 0x00。
UART 模块只负责字节收发，业务协议由上层处理。

## 这些测试写到对应位置即可
测试项	预期结果
打开 /dev/ttyS1	成功
打开不存在的串口	返回错误
发送 Hello DEMS	回环收到相同内容
发送包含 0x00 的二进制数据	收发数据一致
无数据时等待 100ms	超时返回 0
连续收发 100 次	数据一致
关闭串口	正常释放资源
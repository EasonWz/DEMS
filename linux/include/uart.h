#ifndef DEMS_UART_H
#define DEMS_UART_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

/*
 * 打开并配置串口：8N1、无流控、原始数据模式、关闭回显。
 * device: 串口设备路径，例如 "/dev/ttyS1"
 * baudrate: 波特率，仅支持 9600 和 115200
 * 返回: 成功返回 fd，失败返回 -1
 */
int uart_open(const char *device, int baudrate);

/*
 * 发送数据，直到 len 字节全部写完。
 * 返回: 实际发送的字节数，失败返回 -1
 */
ssize_t uart_send(int fd, const void *buf, size_t len);

/*
 * 接收数据。
 * timeout_ms: -1 无限等待，0 立即返回，>0 最多等待指定毫秒数
 * 返回: 实际接收的字节数，超时返回 0，失败返回 -1
 */
ssize_t uart_recv(int fd, void *buf, size_t len, int timeout_ms);

/*
 * 关闭串口。
 * 返回: 成功返回 0，失败返回 -1
 */
int uart_close(int fd);

#endif /* DEMS_UART_H */

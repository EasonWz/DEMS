#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

#include "uart.h"

#define TEST_DEVICE_DEFAULT "/dev/ttyS1"
#define TEST_BAUDRATE       115200
#define TEST_TIMEOUT_MS     500

static int g_pass = 0;
static int g_fail = 0;

static uint64_t now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

static void check(const char *name, int cond)
{
    if (cond) {
        g_pass++;
        printf("[PASS] %s\n", name);
    } else {
        g_fail++;
        printf("[FAIL] %s\n", name);
    }
}

/* 接收 len 字节（循环读取直到收齐或超时），返回实际收到的字节数 */
static ssize_t recv_all(int fd, void *buf, size_t len, int timeout_ms)
{
    unsigned char *p = (unsigned char *)buf;
    size_t total = 0;
    uint64_t deadline = now_ms() + (uint64_t)timeout_ms;

    while (total < len) {
        uint64_t now = now_ms();
        int remain;
        ssize_t n;

        if (now >= deadline) {
            break;
        }
        remain = (int)(deadline - now);
        n = uart_recv(fd, p + total, len - total, remain);
        if (n <= 0) {
            break;
        }
        total += (size_t)n;
    }
    return (ssize_t)total;
}

int main(int argc, char *argv[])
{
    const char *device = (argc > 1) ? argv[1] : TEST_DEVICE_DEFAULT;
    const char *hello = "Hello DEMS";
    const unsigned char binary[] = { 0x00, 0x01, 0x00, 0xFF, 0x0A, 0x00, 0x55, 0xAA };
    unsigned char rx[64];
    int fd;

    printf("UART test device: %s, baudrate: %d\n", device, TEST_BAUDRATE);

    /* 1. 打开串口 */
    fd = uart_open(device, TEST_BAUDRATE);
    check("open device", fd >= 0);
    if (fd < 0) {
        printf("Result: %d passed, %d failed\n", g_pass, g_fail);
        return 1;
    }

    /* 2. 打开不存在的串口 */
    check("open nonexistent device", uart_open("/dev/ttyNOTEXIST", TEST_BAUDRATE) < 0);

    /* 3. 发送 Hello DEMS，回环收到相同内容 */
    {
        ssize_t tx, r;
        memset(rx, 0, sizeof(rx));
        tx = uart_send(fd, hello, strlen(hello));
        r = recv_all(fd, rx, strlen(hello), TEST_TIMEOUT_MS);
        check("send Hello DEMS", tx == (ssize_t)strlen(hello));
        check("loopback Hello DEMS",
              r == (ssize_t)strlen(hello) && memcmp(rx, hello, strlen(hello)) == 0);
    }

    /* 4. 发送包含 0x00 的二进制数据 */
    {
        ssize_t tx, r;
        memset(rx, 0xCC, sizeof(rx));
        tx = uart_send(fd, binary, sizeof(binary));
        r = recv_all(fd, rx, sizeof(binary), TEST_TIMEOUT_MS);
        check("send binary with 0x00",
              tx == (ssize_t)sizeof(binary) &&
              r == (ssize_t)sizeof(binary) &&
              memcmp(rx, binary, sizeof(binary)) == 0);
    }

    /* 5. 无数据时等待 100ms，超时返回 0 */
    {
        uint64_t start, elapsed;
        ssize_t r;

        start = now_ms();
        r = uart_recv(fd, rx, sizeof(rx), 100);
        elapsed = now_ms() - start;
        check("recv timeout 100ms returns 0", r == 0 && elapsed >= 100);
    }

    /* 6. 连续收发 100 次，数据一致 */
    {
        int ok = 1;
        for (int i = 0; i < 100; i++) {
            unsigned char tx_buf[8] = { 0x00, (unsigned char)i, 0xAA, 0x55, 0x01, 0x00, 0x02, 0x03 };
            ssize_t tx, r;

            memset(rx, 0, sizeof(rx));
            tx = uart_send(fd, tx_buf, sizeof(tx_buf));
            r = recv_all(fd, rx, sizeof(tx_buf), TEST_TIMEOUT_MS);
            if (tx != (ssize_t)sizeof(tx_buf) ||
                r != (ssize_t)sizeof(tx_buf) ||
                memcmp(rx, tx_buf, sizeof(tx_buf)) != 0) {
                ok = 0;
                break;
            }
        }
        check("send/recv 100 times", ok);
    }

    /* 7. 关闭串口 */
    check("close device", uart_close(fd) == 0);

    printf("Result: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}

#include "uart.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

int uart_open(const char *device, int baudrate)
{
    struct termios tio;
    speed_t speed;
    int fd;

    if (device == NULL) {
        errno = EINVAL;
        return -1;
    }

    switch (baudrate) {
    case 9600:
        speed = B9600;
        break;
    case 115200:
        speed = B115200;
        break;
    default:
        errno = EINVAL;
        return -1;
    }

    fd = open(device, O_RDWR | O_NOCTTY);
    if (fd < 0) {
        return -1;
    }

    if (tcgetattr(fd, &tio) != 0) {
        close(fd);
        return -1;
    }

    /* 原始数据模式：8N1、无流控、关闭回显与换行转换 */
    cfmakeraw(&tio);
    tio.c_iflag &= ~(IXON | IXOFF | IXANY);
    tio.c_cflag &= ~(CRTSCTS | CSTOPB | PARENB | CSIZE);
    tio.c_cflag |= CS8 | CLOCAL | CREAD;
    tio.c_cc[VMIN]  = 1;
    tio.c_cc[VTIME] = 0;

    if (cfsetispeed(&tio, speed) != 0 || cfsetospeed(&tio, speed) != 0) {
        close(fd);
        return -1;
    }

    if (tcsetattr(fd, TCSANOW, &tio) != 0) {
        close(fd);
        return -1;
    }

    tcflush(fd, TCIOFLUSH);
    return fd;
}

ssize_t uart_send(int fd, const void *buf, size_t len)
{
    const unsigned char *p = (const unsigned char *)buf;
    size_t total = 0;

    if (buf == NULL && len > 0) {
        errno = EINVAL;
        return -1;
    }

    while (total < len) {
        ssize_t n = write(fd, p + total, len - total);
        if (n < 0) {
            if (errno == EINTR) {
                /* 被信号中断，重试剩余数据 */
                continue;
            }
            return -1;
        }
        if (n == 0) {
            break;
        }
        /* 可能只写入部分数据，继续发送剩余部分 */
        total += (size_t)n;
    }

    return (ssize_t)total;
}

ssize_t uart_recv(int fd, void *buf, size_t len, int timeout_ms)
{
    struct pollfd pfd;
    int ret;

    if (buf == NULL && len > 0) {
        errno = EINVAL;
        return -1;
    }

    pfd.fd = fd;
    pfd.events = POLLIN;
    pfd.revents = 0;

    do {
        ret = poll(&pfd, 1, timeout_ms);
    } while (ret < 0 && errno == EINTR);

    if (ret < 0) {
        return -1;
    }
    if (ret == 0) {
        /* 超时 */
        return 0;
    }

    if (pfd.revents & POLLIN) {
        ssize_t n;

        do {
            n = read(fd, buf, len);
        } while (n < 0 && errno == EINTR);

        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return 0;
            }
            return -1;
        }
        return n;
    }

    if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) {
        errno = EIO;
        return -1;
    }

    return 0;
}

int uart_close(int fd)
{
    if (fd < 0) {
        errno = EBADF;
        return -1;
    }
    return close(fd) == 0 ? 0 : -1;
}

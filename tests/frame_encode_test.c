/*
 * DEMS V0.2 / 01    Binary frame encoder checks
 * Put this file in tests/ and run from the repository root:
 * cc -std=c11 -O2 -Wall -Wextra -Icommon common/frame.c tests/frame_encode_test.c -o frame_test
 * ./frame_test
 *
 * common/frame.h declares:
 * int frame_encode(uint8_t type, uint16_t seq, const uint8_t *payload,
 *                  size_t len, uint8_t *out, size_t cap);
 * A successful call returns len + 10. Failure returns a negative value
 * without modifying out. Input and output buffers do not overlap.
 *
 * A5 5A | 01 | TYPE | SEQ (BE16) | LEN (BE16) | 0..256 bytes | CRC (BE16)
 * CRC-16/IBM-3740 covers version through the last payload byte.
 * Expected bytes are fixed test vectors, independent of the encoder.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "frame.h"

static unsigned runs, failures;

static void result(const char *name, int ok)
{
    ++runs;
    if (!ok) ++failures;
    printf("[%s] %s\n", ok ? "PASS" : "FAIL", name);
}

static void check_frame(const char *name, uint8_t type, uint16_t seq,
                        const uint8_t *payload, size_t len, size_t cap,
                        const uint8_t *expected, size_t expected_len)
{
    uint8_t buf[268];
    memset(buf, 0xCC, sizeof buf);
    int rc = frame_encode(type, seq, payload, len, buf + 1, cap);
    int ok = rc == (int)expected_len && buf[0] == 0xCC;
    if (rc != (int)expected_len)
        printf("  length: got %d, expected %u\n", rc, (unsigned)expected_len);
    for (size_t i = 0; i < sizeof buf - 1; ++i) {
        uint8_t want = i < expected_len ? expected[i] : 0xCC;
        if (buf[i + 1] != want) {
            printf("  offset %u: got %02X, expected %02X\n", (unsigned)i,
                   (unsigned)buf[i + 1], (unsigned)want);
            ok = 0;
            break;
        }
    }
    result(name, ok);
}

static void check_reject(const char *name, const uint8_t *data, size_t n, size_t cap)
{
    uint8_t buf[280];
    memset(buf, 0xCC, sizeof buf);
    int rc = frame_encode(3, 7, data, n, buf + 1, cap);
    int ok = rc < 0;
    for (size_t i = 0; i < sizeof buf; ++i)
        if (buf[i] != 0xCC) ok = 0;
    if (!ok) printf("  return %d; expected a negative result and unchanged output\n", rc);
    result(name, ok);
}

int main(void)
{
    static const uint8_t ping[] = {0xA5,0x5A,1,1,0x12,0x34,0,0,0x0E,0x4B};
    static const uint8_t pong[] = {0xA5,0x5A,1,2,0x12,0x34,0,0,0xE0,0x99};
    static const uint8_t payload[] = {0,0xFF,0xA5,0x5A,0x0A};
    static const uint8_t data[] = {0xA5,0x5A,1,3,0,1,0,5,0,0xFF,0xA5,0x5A,0x0A,0xE4,0xAA};
    static const uint8_t zero[] = {0xA5,0x5A,1,3,0,0,0,1,0,0xB4,0x7E};
    uint8_t ramp[257];
    uint8_t full[266] = {0xA5,0x5A,1,3,0xFF,0xFF,1,0};
    for (size_t i = 0; i < sizeof ramp; ++i) ramp[i] = (uint8_t)i;
    memcpy(full + 8, ramp, 256);
    full[264] = 0x2C;
    full[265] = 0xB0;

    check_frame("PING, exact fit", 1, 0x1234, NULL, 0, 10, ping, sizeof ping);
    check_frame("PONG, extra space", 2, 0x1234, NULL, 0, 266, pong, sizeof pong);
    check_frame("embedded zero, sync and LF", 3, 1, payload, 5, 15, data, sizeof data);
    check_frame("one zero byte, seq 0", 3, 0, payload, 1, 11, zero, sizeof zero);
    check_frame("256 bytes, seq 65535", 3, 65535, ramp, 256, 266, full, sizeof full);
    check_reject("one byte short", payload, 5, 14);
    check_reject("zero capacity", payload, 5, 0);
    check_reject("257 bytes, even with enough space", ramp, 257, 267);
    check_reject("NULL payload for nonzero length", NULL, 1, 11);
    result("NULL output", frame_encode(1, 0, NULL, 0, NULL, 10) < 0);
    printf("%u passed, %u failed\n", runs - failures, failures);
    return failures != 0;
}

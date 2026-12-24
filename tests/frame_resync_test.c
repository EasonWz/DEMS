/*
 * DEMS V0.2 Task 03 - resynchronization after a damaged frame.
 * From the repository root, with this file under tests/:
 * cc -std=c11 -O2 -Wall -Wextra -Icommon common/frame.c common/frame_decoder.c tests/frame_resync_test.c -o resync_test
 * ./resync_test
 *
 * The decoder must not emit a phantom frame or lose the following PONG.
 * The prefixes below end partway through a candidate or deliberately damage it.
 * No pause, reinitialization or duplicate input is inserted before the PONG.
 * These cases do not require a timer or a second frame-delivery API.
 */
#include "frame.h"
#include "frame_decoder.h"
#include <stdio.h>
#include <string.h>

static const uint8_t ping[] = {0xA5,0x5A,1,1,0x12,0x34,0,0,0x0E,0x4B};
static const uint8_t pong[] = {0xA5,0x5A,1,2,0x12,0x34,0,0,0xE0,0x99};

static int is_pong(const frame_t *f)
{
    return f->type == 2 && f->seq == 0x1234 && f->len == 0;
}

/* mode: 0 = noise, 1 = damaged prefix, 2 = valid outer DATA frame. */
static int exercise(unsigned id, const char *name, const uint8_t *prefix,
                    size_t n, int mode)
{
    frame_decoder_t d;
    frame_t f = {0};
    unsigned errors = 0, unexpected = 0, outputs = 0, pong_ok = 0, outer_ok = 0;
    int first_error = 0;
    size_t error_offset = 0;
    frame_decoder_init(&d);
    for (size_t i = 0; i < n + sizeof pong; ++i) {
        uint8_t b = i < n ? prefix[i] : pong[i - n];
        int rc = frame_decode_byte(&d, b, &f);
        if (rc < 0) {
            if (errors == 0) { first_error = rc; error_offset = i; }
            ++errors;
            continue;  /* The decoder itself owns resynchronization. */
        }
        if (rc == 0) continue;
        ++outputs;
        if (rc == 1 && i + 1 == n + sizeof pong && is_pong(&f)) {
            ++pong_ok;
        } else if (mode == 2 && rc == 1 && i + 1 == n &&
                   f.type == 3 && f.seq == 7 && f.len == sizeof ping &&
                   memcmp(f.payload, ping, sizeof ping) == 0) {
            ++outer_ok;
        } else {
            ++unexpected;
        }
    }
    int ok = pong_ok == 1 && !unexpected && outer_ok == (unsigned)(mode == 2)
             && (mode == 1 ? errors > 0 : errors == 0);
    printf("[%s] %02u %-37s PONG=%u frames=%u", ok ? "PASS" : "FAIL",
           id, name, pong_ok, outputs);
    if (errors) printf(" first_error=%d at byte[%zu]", first_error, error_offset);
    putchar('\n');
    return ok;
}

int main(void)
{
    static const uint8_t noise[] = {0,0xFF,0x5A,0xA5,0x00,0xA5,0xA5};
    static const uint8_t bad_crc[] = {0xA5,0x5A,1,1,0x12,0x34,0,0,0x0E,0x4A};
    static const uint8_t extra[] = {0xA5,0x5A,1,1,0x12,0x34,0,0,0x77,0x0E,0x4B};
    static const uint8_t too_long[] = {0xA5,0x5A,1,3,0,1,1,1};
    static const uint8_t len_four[] = {0xA5,0x5A,1,1,0x12,0x34,0,4,0x0E,0x4B};
    static const uint8_t invalid_version[] = {0xA5,0x5A,2,1,0,7,0};
    static const uint8_t truncated_header[] = {0xA5,0x5A,1,3,0,7};
    uint8_t nested[FRAME_MAX_SIZE];
    int n = frame_encode(3, 7, ping, sizeof ping, nested, sizeof nested);
    if (n != (int)(FRAME_MIN_SIZE + sizeof ping)) {
        fputs("Failed to build DATA fixture\n", stderr);
        return 2;
    }
    unsigned passed = 0;
#define RUN(id, name, p, len, mode) \
    do { passed += (unsigned)exercise(id, name, p, len, mode); } while (0)
    RUN(1, "noise and overlapping A5", noise, sizeof noise, 0);
    RUN(2, "damaged CRC", bad_crc, sizeof bad_crc, 1);
    RUN(3, "extra byte before CRC", extra, sizeof extra, 1);
    RUN(4, "oversized length 257", too_long, sizeof too_long, 1);
    RUN(5, "valid DATA contains a whole PING", nested, (size_t)n, 2);
    RUN(6, "missing final CRC byte", ping, sizeof ping - 1, 1);
    RUN(7, "missing both CRC bytes", ping, sizeof ping - 2, 1);
    RUN(8, "length 0 changed to 4", len_four, sizeof len_four, 1);
    RUN(9, "bad version, incomplete header", invalid_version, sizeof invalid_version, 1);
    RUN(10, "new SOF occupies old length field", truncated_header, sizeof truncated_header, 1);
#undef RUN
    printf("%u passed, %u failed\n", passed, 10u - passed);
    return passed == 10u ? 0 : 1;
}

/*
 * DEMS V0.2 / Task 02. Run from the repository root.
 * cc -std=c11 -O2 -Wall -Wextra -Icommon common/frame.c common/frame_decoder.c tests/frame_decode_test.c -o decode_test
 * ./decode_test
 *
 * frame_decoder.h supplies frame_decoder_t and frame_t.
 * frame_t has type, seq, len and payload[FRAME_MAX_PAYLOAD].
 * void frame_decoder_init(frame_decoder_t *d);
 * int frame_decode_byte(frame_decoder_t *d, uint8_t byte, frame_t *out);
 * Return 0 while waiting, 1 for a verified frame or a negative error.
 */
#include "frame.h"
#include "frame_decoder.h"
#include <stdio.h>
#include <string.h>

static const uint8_t ping[] = {0xA5,0x5A,1,1,0x12,0x34,0,0,0x0E,0x4B};
static const uint8_t pong[] = {0xA5,0x5A,1,2,0x12,0x34,0,0,0xE0,0x99};
static const uint8_t data[] = {
    0xA5,0x5A,1,3,0,1,0,5, 0x00,0xFF,0xA5,0x5A,0x0A, 0xE4,0xAA
};

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "FAIL %s, line %d: %s\n", __func__, __LINE__, #expr); \
    return 0; \
} } while (0)

static int match(const frame_t *f, uint8_t type, uint16_t seq,
                 const uint8_t *payload, size_t len)
{
    return f->type == type && f->seq == seq && f->len == len &&
           (len == 0 || memcmp(f->payload, payload, len) == 0);
}

/* Every byte except the last must return 0. */
static int feed(frame_decoder_t *d, frame_t *f, const uint8_t *p, size_t n, int last)
{
    for (size_t i = 0; i < n; ++i) {
        int want = (i+1 == n) ? last : 0;
        int got = frame_decode_byte(d, p[i], f);
        if (want < 0 ? got >= 0 : got != want) {
            fprintf(stderr, "offset %zu, byte %02X: got %d, expected %s\n",
                    i, (unsigned)p[i], got, want < 0 ? "error" : want ? "ready" : "more");
            return 0;
        }
    }
    return 1;
}

static int consecutive(void)
{
    frame_decoder_t d;
    frame_t f = {0};
    frame_decoder_init(&d);
    CHECK(feed(&d, &f, ping, sizeof ping, 1));
    CHECK(match(&f, 1, 0x1234, NULL, 0));
    CHECK(feed(&d, &f, pong, sizeof pong, 1));
    CHECK(match(&f, 2, 0x1234, NULL, 0));
    CHECK(feed(&d, &f, data, sizeof data, 1));
    CHECK(match(&f, 3, 1, data + 8, 5));
    return 1;
}

static int every_split(void)
{
    for (size_t split = 1; split < sizeof data; ++split) {
        frame_decoder_t d;
        frame_t f = {0};
        frame_decoder_init(&d);
        CHECK(feed(&d, &f, data, split, 0));
        CHECK(feed(&d, &f, data + split, sizeof data - split, 1));
        CHECK(match(&f, 3, 1, data + 8, 5));
    }
    return 1;
}

static int all_lengths(void)
{
    frame_decoder_t d;
    frame_t f = {0};
    uint8_t payload[256], wire[266];
    frame_decoder_init(&d);
    for (size_t i = 0; i < sizeof payload; ++i) payload[i] = (uint8_t)i;
    for (size_t n = 0; n <= sizeof payload; ++n) {
        uint16_t seq = n == 256 ? 0xFFFFu : (uint16_t)(n * 101u);
        int encoded = frame_encode(3, seq, payload, n, wire, sizeof wire);
        CHECK(encoded == (int)n + 10);
        CHECK(feed(&d, &f, wire, (size_t)encoded, 1));
        CHECK(match(&f, 3, seq, payload, n));
    }
    return 1;
}

static int independent_streams(void)
{
    frame_decoder_t a, b;
    frame_t x = {0}, y = {0};
    frame_decoder_init(&a);
    frame_decoder_init(&b);
    CHECK(feed(&a, &x, data, 11, 0));
    CHECK(feed(&b, &y, ping, 7, 0));
    CHECK(feed(&a, &x, data + 11, sizeof data - 11, 1));
    CHECK(feed(&b, &y, ping + 7, sizeof ping - 7, 1));
    CHECK(match(&x, 3, 1, data + 8, 5) && match(&y, 1, 0x1234, NULL, 0));
    return 1;
}

static int crc_rejection(void)
{
    frame_decoder_t d;
    frame_t f = {0};
    uint8_t bad[sizeof data];
    /* Corrupt each bit from TYPE through CRC, excluding LEN. */
    for (size_t pos = 3; pos < sizeof data; ++pos) {
        if (pos == 6 || pos == 7) continue;
        for (unsigned bit = 0; bit < 8; ++bit) {
            frame_decoder_init(&d);
            memcpy(bad, data, sizeof bad);
            bad[pos] ^= (uint8_t)(1u << bit);
            CHECK(feed(&d, &f, bad, sizeof bad, -1));
            CHECK(feed(&d, &f, ping, sizeof ping, 1));
            CHECK(match(&f, 1, 0x1234, NULL, 0));
        }
    }
    return 1;
}

static int invalid_headers(void)
{
    frame_decoder_t d;
    frame_t f = {0};
    const uint8_t bad[][8] = {
        {0xA5,0x5A,1,3,0,1,1,1},         /* LEN 257 */
        {0xA5,0x5A,1,3,0,1,0xFF,0xFF},   /* LEN 65535 */
        {0xA5,0x5A,2,3,0,1,0,0}          /* Unknown version */
    };
    for (size_t k = 0; k < sizeof bad / sizeof bad[0]; ++k) {
        int rc = 0;
        frame_decoder_init(&d);
        for (size_t i = 0; i < sizeof bad[k]; ++i) {
            rc = frame_decode_byte(&d, bad[k][i], &f);
            CHECK(rc <= 0);
            if (rc < 0) break;
        }
        CHECK(rc < 0);
        CHECK(feed(&d, &f, ping, sizeof ping, 1));
        CHECK(match(&f, 1, 0x1234, NULL, 0));
    }
    return 1;
}

int main(void)
{
    const struct { const char *name; int (*test)(void); } cases[] = {
        {"consecutive PING, PONG, DATA", consecutive},
        {"14 possible splits, embedded SOF and LF", every_split},
        {"lengths 0..256 and sequence limits", all_lengths},
        {"two interleaved decoders", independent_streams},
        {"80 single-bit errors and recovery", crc_rejection},
        {"reject invalid headers by byte 8", invalid_headers}
    };
    unsigned passed = 0;
    const unsigned total = (unsigned)(sizeof cases / sizeof cases[0]);
    for (unsigned i = 0; i < total; ++i) {
        int ok = cases[i].test();
        printf("[%s] %s\n", ok ? "PASS" : "FAIL", cases[i].name);
        passed += (unsigned)ok;
    }
    printf("%u passed, %u failed\n", passed, total - passed);
    return passed == total ? 0 : 1;
}

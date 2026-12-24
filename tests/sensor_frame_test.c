/*
 * DEMS V0.2 Task 06 - 传感器数据 + 协议帧综合测试（用例 19~21）。
 * 完整链路：模拟传感器数据 -> sensor_data_encode(TLV) -> frame_encode(TYPE=0x03)
 *           -> 字节流传输 -> frame_decoder(CRC校验) -> sensor_data_decode(TLV)
 *
 * 从仓库根目录编译运行:
 *   cc -std=c11 -O2 -Wall -Wextra -Icommon \
 *      common/tlv.c common/sensor_data.c common/frame.c common/frame_decoder.c \
 *      tests/sensor_frame_test.c -o sensor_frame_test
 *   ./sensor_frame_test
 */
#include <stdio.h>
#include <string.h>

#include "frame.h"
#include "frame_decoder.h"
#include "sensor_data.h"
#include "tlv.h"

#define CHECK(cond) do { \
    if (!(cond)) { \
        printf("  FAIL %s:%d: %s\n", __func__, __LINE__, #cond); \
        return 0; \
    } \
} while (0)

/* 19 传感器数据经过完整协议编解码，前后数据一致 */
static int t19_full_pipeline(void)
{
    sensor_data_t tx;
    sensor_data_t rx;
    uint8_t payload[64];
    uint8_t wire[128];
    frame_decoder_t decoder;
    frame_t frame;
    int plen;
    int flen;
    int i;

    memset(&tx, 0, sizeof tx);
    tx.present = SENSOR_PRESENT_ALL;
    tx.temperature = -1234; /* -12.34℃ */
    tx.humidity = 5678;     /* 56.78%RH */
    tx.light = 10000;       /* Lux */
    tx.adc = 4095;
    tx.key = 1;

    /* 1) 传感器业务编码 -> TLV */
    plen = sensor_data_encode(&tx, payload, sizeof payload);
    CHECK(plen > 0);

    /* 2) Frame 编码（TYPE=0x03 DATA） */
    flen = frame_encode(0x03, 0x1234, payload, (size_t)plen, wire, sizeof wire);
    CHECK(flen == plen + (int)FRAME_HEADER_SIZE + (int)FRAME_CRC_SIZE);
    CHECK(flen <= (int)FRAME_MAX_SIZE);

    /* 3) 模拟字节流传输 + Frame 解码与 CRC 校验（逐字节） */
    frame_decoder_init(&decoder);
    memset(&frame, 0, sizeof frame);
    for (i = 0; i < flen; i++) {
        int rc = frame_decode_byte(&decoder, wire[i], &frame);
        if (i + 1 == flen) {
            CHECK(rc == FRAME_DECODER_FRAME_READY);
        } else {
            CHECK(rc == FRAME_DECODER_OK);
        }
    }
    CHECK(frame.type == 0x03U);
    CHECK(frame.seq == 0x1234U);
    CHECK(frame.len == (uint16_t)plen);
    CHECK(memcmp(frame.payload, payload, (size_t)plen) == 0);

    /* 4) TLV 解码 -> 传感器业务解码 */
    memset(&rx, 0, sizeof rx);
    CHECK(sensor_data_decode(frame.payload, frame.len, &rx) == SENSOR_OK);

    /* 5) 比较原始数据与接收数据 */
    CHECK(rx.present == tx.present);
    CHECK(rx.temperature == tx.temperature);
    CHECK(rx.humidity == tx.humidity);
    CHECK(rx.light == tx.light);
    CHECK(rx.adc == tx.adc);
    CHECK(rx.key == tx.key);
    return 1;
}

/* 20 携带未知TLV的DATA帧能够正常提取已知传感器数据 */
static int t20_data_frame_with_unknown_tlv(void)
{
    uint8_t payload[64];
    uint8_t wire[128];
    tlv_writer_t w;
    frame_decoder_t decoder;
    frame_t frame;
    sensor_data_t out;
    const uint8_t unk1[3] = {0xDE, 0xAD, 0xBE};
    const uint8_t unk2[2] = {0xA5, 0x5A};
    const uint8_t temp_v[2] = {0x01, 0x02}; /* 258 -> 2.58℃ */
    const uint8_t key_v[1] = {0x00};        /* 释放 */
    int plen;
    int flen;
    int rc = 0;
    size_t i;

    tlv_writer_init(&w, payload, sizeof payload);
    CHECK(tlv_write(&w, 0x77, unk1, sizeof unk1) > 0);        /* 未知类型 */
    CHECK(tlv_write(&w, SENSOR_TYPE_TEMPERATURE, temp_v, 2U) > 0);
    CHECK(tlv_write(&w, 0xAA, NULL, 0U) > 0);                 /* 未知类型空值 */
    CHECK(tlv_write(&w, SENSOR_TYPE_KEY, key_v, 1U) > 0);
    CHECK(tlv_write(&w, 0x80, unk2, sizeof unk2) > 0);        /* 未知类型 */
    plen = (int)tlv_writer_size(&w);

    flen = frame_encode(0x03, 0x0007, payload, (size_t)plen, wire, sizeof wire);
    CHECK(flen == plen + 10);

    frame_decoder_init(&decoder);
    memset(&frame, 0, sizeof frame);
    for (i = 0; i < (size_t)flen; i++) {
        rc = frame_decode_byte(&decoder, wire[i], &frame);
        CHECK(rc >= 0);
    }
    CHECK(rc == FRAME_DECODER_FRAME_READY);
    CHECK(frame.type == 0x03U && frame.seq == 7U && frame.len == (uint16_t)plen);

    memset(&out, 0x5A, sizeof out);
    CHECK(sensor_data_decode(frame.payload, frame.len, &out) == SENSOR_OK);
    CHECK(out.present == (SENSOR_PRESENT_TEMPERATURE | SENSOR_PRESENT_KEY));
    CHECK(out.temperature == 258);
    CHECK(out.key == 0);
    CHECK(out.humidity == 0 && out.light == 0 && out.adc == 0);
    return 1;
}

/* 21 超过256字节的TLV组合无法装入现有协议帧，并得到正确的错误处理 */
static int t21_tlv_too_large_for_frame(void)
{
    uint8_t tlv_buf[600];
    uint8_t big[100];
    uint8_t frame_buf[300];
    uint8_t wire[300];
    uint8_t payload256[256];
    uint8_t payload257[257];
    uint8_t unk250[250];
    uint8_t unk251[251];
    tlv_writer_t w;
    frame_decoder_t decoder;
    frame_t frame;
    sensor_data_t out;
    const uint8_t temp_v[2] = {0x01, 0x02};
    unsigned i;
    int n;

    for (i = 0; i < sizeof big; i++) big[i] = (uint8_t)i;
    for (i = 0; i < sizeof unk250; i++) unk250[i] = (uint8_t)(i ^ 0xA5U);
    for (i = 0; i < sizeof unk251; i++) unk251[i] = (uint8_t)(i ^ 0x5AU);

    /* 1) TLV 本身可正常编码出 306 字节 > 协议帧最大载荷 256 */
    tlv_writer_init(&w, tlv_buf, sizeof tlv_buf);
    CHECK(tlv_write(&w, 0x70, big, 100U) == 102);
    CHECK(tlv_write(&w, 0x70, big, 100U) == 102);
    CHECK(tlv_write(&w, 0x70, big, 100U) == 102);
    CHECK(tlv_writer_size(&w) == 306U);

    memset(frame_buf, 0xCC, sizeof frame_buf);
    n = frame_encode(0x03, 1, tlv_buf, 306U, frame_buf, sizeof frame_buf);
    CHECK(n == FRAME_ERR_TOO_LONG);
    for (i = 0; i < sizeof frame_buf; i++) {
        CHECK(frame_buf[i] == 0xCC); /* 失败不得修改输出缓冲区 */
    }

    /* 2) 边界: TLV 组合恰好 256 字节可以装入 DATA 帧并还原 */
    tlv_writer_init(&w, payload256, sizeof payload256);
    CHECK(tlv_write(&w, SENSOR_TYPE_TEMPERATURE, temp_v, 2U) == 4);
    CHECK(tlv_write(&w, 0x77, unk250, sizeof unk250) == 252);
    CHECK(tlv_writer_size(&w) == 256U);

    n = frame_encode(0x03, 2, payload256, 256U, wire, sizeof wire);
    CHECK(n == 266); /* 8 字节头 + 256 载荷 + 2 字节 CRC */
    frame_decoder_init(&decoder);
    memset(&frame, 0, sizeof frame);
    for (i = 0; i < (size_t)n; i++) {
        CHECK(frame_decode_byte(&decoder, wire[i], &frame) >= 0);
    }
    CHECK(frame.type == 0x03U && frame.seq == 2U && frame.len == 256U);
    memset(&out, 0, sizeof out);
    CHECK(sensor_data_decode(frame.payload, frame.len, &out) == SENSOR_OK);
    CHECK(out.present == SENSOR_PRESENT_TEMPERATURE && out.temperature == 258);

    /* 3) 边界+1: TLV 组合 257 字节无法装入协议帧 */
    tlv_writer_init(&w, payload257, sizeof payload257);
    CHECK(tlv_write(&w, SENSOR_TYPE_TEMPERATURE, temp_v, 2U) == 4);
    CHECK(tlv_write(&w, 0x77, unk251, sizeof unk251) == 253);
    CHECK(tlv_writer_size(&w) == 257U);

    memset(frame_buf, 0xCC, sizeof frame_buf);
    n = frame_encode(0x03, 3, payload257, 257U, frame_buf, sizeof frame_buf);
    CHECK(n == FRAME_ERR_TOO_LONG);
    for (i = 0; i < sizeof frame_buf; i++) {
        CHECK(frame_buf[i] == 0xCC);
    }

    /* 4) 载荷合法但输出缓冲区容量不足: 正确报错且不修改输出 */
    {
        uint8_t small[265];
        memset(small, 0xCC, sizeof small);
        n = frame_encode(0x03, 4, payload256, 256U, small, sizeof small);
        CHECK(n == FRAME_ERR_NO_SPACE);
        for (i = 0; i < sizeof small; i++) {
            CHECK(small[i] == 0xCC);
        }
    }
    return 1;
}

int main(void)
{
    static const struct {
        const char *id;
        const char *name;
        int (*fn)(void);
    } cases[] = {
        {"19", "传感器数据完整协议编解码前后一致", t19_full_pipeline},
        {"20", "携带未知TLV的DATA帧正常提取已知数据", t20_data_frame_with_unknown_tlv},
        {"21", "超过256字节的TLV组合无法装入协议帧", t21_tlv_too_large_for_frame}
    };
    unsigned total = (unsigned)(sizeof cases / sizeof cases[0]);
    unsigned passed = 0;
    unsigned i;

    for (i = 0; i < total; i++) {
        int ok = cases[i].fn();
        printf("[%s] %s %s\n", ok ? "PASS" : "FAIL", cases[i].id, cases[i].name);
        passed += (unsigned)ok;
    }
    printf("%u passed, %u failed\n", passed, total - passed);
    return passed == total ? 0 : 1;
}

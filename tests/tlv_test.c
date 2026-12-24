/*
 * DEMS V0.2 Task 06-A - 通用 TLV 模块测试（用例 01~10）。
 * 从仓库根目录编译运行:
 *   cc -std=c11 -O2 -Wall -Wextra -Icommon \
 *      common/tlv.c tests/tlv_test.c -o tlv_test
 *   ./tlv_test
 */
#include <stdio.h>
#include <string.h>

#include "tlv.h"

#define CHECK(cond) do { \
    if (!(cond)) { \
        printf("  FAIL %s:%d: %s\n", __func__, __LINE__, #cond); \
        return 0; \
    } \
} while (0)

/* 01 单条TLV编码与解码 */
static int t01_single(void)
{
    uint8_t buf[16];
    const uint8_t value[2] = {0x12, 0x34};
    tlv_writer_t w;
    tlv_reader_t r;
    tlv_t item;
    int n;

    tlv_writer_init(&w, buf, sizeof buf);
    CHECK(tlv_writer_size(&w) == 0U);
    CHECK(tlv_writer_remaining(&w) == sizeof buf);

    n = tlv_write(&w, 0x01, value, sizeof value);
    CHECK(n == 4);
    CHECK(tlv_writer_size(&w) == 4U);
    CHECK(tlv_writer_remaining(&w) == sizeof buf - 4U);
    CHECK(buf[0] == 0x01 && buf[1] == 0x02 && buf[2] == 0x12 && buf[3] == 0x34);

    tlv_reader_init(&r, buf, 4U);
    CHECK(tlv_read_next(&r, &item) == TLV_OK);
    CHECK(item.type == 0x01 && item.len == 2U);
    CHECK(item.value[0] == 0x12 && item.value[1] == 0x34);
    CHECK(tlv_read_next(&r, &item) == TLV_END); /* 正常结束 */
    CHECK(tlv_reader_remaining(&r) == 0U);
    return 1;
}

/* 02 多条TLV连续编码与遍历 */
static int t02_multiple(void)
{
    uint8_t buf[32];
    const uint8_t v1[2] = {0xAA, 0xBB};
    const uint8_t v3[3] = {0x01, 0x02, 0x03};
    tlv_writer_t w;
    tlv_reader_t r;
    tlv_t item;
    const uint8_t types[3] = {0x01, 0x02, 0x03};
    const uint8_t lens[3] = {2, 0, 3};
    unsigned i;

    tlv_writer_init(&w, buf, sizeof buf);
    CHECK(tlv_write(&w, 0x01, v1, 2U) == 4);
    CHECK(tlv_write(&w, 0x02, NULL, 0U) == 2);
    CHECK(tlv_write(&w, 0x03, v3, 3U) == 5);
    CHECK(tlv_writer_size(&w) == 11U);
    CHECK(tlv_writer_remaining(&w) == sizeof buf - 11U);

    tlv_reader_init(&r, buf, tlv_writer_size(&w));
    for (i = 0; i < 3U; i++) {
        CHECK(tlv_read_next(&r, &item) == TLV_OK);
        CHECK(item.type == types[i]);
        CHECK(item.len == lens[i]);
    }
    CHECK(tlv_read_next(&r, &item) == TLV_END);
    return 1;
}

/* 03 零长度Value */
static int t03_zero_length(void)
{
    uint8_t buf[16];
    const uint8_t v2 = 0x55;
    tlv_writer_t w;
    tlv_reader_t r;
    tlv_t item;
    uint8_t dummy = 0x99;

    tlv_writer_init(&w, buf, sizeof buf);
    CHECK(tlv_write(&w, 0x0A, NULL, 0U) == 2);
    /* 零长度时传非 NULL 指针也允许 */
    CHECK(tlv_write(&w, 0x0B, &dummy, 0U) == 2);
    CHECK(tlv_write(&w, 0x0C, &v2, 1U) == 3);
    CHECK(buf[0] == 0x0A && buf[1] == 0x00);

    tlv_reader_init(&r, buf, tlv_writer_size(&w));
    CHECK(tlv_read_next(&r, &item) == TLV_OK);
    CHECK(item.type == 0x0A && item.len == 0U);
    CHECK(tlv_read_next(&r, &item) == TLV_OK);
    CHECK(item.type == 0x0B && item.len == 0U);
    /* 零长度 TLV 之后的 TLV 仍能正确解析 */
    CHECK(tlv_read_next(&r, &item) == TLV_OK);
    CHECK(item.type == 0x0C && item.len == 1U && item.value[0] == 0x55);
    CHECK(tlv_read_next(&r, &item) == TLV_END);
    return 1;
}

/* 04 最大255字节Value */
static int t04_max_value(void)
{
    uint8_t buf[300];
    uint8_t value[255];
    unsigned i;
    tlv_writer_t w;
    tlv_reader_t r;
    tlv_t item;

    for (i = 0; i < sizeof value; i++) {
        value[i] = (uint8_t)i;
    }

    tlv_writer_init(&w, buf, sizeof buf);
    CHECK(tlv_write(&w, 0x33, value, sizeof value) == 257);
    CHECK(tlv_writer_size(&w) == 257U);
    CHECK(tlv_writer_remaining(&w) == sizeof buf - 257U);

    tlv_reader_init(&r, buf, 257U);
    CHECK(tlv_read_next(&r, &item) == TLV_OK);
    CHECK(item.type == 0x33 && item.len == 255U);
    CHECK(memcmp(item.value, value, sizeof value) == 0);
    CHECK(tlv_read_next(&r, &item) == TLV_END);

    /* 超过 255 字节必须拒绝，且不修改写入器 */
    tlv_writer_init(&w, buf, sizeof buf);
    CHECK(tlv_write(&w, 0x33, buf, 256U) == TLV_ERR_TOO_LONG);
    CHECK(tlv_writer_size(&w) == 0U);
    return 1;
}

/* 05 输出缓冲区容量恰好足够 */
static int t05_exact_capacity(void)
{
    uint8_t buf[7];
    const uint8_t value[5] = {0x10, 0x20, 0x30, 0x40, 0x50};
    tlv_writer_t w;
    tlv_reader_t r;
    tlv_t item;

    tlv_writer_init(&w, buf, sizeof buf);
    CHECK(tlv_write(&w, 0x09, value, sizeof value) == 7);
    CHECK(tlv_writer_size(&w) == 7U);
    CHECK(tlv_writer_remaining(&w) == 0U);
    CHECK(buf[0] == 0x09 && buf[1] == 0x05);
    CHECK(memcmp(buf + 2, value, sizeof value) == 0);

    tlv_reader_init(&r, buf, 7U);
    CHECK(tlv_read_next(&r, &item) == TLV_OK);
    CHECK(item.type == 0x09 && item.len == 5U);
    CHECK(memcmp(item.value, value, sizeof value) == 0);
    CHECK(tlv_read_next(&r, &item) == TLV_END);

    /* 已满后再写入必须失败且不越界、不修改数据 */
    CHECK(tlv_write(&w, 0x0A, NULL, 0U) == TLV_ERR_NO_SPACE);
    CHECK(tlv_writer_size(&w) == 7U);
    CHECK(tlv_write(&w, 0x0A, NULL, 0U) == TLV_ERR_NO_SPACE);
    return 1;
}

/* 06 输出缓冲区差一个字节 */
static int t06_one_byte_short(void)
{
    uint8_t buf[6];
    const uint8_t value[5] = {1, 2, 3, 4, 5};
    tlv_writer_t w;
    unsigned i;

    memset(buf, 0xCC, sizeof buf);
    tlv_writer_init(&w, buf, sizeof buf);
    CHECK(tlv_write(&w, 0x09, value, sizeof value) == TLV_ERR_NO_SPACE);
    CHECK(tlv_writer_size(&w) == 0U);
    CHECK(tlv_writer_remaining(&w) == sizeof buf);
    for (i = 0; i < sizeof buf; i++) {
        CHECK(buf[i] == 0xCC);
    }

    /* 连续写入时第二条失败: 第一条保留，第二条不写入任何字节 */
    {
        uint8_t buf2[10];
        const uint8_t v1[2] = {0x11, 0x22};
        tlv_writer_init(&w, buf2, sizeof buf2);
        memset(buf2, 0xEE, sizeof buf2);
        CHECK(tlv_write(&w, 0x01, v1, 2U) == 4);
        CHECK(tlv_writer_size(&w) == 4U);
        CHECK(tlv_write(&w, 0x02, value, 5U) == TLV_ERR_NO_SPACE); /* 需 7，剩 6 */
        CHECK(tlv_writer_size(&w) == 4U);
        for (i = 4; i < sizeof buf2; i++) {
            CHECK(buf2[i] == 0xEE);
        }
    }
    return 1;
}

/* 07 TLV头部不完整 */
static int t07_incomplete_header(void)
{
    const uint8_t one_byte[1] = {0x05};
    const uint8_t valid_then_lone[3] = {0x01, 0x00, 0x02};
    tlv_reader_t r;
    tlv_t item;

    tlv_reader_init(&r, one_byte, 1U);
    CHECK(tlv_read_next(&r, &item) == TLV_ERR_HEADER);
    CHECK(tlv_reader_remaining(&r) == 1U); /* 出错时位置不前进 */

    /* 空数据是正常结束，不是错误 */
    tlv_reader_init(&r, NULL, 0U);
    CHECK(tlv_read_next(&r, &item) == TLV_END);

    /* 正常 TLV 后剩 1 字节残头 */
    tlv_reader_init(&r, valid_then_lone, sizeof valid_then_lone);
    CHECK(tlv_read_next(&r, &item) == TLV_OK);
    CHECK(tlv_read_next(&r, &item) == TLV_ERR_HEADER);
    return 1;
}

/* 08 Length超过实际剩余数据长度 */
static int t08_length_exceeds(void)
{
    const uint8_t bad1[4] = {0x05, 0x04, 0x11, 0x22}; /* 声称 4 字节值，实际只有 2 */
    const uint8_t bad2[2] = {0x01, 0x01};             /* 声称 1 字节值，实际为 0 */
    const uint8_t ok[2] = {0x01, 0x00};               /* len=0 合法 */
    tlv_reader_t r;
    tlv_t item;

    tlv_reader_init(&r, bad1, sizeof bad1);
    CHECK(tlv_read_next(&r, &item) == TLV_ERR_LENGTH);
    CHECK(tlv_reader_remaining(&r) == sizeof bad1);

    tlv_reader_init(&r, bad2, sizeof bad2);
    CHECK(tlv_read_next(&r, &item) == TLV_ERR_LENGTH);

    tlv_reader_init(&r, ok, sizeof ok);
    CHECK(tlv_read_next(&r, &item) == TLV_OK);
    CHECK(tlv_read_next(&r, &item) == TLV_END);
    return 1;
}

/* 09 Value包含00、FF、A5、5A等特殊字节 */
static int t09_special_bytes(void)
{
    uint8_t buf[16];
    const uint8_t value[8] = {0x00, 0xFF, 0xA5, 0x5A, 0x00, 0x5A, 0xA5, 0xFF};
    static const uint8_t expect[10] = {
        0xA5, 0x08, 0x00, 0xFF, 0xA5, 0x5A, 0x00, 0x5A, 0xA5, 0xFF
    };
    tlv_writer_t w;
    tlv_reader_t r;
    tlv_t item;

    tlv_writer_init(&w, buf, sizeof buf);
    CHECK(tlv_write(&w, 0xA5, value, sizeof value) == 10);
    CHECK(memcmp(buf, expect, sizeof expect) == 0); /* 不做任何转义 */

    tlv_reader_init(&r, buf, 10U);
    CHECK(tlv_read_next(&r, &item) == TLV_OK);
    CHECK(item.type == 0xA5 && item.len == 8U);
    CHECK(memcmp(item.value, value, sizeof value) == 0);
    CHECK(tlv_read_next(&r, &item) == TLV_END);
    return 1;
}

/* 10 未知Type后仍能正确解析下一条TLV */
static int t10_unknown_type(void)
{
    uint8_t buf[32];
    const uint8_t unknown_val[3] = {0x01, 0x02, 0x03};
    const uint8_t known_val[2] = {0x12, 0x34};
    tlv_writer_t w;
    tlv_reader_t r;
    tlv_t item;

    tlv_writer_init(&w, buf, sizeof buf);
    CHECK(tlv_write(&w, 0x7F, unknown_val, sizeof unknown_val) == 5);
    CHECK(tlv_write(&w, 0xFF, NULL, 0U) == 2); /* 未知类型 + 空值 */
    CHECK(tlv_write(&w, 0x01, known_val, sizeof known_val) == 4);

    tlv_reader_init(&r, buf, tlv_writer_size(&w));

    /* 未知类型正常解出，由上层忽略 */
    CHECK(tlv_read_next(&r, &item) == TLV_OK);
    CHECK(item.type == 0x7F && item.len == 3U);
    CHECK(memcmp(item.value, unknown_val, 3U) == 0);

    CHECK(tlv_read_next(&r, &item) == TLV_OK);
    CHECK(item.type == 0xFF && item.len == 0U);

    /* 下一条已知 TLV 仍然正确 */
    CHECK(tlv_read_next(&r, &item) == TLV_OK);
    CHECK(item.type == 0x01 && item.len == 2U);
    CHECK(item.value[0] == 0x12 && item.value[1] == 0x34);
    CHECK(tlv_read_next(&r, &item) == TLV_END);
    return 1;
}

/* 附加: 非法参数检查 */
static int extra_params(void)
{
    uint8_t buf[4];
    const uint8_t v = 0x11;
    tlv_writer_t w;
    tlv_reader_t r;
    tlv_t item;

    tlv_writer_init(&w, buf, sizeof buf);
    CHECK(tlv_write(NULL, 0x01, &v, 1U) < 0);
    CHECK(tlv_write(&w, 0x01, NULL, 1U) == TLV_ERR_PARAM);
    CHECK(tlv_writer_size(&w) == 0U);
    CHECK(tlv_read_next(NULL, &item) < 0);
    tlv_reader_init(&r, buf, sizeof buf);
    CHECK(tlv_read_next(&r, NULL) < 0);
    return 1;
}

int main(void)
{
    static const struct {
        const char *id;
        const char *name;
        int (*fn)(void);
    } cases[] = {
        {"01", "单条TLV编码与解码", t01_single},
        {"02", "多条TLV连续编码与遍历", t02_multiple},
        {"03", "零长度Value", t03_zero_length},
        {"04", "最大255字节Value", t04_max_value},
        {"05", "输出缓冲区容量恰好足够", t05_exact_capacity},
        {"06", "输出缓冲区差一个字节", t06_one_byte_short},
        {"07", "TLV头部不完整", t07_incomplete_header},
        {"08", "Length超过实际剩余数据长度", t08_length_exceeds},
        {"09", "Value包含00/FF/A5/5A等特殊字节", t09_special_bytes},
        {"10", "未知Type后仍能正确解析下一条TLV", t10_unknown_type},
        {"--", "附加: 非法参数检查", extra_params}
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

/*
 * DEMS V0.2 Task 06-B - 传感器业务数据编解码测试（用例 11~18）。
 * 从仓库根目录编译运行:
 *   cc -std=c11 -O2 -Wall -Wextra -Icommon \
 *      common/tlv.c common/sensor_data.c tests/sensor_data_test.c -o sensor_data_test
 *   ./sensor_data_test
 */
#include <stdio.h>
#include <string.h>

#include "sensor_data.h"
#include "tlv.h"

#define CHECK(cond) do { \
    if (!(cond)) { \
        printf("  FAIL %s:%d: %s\n", __func__, __LINE__, #cond); \
        return 0; \
    } \
} while (0)

static int sensor_equal(const sensor_data_t *a, const sensor_data_t *b)
{
    return a->present == b->present &&
           a->temperature == b->temperature &&
           a->humidity == b->humidity &&
           a->light == b->light &&
           a->adc == b->adc &&
           a->key == b->key;
}

/* 11 五种传感器数据正常编解码 */
static int t11_all_sensors(void)
{
    sensor_data_t in;
    sensor_data_t out;
    uint8_t buf[64];
    int n;

    memset(&in, 0, sizeof in);
    in.present = SENSOR_PRESENT_ALL;
    in.temperature = 2534; /* 25.34℃ */
    in.humidity = 5678;    /* 56.78%RH */
    in.light = 10000;
    in.adc = 4095;
    in.key = 1;

    n = sensor_data_encode(&in, buf, sizeof buf);
    CHECK(n == 19);
    /* 校验大端编码 */
    static const uint8_t expect[19] = {
        0x01, 0x02, 0x09, 0xE6, /* 温度 2534 = 0x09E6 */
        0x02, 0x02, 0x16, 0x2E, /* 湿度 5678 = 0x162E */
        0x03, 0x02, 0x27, 0x10, /* 光照 10000 = 0x2710 */
        0x04, 0x02, 0x0F, 0xFF, /* ADC 4095 = 0x0FFF */
        0x05, 0x01, 0x01      /* 按键 1 */
    };
    CHECK(memcmp(buf, expect, sizeof expect) == 0);

    memset(&out, 0, sizeof out);
    CHECK(sensor_data_decode(buf, (size_t)n, &out) == SENSOR_OK);
    CHECK(sensor_equal(&out, &in));
    CHECK(out.present == SENSOR_PRESENT_ALL);
    return 1;
}

/* 12 仅发送一种传感器数据 */
static int t12_partial_sensor(void)
{
    sensor_data_t in;
    sensor_data_t out;
    uint8_t buf[64];
    int n;

    /* 只有光照有效；其他字段即使非 0 也不应被编码 */
    memset(&in, 0, sizeof in);
    in.present = SENSOR_PRESENT_LIGHT;
    in.light = 1234;
    in.temperature = 999;
    in.humidity = 888;
    in.adc = 777;
    in.key = 1;

    n = sensor_data_encode(&in, buf, sizeof buf);
    CHECK(n == 4);
    CHECK(buf[0] == 0x03 && buf[1] == 0x02 && buf[2] == 0x04 && buf[3] == 0xD2);

    memset(&out, 0x5A, sizeof out);
    CHECK(sensor_data_decode(buf, (size_t)n, &out) == SENSOR_OK);
    CHECK(out.present == SENSOR_PRESENT_LIGHT);
    CHECK(out.light == 1234);
    CHECK(out.temperature == 0 && out.humidity == 0 && out.adc == 0 && out.key == 0);

    /* 只有按键有效 */
    memset(&in, 0, sizeof in);
    in.present = SENSOR_PRESENT_KEY;
    in.key = 1;
    n = sensor_data_encode(&in, buf, sizeof buf);
    CHECK(n == 3);
    CHECK(buf[0] == 0x05 && buf[1] == 0x01 && buf[2] == 0x01);
    memset(&out, 0, sizeof out);
    CHECK(sensor_data_decode(buf, (size_t)n, &out) == SENSOR_OK);
    CHECK(out.present == SENSOR_PRESENT_KEY && out.key == 1);
    return 1;
}

/* 13 负温度编解码（16 位补码、大端） */
static int t13_negative_temperature(void)
{
    static const int16_t values[] = {-1, -100, -12345, -32768, 0, 1, 32767};
    unsigned i;

    for (i = 0; i < sizeof values / sizeof values[0]; i++) {
        sensor_data_t in;
        sensor_data_t out;
        uint8_t buf[16];
        uint16_t raw = (uint16_t)values[i];
        int n;

        memset(&in, 0, sizeof in);
        in.present = SENSOR_PRESENT_TEMPERATURE;
        in.temperature = values[i];

        n = sensor_data_encode(&in, buf, sizeof buf);
        CHECK(n == 4);
        CHECK(buf[0] == 0x01 && buf[1] == 0x02);
        CHECK(buf[2] == (uint8_t)(raw >> 8));
        CHECK(buf[3] == (uint8_t)(raw & 0xFFU));
        if (values[i] == -100) {
            CHECK(buf[2] == 0xFF && buf[3] == 0x9C); /* -100 = 0xFF9C */
        }
        if (values[i] == -32768) {
            CHECK(buf[2] == 0x80 && buf[3] == 0x00);
        }

        memset(&out, 0, sizeof out);
        CHECK(sensor_data_decode(buf, (size_t)n, &out) == SENSOR_OK);
        CHECK(out.present == SENSOR_PRESENT_TEMPERATURE);
        CHECK(out.temperature == values[i]);
    }
    return 1;
}

/* 14 传感器数据排列顺序变化 */
static int t14_order_independent(void)
{
    uint8_t buf[64];
    tlv_writer_t w;
    sensor_data_t out;
    const uint8_t key_v[1] = {0x01};
    const uint8_t light_v[2] = {0x04, 0xD2};     /* 1234 */
    const uint8_t temp_v[2] = {0xFF, 0x9C};      /* -100 */
    const uint8_t adc_v[2] = {0x0F, 0xFF};       /* 4095 */
    const uint8_t hum_v[2] = {0x16, 0x2E};       /* 5678 */

    tlv_writer_init(&w, buf, sizeof buf);
    /* 与编码默认顺序完全不同: 按键、光照、温度、ADC、湿度 */
    CHECK(tlv_write(&w, SENSOR_TYPE_KEY, key_v, 1U) > 0);
    CHECK(tlv_write(&w, SENSOR_TYPE_LIGHT, light_v, 2U) > 0);
    CHECK(tlv_write(&w, SENSOR_TYPE_TEMPERATURE, temp_v, 2U) > 0);
    CHECK(tlv_write(&w, SENSOR_TYPE_ADC, adc_v, 2U) > 0);
    CHECK(tlv_write(&w, SENSOR_TYPE_HUMIDITY, hum_v, 2U) > 0);

    memset(&out, 0, sizeof out);
    CHECK(sensor_data_decode(buf, tlv_writer_size(&w), &out) == SENSOR_OK);
    CHECK(out.present == SENSOR_PRESENT_ALL);
    CHECK(out.temperature == -100);
    CHECK(out.humidity == 5678);
    CHECK(out.light == 1234);
    CHECK(out.adc == 4095);
    CHECK(out.key == 1);
    return 1;
}

/* 15 未知传感器类型兼容 */
static int t15_unknown_sensor_type(void)
{
    uint8_t buf[64];
    tlv_writer_t w;
    sensor_data_t out;
    const uint8_t unk1[4] = {0x00, 0xFF, 0xA5, 0x5A};
    const uint8_t temp_v[2] = {0x01, 0x02}; /* 258 -> 2.58℃ */
    const uint8_t key_v[1] = {0x01};

    tlv_writer_init(&w, buf, sizeof buf);
    CHECK(tlv_write(&w, 0x77, unk1, sizeof unk1) > 0); /* 未知类型 */
    CHECK(tlv_write(&w, SENSOR_TYPE_TEMPERATURE, temp_v, 2U) > 0);
    CHECK(tlv_write(&w, 0xFE, NULL, 0U) > 0);          /* 未知类型 + 空值 */
    CHECK(tlv_write(&w, SENSOR_TYPE_KEY, key_v, 1U) > 0);

    memset(&out, 0x5A, sizeof out);
    CHECK(sensor_data_decode(buf, tlv_writer_size(&w), &out) == SENSOR_OK);
    CHECK(out.present == (SENSOR_PRESENT_TEMPERATURE | SENSOR_PRESENT_KEY));
    CHECK(out.temperature == 258);
    CHECK(out.key == 1);
    CHECK(out.humidity == 0 && out.light == 0 && out.adc == 0);
    return 1;
}

/* 16 已知类型的Length错误 */
static int t16_known_wrong_length(void)
{
    static const struct {
        uint8_t type;
        uint8_t len;
    } bad[] = {
        {SENSOR_TYPE_TEMPERATURE, 1}, {SENSOR_TYPE_TEMPERATURE, 3},
        {SENSOR_TYPE_HUMIDITY, 1},    {SENSOR_TYPE_HUMIDITY, 3},
        {SENSOR_TYPE_LIGHT, 0},       {SENSOR_TYPE_LIGHT, 1},
        {SENSOR_TYPE_ADC, 1},         {SENSOR_TYPE_ADC, 3},
        {SENSOR_TYPE_KEY, 0},         {SENSOR_TYPE_KEY, 2}
    };
    unsigned i;

    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        uint8_t buf[32];
        uint8_t value[3] = {0x11, 0x22, 0x33};
        tlv_writer_t w;
        sensor_data_t out;
        int rc;

        tlv_writer_init(&w, buf, sizeof buf);
        CHECK(tlv_write(&w, bad[i].type, value, bad[i].len) > 0);

        memset(&out, 0, sizeof out);
        rc = sensor_data_decode(buf, tlv_writer_size(&w), &out);
        CHECK(rc == SENSOR_ERR_LENGTH);
    }

    /* 在合法 TLV 之后出现长度错误，同样拒绝整份数据 */
    {
        uint8_t buf[32];
        tlv_writer_t w;
        sensor_data_t out;
        const uint8_t good_temp[2] = {0x01, 0x00};
        const uint8_t bad_hum[1] = {0x05};

        tlv_writer_init(&w, buf, sizeof buf);
        CHECK(tlv_write(&w, SENSOR_TYPE_TEMPERATURE, good_temp, 2U) > 0);
        CHECK(tlv_write(&w, SENSOR_TYPE_HUMIDITY, bad_hum, 1U) > 0);
        memset(&out, 0, sizeof out);
        CHECK(sensor_data_decode(buf, tlv_writer_size(&w), &out) == SENSOR_ERR_LENGTH);
    }
    return 1;
}

/* 17 重复传感器类型 */
static int t17_duplicate_type(void)
{
    uint8_t buf[64];
    tlv_writer_t w;
    sensor_data_t out;

    /* 重复温度 */
    {
        const uint8_t v1[2] = {0x01, 0x02};
        const uint8_t v2[2] = {0x03, 0x04};
        tlv_writer_init(&w, buf, sizeof buf);
        CHECK(tlv_write(&w, SENSOR_TYPE_TEMPERATURE, v1, 2U) > 0);
        CHECK(tlv_write(&w, SENSOR_TYPE_TEMPERATURE, v2, 2U) > 0);
        memset(&out, 0, sizeof out);
        CHECK(sensor_data_decode(buf, tlv_writer_size(&w), &out) == SENSOR_ERR_DUPLICATE);
    }

    /* 重复按键 */
    {
        const uint8_t v1[1] = {0x00};
        const uint8_t v2[1] = {0x01};
        tlv_writer_init(&w, buf, sizeof buf);
        CHECK(tlv_write(&w, SENSOR_TYPE_KEY, v1, 1U) > 0);
        CHECK(tlv_write(&w, SENSOR_TYPE_KEY, v2, 1U) > 0);
        memset(&out, 0, sizeof out);
        CHECK(sensor_data_decode(buf, tlv_writer_size(&w), &out) == SENSOR_ERR_DUPLICATE);
    }

    /* 合法类型穿插后重复湿度 */
    {
        const uint8_t light_v[2] = {0x00, 0x10};
        const uint8_t hum_v[2] = {0x01, 0x00};
        tlv_writer_init(&w, buf, sizeof buf);
        CHECK(tlv_write(&w, SENSOR_TYPE_LIGHT, light_v, 2U) > 0);
        CHECK(tlv_write(&w, SENSOR_TYPE_HUMIDITY, hum_v, 2U) > 0);
        CHECK(tlv_write(&w, SENSOR_TYPE_HUMIDITY, hum_v, 2U) > 0);
        memset(&out, 0, sizeof out);
        CHECK(sensor_data_decode(buf, tlv_writer_size(&w), &out) == SENSOR_ERR_DUPLICATE);
    }

    /* 重复的未知类型不受限制 */
    {
        const uint8_t unk[1] = {0x42};
        const uint8_t temp_v[2] = {0x00, 0x64}; /* 100 -> 1.00℃ */
        tlv_writer_init(&w, buf, sizeof buf);
        CHECK(tlv_write(&w, 0x77, unk, 1U) > 0);
        CHECK(tlv_write(&w, 0x77, unk, 1U) > 0);
        CHECK(tlv_write(&w, SENSOR_TYPE_TEMPERATURE, temp_v, 2U) > 0);
        memset(&out, 0, sizeof out);
        CHECK(sensor_data_decode(buf, tlv_writer_size(&w), &out) == SENSOR_OK);
        CHECK(out.present == SENSOR_PRESENT_TEMPERATURE && out.temperature == 100);
    }
    return 1;
}

/* 18 解析失败不污染原有输出结果 */
static int t18_no_partial_output(void)
{
    sensor_data_t out;
    sensor_data_t snapshot;
    uint8_t dup[32];
    uint8_t wrong_len[32];
    tlv_writer_t w;
    const uint8_t temp_v[2] = {0x01, 0x02};
    const uint8_t bad_key[2] = {0x00, 0x01};

    memset(&out, 0, sizeof out);
    out.present = SENSOR_PRESENT_ALL;
    out.temperature = 111;
    out.humidity = 222;
    out.light = 333;
    out.adc = 444;
    out.key = 1;
    snapshot = out;

    /* a) 重复类型失败 */
    tlv_writer_init(&w, dup, sizeof dup);
    CHECK(tlv_write(&w, SENSOR_TYPE_TEMPERATURE, temp_v, 2U) > 0);
    CHECK(tlv_write(&w, SENSOR_TYPE_TEMPERATURE, temp_v, 2U) > 0);
    CHECK(sensor_data_decode(dup, tlv_writer_size(&w), &out) == SENSOR_ERR_DUPLICATE);
    CHECK(memcmp(&out, &snapshot, sizeof out) == 0);

    /* b) 已知类型长度错误 */
    tlv_writer_init(&w, wrong_len, sizeof wrong_len);
    CHECK(tlv_write(&w, SENSOR_TYPE_TEMPERATURE, temp_v, 2U) > 0);
    CHECK(tlv_write(&w, SENSOR_TYPE_KEY, bad_key, 2U) > 0); /* 按键必须 1 字节 */
    CHECK(sensor_data_decode(wrong_len, tlv_writer_size(&w), &out) == SENSOR_ERR_LENGTH);
    CHECK(memcmp(&out, &snapshot, sizeof out) == 0);

    /* c) TLV 格式错误: 头部不完整 */
    {
        const uint8_t trunc_hdr[1] = {SENSOR_TYPE_TEMPERATURE};
        CHECK(sensor_data_decode(trunc_hdr, sizeof trunc_hdr, &out) == SENSOR_ERR_TLV);
        CHECK(memcmp(&out, &snapshot, sizeof out) == 0);
    }

    /* d) TLV 格式错误: Length 超过剩余数据 */
    {
        const uint8_t trunc_val[3] = {SENSOR_TYPE_TEMPERATURE, 0x02, 0x01};
        CHECK(sensor_data_decode(trunc_val, sizeof trunc_val, &out) == SENSOR_ERR_TLV);
        CHECK(memcmp(&out, &snapshot, sizeof out) == 0);
    }

    /* e) 非法参数不修改 out */
    CHECK(sensor_data_decode(NULL, 1U, &out) == SENSOR_ERR_PARAM);
    CHECK(memcmp(&out, &snapshot, sizeof out) == 0);
    CHECK(sensor_data_decode(dup, tlv_writer_size(&w), NULL) == SENSOR_ERR_PARAM);

    /* f) 成功后才替换结果 */
    {
        uint8_t ok[8];
        const uint8_t key_v[1] = {0x01};
        sensor_data_t fresh;
        tlv_writer_init(&w, ok, sizeof ok);
        CHECK(tlv_write(&w, SENSOR_TYPE_KEY, key_v, 1U) > 0);
        CHECK(sensor_data_decode(ok, tlv_writer_size(&w), &out) == SENSOR_OK);
        memset(&fresh, 0, sizeof fresh);
        fresh.present = SENSOR_PRESENT_KEY;
        fresh.key = 1;
        CHECK(sensor_equal(&out, &fresh));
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
        {"11", "五种传感器数据正常编解码", t11_all_sensors},
        {"12", "仅发送一种传感器数据", t12_partial_sensor},
        {"13", "负温度编解码", t13_negative_temperature},
        {"14", "传感器数据排列顺序变化", t14_order_independent},
        {"15", "未知传感器类型兼容", t15_unknown_sensor_type},
        {"16", "已知类型的Length错误", t16_known_wrong_length},
        {"17", "重复传感器类型", t17_duplicate_type},
        {"18", "解析失败不污染原有输出结果", t18_no_partial_output}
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

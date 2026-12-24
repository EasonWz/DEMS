#include <stddef.h>
#include <string.h>

#include "sensor_data.h"
#include "tlv.h"

static uint16_t sensor_decode_u16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static int16_t sensor_decode_i16(const uint8_t *p)
{
    uint16_t raw = sensor_decode_u16(p);

    if ((raw & 0x8000U) != 0U) {
        return (int16_t)((int32_t)raw - 0x10000);
    }
    return (int16_t)raw;
}

/* 编码一个 2 字节无符号字段（大端） */
static int sensor_encode_u16(tlv_writer_t *w, uint8_t type, uint16_t value)
{
    uint8_t v[2];
    int rc;

    v[0] = (uint8_t)((value >> 8) & 0xFFU);
    v[1] = (uint8_t)(value & 0xFFU);
    rc = tlv_write(w, type, v, sizeof(v));
    if (rc < 0) {
        return (rc == TLV_ERR_NO_SPACE) ? SENSOR_ERR_NO_SPACE : SENSOR_ERR_TLV;
    }
    return SENSOR_OK;
}

int sensor_data_encode(const sensor_data_t *data, uint8_t *buf, size_t cap)
{
    tlv_writer_t w;
    int rc;

    if (data == NULL || buf == NULL) {
        return SENSOR_ERR_PARAM;
    }

    tlv_writer_init(&w, buf, cap);

    if ((data->present & SENSOR_PRESENT_TEMPERATURE) != 0U) {
        /* int16_t 转 uint16_t 在 C 中按模 2^16 定义，即 16 位补码表示 */
        rc = sensor_encode_u16(&w, SENSOR_TYPE_TEMPERATURE,
                               (uint16_t)data->temperature);
        if (rc < 0) {
            return rc;
        }
    }
    if ((data->present & SENSOR_PRESENT_HUMIDITY) != 0U) {
        rc = sensor_encode_u16(&w, SENSOR_TYPE_HUMIDITY, data->humidity);
        if (rc < 0) {
            return rc;
        }
    }
    if ((data->present & SENSOR_PRESENT_LIGHT) != 0U) {
        rc = sensor_encode_u16(&w, SENSOR_TYPE_LIGHT, data->light);
        if (rc < 0) {
            return rc;
        }
    }
    if ((data->present & SENSOR_PRESENT_ADC) != 0U) {
        rc = sensor_encode_u16(&w, SENSOR_TYPE_ADC, data->adc);
        if (rc < 0) {
            return rc;
        }
    }
    if ((data->present & SENSOR_PRESENT_KEY) != 0U) {
        uint8_t key_value = data->key;

        rc = tlv_write(&w, SENSOR_TYPE_KEY, &key_value, 1U);
        if (rc < 0) {
            return (rc == TLV_ERR_NO_SPACE) ? SENSOR_ERR_NO_SPACE : SENSOR_ERR_TLV;
        }
    }

    return (int)tlv_writer_size(&w);
}

int sensor_data_decode(const uint8_t *buf, size_t len, sensor_data_t *out)
{
    tlv_reader_t reader;
    sensor_data_t tmp;

    if (out == NULL || (buf == NULL && len > 0U)) {
        return SENSOR_ERR_PARAM;
    }

    memset(&tmp, 0, sizeof(tmp));
    tlv_reader_init(&reader, buf, len);

    for (;;) {
        tlv_t item;
        int rc = tlv_read_next(&reader, &item);

        if (rc == TLV_END) {
            break;
        }
        if (rc != TLV_OK) {
            return SENSOR_ERR_TLV;
        }

        switch (item.type) {
        case SENSOR_TYPE_TEMPERATURE:
            if (item.len != 2U) {
                return SENSOR_ERR_LENGTH;
            }
            if ((tmp.present & SENSOR_PRESENT_TEMPERATURE) != 0U) {
                return SENSOR_ERR_DUPLICATE;
            }
            tmp.temperature = sensor_decode_i16(item.value);
            tmp.present |= SENSOR_PRESENT_TEMPERATURE;
            break;

        case SENSOR_TYPE_HUMIDITY:
            if (item.len != 2U) {
                return SENSOR_ERR_LENGTH;
            }
            if ((tmp.present & SENSOR_PRESENT_HUMIDITY) != 0U) {
                return SENSOR_ERR_DUPLICATE;
            }
            tmp.humidity = sensor_decode_u16(item.value);
            tmp.present |= SENSOR_PRESENT_HUMIDITY;
            break;

        case SENSOR_TYPE_LIGHT:
            if (item.len != 2U) {
                return SENSOR_ERR_LENGTH;
            }
            if ((tmp.present & SENSOR_PRESENT_LIGHT) != 0U) {
                return SENSOR_ERR_DUPLICATE;
            }
            tmp.light = sensor_decode_u16(item.value);
            tmp.present |= SENSOR_PRESENT_LIGHT;
            break;

        case SENSOR_TYPE_ADC:
            if (item.len != 2U) {
                return SENSOR_ERR_LENGTH;
            }
            if ((tmp.present & SENSOR_PRESENT_ADC) != 0U) {
                return SENSOR_ERR_DUPLICATE;
            }
            tmp.adc = sensor_decode_u16(item.value);
            tmp.present |= SENSOR_PRESENT_ADC;
            break;

        case SENSOR_TYPE_KEY:
            if (item.len != 1U) {
                return SENSOR_ERR_LENGTH;
            }
            if ((tmp.present & SENSOR_PRESENT_KEY) != 0U) {
                return SENSOR_ERR_DUPLICATE;
            }
            tmp.key = item.value[0];
            tmp.present |= SENSOR_PRESENT_KEY;
            break;

        default:
            /* 未知类型: 跳过（tlv_read_next 已按 Length 前进） */
            break;
        }
    }

    /* 全部成功后才一次性交付结果 */
    *out = tmp;
    return SENSOR_OK;
}

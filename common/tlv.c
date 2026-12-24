#include <stddef.h>
#include <string.h>

#include "tlv.h"

void tlv_writer_init(tlv_writer_t *w, uint8_t *buf, size_t cap)
{
    if (w == NULL) {
        return;
    }
    w->buf = buf;
    w->cap = (buf == NULL) ? 0U : cap;
    w->len = 0U;
}

size_t tlv_writer_size(const tlv_writer_t *w)
{
    return (w == NULL) ? 0U : w->len;
}

size_t tlv_writer_remaining(const tlv_writer_t *w)
{
    if (w == NULL || w->len >= w->cap) {
        return 0U;
    }
    return w->cap - w->len;
}

int tlv_write(tlv_writer_t *w, uint8_t type, const uint8_t *value,
              size_t value_len)
{
    size_t need;

    if (w == NULL || w->buf == NULL) {
        return TLV_ERR_PARAM;
    }
    if (value == NULL && value_len > 0U) {
        return TLV_ERR_PARAM;
    }
    if (value_len > (size_t)TLV_MAX_VALUE) {
        return TLV_ERR_TOO_LONG;
    }

    need = (size_t)TLV_HEADER_SIZE + value_len;
    if (w->len > w->cap || (w->cap - w->len) < need) {
        return TLV_ERR_NO_SPACE;
    }

    w->buf[w->len] = type;
    w->buf[w->len + 1U] = (uint8_t)value_len;
    if (value_len > 0U) {
        memcpy(&w->buf[w->len + 2U], value, value_len);
    }
    w->len += need;

    return (int)need;
}

void tlv_reader_init(tlv_reader_t *r, const uint8_t *data, size_t len)
{
    if (r == NULL) {
        return;
    }
    r->data = data;
    r->len = (data == NULL) ? 0U : len;
    r->pos = 0U;
}

size_t tlv_reader_remaining(const tlv_reader_t *r)
{
    if (r == NULL || r->pos >= r->len) {
        return 0U;
    }
    return r->len - r->pos;
}

int tlv_read_next(tlv_reader_t *r, tlv_t *out)
{
    size_t remaining;
    uint8_t type;
    uint8_t value_len;

    if (r == NULL || out == NULL) {
        return TLV_ERR_PARAM;
    }
    if (r->pos > r->len) {
        return TLV_ERR_PARAM;
    }
    if (r->pos == r->len) {
        return TLV_END;
    }

    remaining = r->len - r->pos;
    if (remaining < (size_t)TLV_HEADER_SIZE) {
        return TLV_ERR_HEADER;
    }

    type = r->data[r->pos];
    value_len = r->data[r->pos + 1U];
    if ((size_t)value_len > (remaining - (size_t)TLV_HEADER_SIZE)) {
        return TLV_ERR_LENGTH;
    }

    out->type = type;
    out->len = value_len;
    out->value = &r->data[r->pos + (size_t)TLV_HEADER_SIZE];
    r->pos += (size_t)TLV_HEADER_SIZE + (size_t)value_len;

    return TLV_OK;
}

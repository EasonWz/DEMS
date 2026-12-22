#include "ring_buffer.h"

int rb_init(ring_buffer_t *rb, uint8_t *buf, size_t size)
{
    if (rb == NULL || buf == NULL || size == 0U) {
        return RB_ERR_PARAM;
    }

    rb->buf   = buf;
    rb->size  = size;
    rb->head  = 0U;
    rb->tail  = 0U;
    rb->count = 0U;

    return RB_OK;
}

int rb_push(ring_buffer_t *rb, uint8_t data)
{
    if (rb == NULL || rb->buf == NULL || rb->size == 0U) {
        return RB_ERR_PARAM;
    }

    if (rb->count >= rb->size) {
        return RB_ERR_FULL;
    }

    rb->buf[rb->tail] = data;
    rb->tail++;
    if (rb->tail >= rb->size) {
        rb->tail = 0U;
    }
    rb->count++;

    return RB_OK;
}

int rb_pop(ring_buffer_t *rb, uint8_t *data)
{
    if (rb == NULL || data == NULL || rb->buf == NULL || rb->size == 0U) {
        return RB_ERR_PARAM;
    }

    if (rb->count == 0U) {
        return RB_ERR_EMPTY;
    }

    *data = rb->buf[rb->head];
    rb->head++;
    if (rb->head >= rb->size) {
        rb->head = 0U;
    }
    rb->count--;

    return RB_OK;
}

size_t rb_available(const ring_buffer_t *rb)
{
    if (rb == NULL) {
        return 0U;
    }
    return rb->count;
}

size_t rb_free(const ring_buffer_t *rb)
{
    if (rb == NULL || rb->count > rb->size) {
        return 0U;
    }
    return rb->size - rb->count;
}

bool rb_is_empty(const ring_buffer_t *rb)
{
    if (rb == NULL) {
        return true;
    }
    return rb->count == 0U;
}

bool rb_is_full(const ring_buffer_t *rb)
{
    if (rb == NULL) {
        return false;
    }
    return rb->count >= rb->size;
}

void rb_reset(ring_buffer_t *rb)
{
    if (rb == NULL) {
        return;
    }
    rb->head  = 0U;
    rb->tail  = 0U;
    rb->count = 0U;
}

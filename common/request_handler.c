#include <stddef.h>
#include <string.h>

#include "request_handler.h"

void request_handler_init(request_handler_t *h)
{
    if (h == NULL) {
        return;
    }

    h->has_last       = 0U;
    h->last_type      = 0U;
    h->last_seq       = 0U;
    h->business_count = 0U;
}

int request_handler_handle(request_handler_t *h, const frame_t *request,
                           frame_t *response)
{
    uint16_t req_seq;
    int result;

    if (h == NULL || request == NULL || response == NULL) {
        return REQUEST_HANDLER_IGNORED;
    }

    /* 仅处理 PING 请求（TYPE=PING、LEN=0） */
    if (request->type != (uint8_t)REQUEST_HANDLER_TYPE_PING ||
        request->len != 0U) {
        return REQUEST_HANDLER_IGNORED;
    }

    req_seq = request->seq;

    if (h->has_last != 0U &&
        h->last_type == request->type &&
        h->last_seq  == req_seq) {
        /* 最近一次请求的重复：避免重复执行业务，但仍需回复响应 */
        result = REQUEST_HANDLER_DUPLICATE;
    } else {
        /* 新请求：执行业务（以计数器模拟），更新最近请求记录 */
        h->has_last  = 1U;
        h->last_type = request->type;
        h->last_seq  = req_seq;
        h->business_count++;
        result = REQUEST_HANDLER_NEW;
    }

    /* 生成响应：TYPE=PONG、SEQ 与请求保持一致、零长度载荷 */
    memset(response, 0, sizeof(*response));
    response->type = (uint8_t)REQUEST_HANDLER_TYPE_PONG;
    response->seq  = req_seq;
    response->len  = 0U;

    return result;
}

#include "obp_transport.h"

void obp_transport_feed(int line, kf_t *decoder, const uint8_t *data, size_t len,
                        kf_cb_t callback, void *context)
{
    if (line != 1) {
        kf_feed(decoder, data, len, callback, context);
        return;
    }
    /* Bounded units fit the relay packet pool and UART queue. No framing,
     * checksum interpretation, byte escaping or delayed sync detection. */
    while (len) {
        size_t count = len > KF_RAW_RUN ? KF_RAW_RUN : len;
        callback(context, KF_RAW, data, count, 0);
        data += count;
        len -= count;
    }
}

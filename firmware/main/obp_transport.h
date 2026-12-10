#pragma once
#include "kframe.h"

/* Line 0 retains Kogger framing. Line 1 is an opaque STM32 stream: even a
 * valid Kogger management frame is payload and must never be intercepted. */
void obp_transport_feed(int line, kf_t *decoder, const uint8_t *data, size_t len,
                        kf_cb_t callback, void *context);

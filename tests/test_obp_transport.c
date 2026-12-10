#include <assert.h>
#include <string.h>
#include "obp_transport.h"
#include "sbp.h"

static uint8_t received[8192];
static size_t used, frames;
static void collect(void *ctx, kf_kind_t kind, const uint8_t *data, size_t n, unsigned flags)
{
    (void)ctx; (void)flags;
    assert(used + n <= sizeof received);
    memcpy(received + used, data, n);
    used += n;
    frames += kind == KF_FRAME;
}
int main(void)
{
    uint8_t input[8192], buf[4096], pb[4096];
    kf_t dec;
    for (size_t i=0; i<sizeof input; ++i) input[i]=(uint8_t)i;
    kf_init(&dec, buf, pb, sizeof buf);
    obp_transport_feed(1, &dec, input, sizeof input, collect, 0);
    assert(used == sizeof input && !frames && !memcmp(input, received, used));
    /* A complete, valid bridge-directed KP1 request remains opaque on STM32. */
    uint8_t request[] = {0xbb,0x55,88,1,1,0,0,0};
    uint8_t a=0,b=0;
    for (size_t i=2;i<6;++i) { a+=request[i]; b+=a; }
    request[6]=a; request[7]=b;
    used=frames=0;
    for (size_t i=0;i<sizeof request;++i)
        obp_transport_feed(1,&dec,request+i,1,collect,0);
    assert(used == sizeof request && frames == 0 && !memcmp(request,received,used));
    used=frames=0;
    obp_transport_feed(0,&dec,request,sizeof request,collect,0);
    kf_flush(&dec,true,collect,0);
    assert(used == sizeof request && frames == 1 && !memcmp(request,received,used));
    used=frames=0;
    obp_transport_feed(1,&dec,input,0,collect,0);
    assert(used==0 && frames==0);
    return 0;
}

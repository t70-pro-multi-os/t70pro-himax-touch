#include "T70Touch.h"
#include <Library/HimaxCore.h>

_Static_assert(T70_SLOTS == HM_MAX_CONTACTS, "unexpected Himax slot count");

static uint16_t scale(unsigned v, unsigned limit)
{
    return (uint16_t)((v * T70_UNIT + limit / 2u) / limit);
}

int T70Decode(const uint8_t *packet, unsigned length, unsigned angle, T70Frame *out)
{
    if (!packet || !out || angle >= 360 || angle % 90 != 0)
        return 0;
    HM_FRAME frame;
    HM_STATUS status;
    if (length == HM_REPORT_BYTES) {
        status = HmDecode(packet, length, T70_SLOTS, T70_X_MAX, T70_Y_MAX, &frame);
    } else if (length == HM_EVENT_BYTES) {
        HM_PEN pen;
        HM_STATUS penStatus;
        status = HmDecodeEvent(packet, length, T70_SLOTS, T70_X_MAX, T70_Y_MAX,
                               &frame, &pen, &penStatus);
    } else {
        return 0;
    }
    if (status != HmOk)
        return 0;
    T70Frame result = {0};
    for (unsigned i = 0; i < T70_SLOTS; ++i) {
        const HM_CONTACT *contact = &frame.Contacts[i];
        if (!contact->Active)
            continue;
        uint16_t x = scale(contact->X, T70_X_MAX);
        uint16_t y = scale(contact->Y, T70_Y_MAX);
        T70Point *p = &result.slot[i];
        p->down = 1;
        switch (angle) {
        case 0:   p->x = x;            p->y = y;            break;
        case 90:  p->x = T70_UNIT - y; p->y = x;            break;
        case 180: p->x = T70_UNIT - x; p->y = T70_UNIT - y; break;
        case 270: p->x = y;            p->y = T70_UNIT - x; break;
        }
    }
    *out = result;
    return 1;
}

#include "T70Touch.h"

/* One parallel report contains all active fingers and one final sample
 * for each lifted finger. Fields are tip, range, confidence, ID, X, Y. */
#define FINGER \
    0x05,0x0d, 0x09,0x22, 0xa1,0x02, \
    0x09,0x42, 0x09,0x32, 0x09,0x47, \
    0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x03, 0x81,0x02, \
    0x75,0x05, 0x95,0x01, 0x81,0x03, \
    0x09,0x51, 0x25,T70_SLOTS, 0x75,0x08, 0x81,0x02, \
    0x05,0x01, 0x09,0x30, 0x09,0x31, 0x26,0x00,0x40, \
    0x75,0x10, 0x95,0x02, 0x81,0x02, 0xc0

const uint8_t T70Descriptor[] = {
    0x05,0x0d, 0x09,0x04, 0xa1,0x01, 0x85,T70_INPUT_ID,
    0x09,0x54, 0x15,0x00, 0x25,T70_SLOTS, 0x75,0x08, 0x95,0x01, 0x81,0x02,
    FINGER, FINGER, FINGER, FINGER, FINGER,
    FINGER, FINGER, FINGER, FINGER, FINGER,
    0x05,0x0d, 0x85,T70_MAX_ID, 0x09,0x55, 0x15,0x00, 0x25,T70_SLOTS,
    0x75,0x08, 0x95,0x01, 0xb1,0x02, 0xc0
};
#undef FINGER
const unsigned T70DescriptorBytes = sizeof(T70Descriptor);
const uint8_t T70ContactMax[2] = { T70_MAX_ID, T70_SLOTS };

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static uint16_t get16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

int T70Encode(const T70Frame *previous, const T70Frame *current, T70Report *out)
{
    if (!previous || !current || !out)
        return -1;
    T70Report tmp = {{T70_INPUT_ID}};
    for (unsigned i = 0; i < T70_SLOTS; ++i) {
        const T70Point *now = &current->slot[i], *old = &previous->slot[i];
        if (!now->down && !old->down)
            continue;
        const T70Point *p = now->down ? now : old;
        if (p->x > T70_UNIT || p->y > T70_UNIT || p->down != 1)
            return -1;
        uint8_t *entry = tmp.bytes + 2 + T70_RECORD * tmp.bytes[1]++;
        entry[0] = now->down ? 7 : 4;
        entry[1] = (uint8_t)(i + 1);
        put16(entry + 2, p->x);
        put16(entry + 4, p->y);
    }
    if (!tmp.bytes[1])
        return 0;
    *out = tmp;
    return 1;
}

int T70Parse(const uint8_t *bytes, unsigned length, uint32_t reportID, T70Frame *out)
{
    if (!out || !bytes || reportID != T70_INPUT_ID)
        return 0;
    /* Some providers separate the report ID from the payload. */
    if (length == T70_SIZE && *bytes == reportID) {
        ++bytes;
        --length;
    }
    if (length != T70_SIZE - 1 || !bytes[0] || bytes[0] > T70_SLOTS)
        return 0;
    T70Frame frame = {0};
    unsigned seen = 0;
    for (unsigned n = 0; n < T70_SLOTS; ++n) {
        const uint8_t *p = bytes + 1 + n * T70_RECORD;
        if (n >= bytes[0]) {
            for (unsigned j = 0; j < T70_RECORD; ++j)
                if (p[j]) return 0;
            continue;
        }
        unsigned id = p[1];
        if (id < 1 || id > T70_SLOTS || (seen & (1u << id)) || (p[0] != 4 && p[0] != 7))
            return 0;
        seen |= 1u << id;
        T70Point *point = &frame.slot[id - 1];
        point->down = p[0] == 7;
        point->x = get16(p + 2);
        point->y = get16(p + 4);
        if (point->x > T70_UNIT || point->y > T70_UNIT)
            return 0;
    }
    *out = frame;
    return 1;
}

int T70ValidUUID(const char *s)
{
    if (!s) return 0;
    int nonzero = 0;
    for (unsigned i = 0; i < 36; i++) {
        char ch = s[i];
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (ch != '-') return 0;
        } else {
            if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') ||
                  (ch >= 'A' && ch <= 'F'))) return 0;
            nonzero |= ch != '0';
        }
    }
    return nonzero && !s[36];
}

#ifndef T70_TOUCH_H
#define T70_TOUCH_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    T70_SLOTS = 10, T70_X_MAX = 1400, T70_Y_MAX = 2240,
    T70_UNIT = 16384, T70_INPUT_ID = 1, T70_MAX_ID = 2,
    T70_RECORD = 6, T70_SIZE = 2 + T70_SLOTS * T70_RECORD
};

typedef struct { uint16_t x, y; uint8_t down; } T70Point;
typedef struct { T70Point slot[T70_SLOTS]; } T70Frame;
typedef struct { uint8_t bytes[T70_SIZE]; } T70Report;

#define T70_PRODUCT "T70 Pro HX83132"
#define T70_DISPLAY_UUID "displayUUID"
int T70ValidUUID(const char *uuid);

extern const uint8_t T70Descriptor[];
extern const unsigned T70DescriptorBytes;
extern const uint8_t T70ContactMax[2];

/* Angles are clockwise from the native portrait orientation. */
int T70Decode(const uint8_t *packet, unsigned length, unsigned angle, T70Frame *out);
/* Returns 1 for an input report, 0 for idle, -1 for invalid input.
 * Advance previous only after the receiver accepts the complete report. */
int T70Encode(const T70Frame *previous, const T70Frame *current, T70Report *out);
int T70Parse(const uint8_t *bytes, unsigned length, uint32_t reportID, T70Frame *out);

#ifdef __cplusplus
}
#endif
#endif

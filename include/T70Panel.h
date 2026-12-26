#ifndef T70_PANEL_H
#define T70_PANEL_H
#include "T70Touch.h"
#ifdef __cplusplus
extern "C" {
#endif
#include <Library/MtkI2cCore.h>

enum { T70_ADDR = 0x48, T70_IRQ = 9, T70_RX_OFFSET = 64, T70_DMA_SIZE = 192 };
/* Firmware words at the T70 HMXR handoff, copied by the board owner. */
typedef struct { uint32_t ready, address, irq, version; } T70Handoff;

typedef struct {
    MI_CONTROLLER *controller;
    volatile uint8_t *coherent;
    uint64_t dmaAddress;
    unsigned capacity;
    unsigned length;
    unsigned clockwise;
    T70Handoff handoff;
    /* The board owns the pins, controller, DMA and IRQ. It must revoke
     * the lease on stop or power loss before another read is attempted. */
    void *owner;
    int (*ownsPanel)(void *);
    int (*irqPending)(void *);
} T70Panel;

typedef enum {
    T70ReadOK, T70Idle, T70Unavailable, T70InvalidReport,
    T70BusError, T70UnsafeDMA, T70DispatchError
} T70Status;
int T70Ready(const T70Panel *panel);
T70Status T70Read(T70Panel *panel, T70Frame *frame);

#ifdef __cplusplus
}
#endif
#endif

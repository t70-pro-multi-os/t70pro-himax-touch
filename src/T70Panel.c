#include "T70Panel.h"
#include <Library/HimaxCore.h>

int T70Ready(const T70Panel *p)
{
    const uint64_t limit = UINT64_C(1) << 36;
    if (!p || !p->controller || !p->coherent || !p->dmaAddress ||
        p->capacity < T70_DMA_SIZE || p->dmaAddress > limit - T70_DMA_SIZE ||
        (p->dmaAddress & 63) || ((uintptr_t)p->coherent & 63) ||
        (p->length != HM_REPORT_BYTES && p->length != HM_EVENT_BYTES) ||
        p->clockwise >= 360 || p->clockwise % 90 ||
        !p->ownsPanel || !p->irqPending ||
        p->handoff.ready != 1 || p->handoff.address != T70_ADDR ||
        p->handoff.irq != T70_IRQ || p->handoff.version != 1)
        return 0;
    if (p->ownsPanel(p->owner) != 1)
        return 0;
    MI_CONTROLLER *c = p->controller;
    return c->Ready && c->DmaSafe && !c->SequenceHeld && c->RequestedHz == 400000 &&
           c->Timing.ActualHz && c->Timing.ActualHz <= 400000 &&
           c->Io.Read && c->Io.Write && c->Io.Fence && c->Io.DelayUs && c->Io.NowUs;
}

T70Status T70Read(T70Panel *p, T70Frame *frame)
{
    if (!frame || !T70Ready(p))
        return T70Unavailable;
    int pending = p->irqPending(p->owner);
    if (pending != 1)
        return pending == 0 ? T70Idle : T70Unavailable;
    MI_CONTROLLER *c = p->controller;
    uint8_t raw[HM_EVENT_BYTES];
    p->coherent[0] = HM_EVENT_COMMAND;
    c->Io.Fence(c->Io.Context);
    /* One combined write/read. A retry might consume the next frame. */
    MI_STATUS r = MiTransferTimed(c, T70_ADDR, (const MI_U8 *)p->coherent, 1,
                                  p->dmaAddress, (MI_U8 *)(p->coherent + T70_RX_OFFSET),
                                  p->length, p->dmaAddress + T70_RX_OFFSET, 10000);
    if (r == MiDmaStuck || !c->DmaSafe)
        return T70UnsafeDMA;
    if (r != MiOk)
        return T70BusError;
    c->Io.Fence(c->Io.Context);
    for (unsigned i = 0; i < p->length; i++)
        raw[i] = p->coherent[T70_RX_OFFSET+i];
    return T70Decode(raw, p->length, p->clockwise, frame) ? T70ReadOK : T70InvalidReport;
}

#pragma once
#include "T70Touch.h"
/* The caller includes Apple's IOHIDDigitizerStructs.h. Each service has
 * its own history, and dispatch is serialized on its service queue. */
struct T70Digitizer {
    T70Frame delivered{};
    uint64_t lastTime = 0;

    template<class Sink>
    bool send(uint64_t timestamp, const T70Frame& frame, Sink sink)
    {
        if (timestamp < lastTime)
            return false;
        IOHIDDigitizerTouchData fingers[T70_SLOTS] = {};
        unsigned count = 0;
        bool changed = false;
        for (unsigned i = 0; i < T70_SLOTS; ++i) {
            const auto& a = delivered.slot[i];
            const auto& b = frame.slot[i];
            if (!a.down && !b.down)
                continue;
            auto& d = fingers[count++];
            const auto& pos = b.down ? b : a;
            d.identifier = i + 1;
            d.x = static_cast<IOFixed>(pos.x) * (65536 / T70_UNIT);
            d.y = static_cast<IOFixed>(pos.y) * (65536 / T70_UNIT);
            d.touchValid = 1;
            d.inRange = d.touch = b.down;
            d.touchChanged = d.rangeChanged = a.down != b.down;
            d.positionChanged = b.down && (!a.down || a.x != b.x || a.y != b.y);
            changed |= d.touchChanged || d.positionChanged;
        }
        if (changed && !sink(timestamp, fingers, count))
            return false;
        delivered = frame;
        lastTime = timestamp;
        return true;
    }

    template<class Sink>
    bool receive(uint64_t timestamp, const uint8_t *data, unsigned length,
                 uint32_t reportID, Sink sink)
    {
        T70Frame frame{};
        return T70Parse(data, length, reportID, &frame) && send(timestamp, frame, sink);
    }
};

#pragma once
#include <IOKit/hid/IOHIDDevice.h>
#include "T70Panel.h"

/* The MT6789 platform provider calls publish after claiming the panel.
 * Consume and release contacts on its serialized, sleepable work loop. */
class T70HimaxHID final : public IOHIDDevice {
    OSDeclareDefaultStructors(T70HimaxHID)
    T70Panel *panel;
    T70Frame delivered;
    IOReturn submit(AbsoluteTime when, const T70Frame& frame);

public:
    static T70HimaxHID *publish(IOService *owner, T70Panel *bus, const char *displayUUID);
    T70Status processInterrupt(AbsoluteTime when);
    IOReturn releaseContacts(AbsoluteTime when);
    void handleStop(IOService *provider) override;
    OSString *newProductString() const override;
    OSString *newTransportString() const override;
    IOReturn newReportDescriptor(IOMemoryDescriptor **out) const override;
    using IOHIDDevice::getReport;
    IOReturn getReport(IOMemoryDescriptor *out, IOHIDReportType type, IOOptionBits options) override;
};

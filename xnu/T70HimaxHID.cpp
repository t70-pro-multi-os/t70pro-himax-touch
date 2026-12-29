#include "T70HimaxHID.hpp"
#include <libkern/c++/OSString.h>
#include <kern/clock.h>

OSDefineMetaClassAndStructors(T70HimaxHID, IOHIDDevice)

T70HimaxHID *T70HimaxHID::publish(IOService *owner, T70Panel *bus, const char *uuid)
{
    if (!owner || !T70Ready(bus) || !T70ValidUUID(uuid))
        return nullptr;
    T70HimaxHID *d = new T70HimaxHID;
    if (!d) return nullptr;
    d->panel = bus;
    d->delivered = {};
    if (!d->init() || !d->setProperty(kIOHIDDisplayIntegratedKey, true) ||
        !d->setProperty(kIOHIDBuiltInKey, true) || !d->setProperty(T70_DISPLAY_UUID, uuid) ||
        !d->attach(owner)) {
        d->release();
        return nullptr;
    }
    d->setName(T70_PRODUCT);
    if (!d->start(owner)) {
        d->detach(owner);
        d->release();
        return nullptr;
    }
    return d;
}

OSString *T70HimaxHID::newProductString() const { return OSString::withCString(T70_PRODUCT); }
OSString *T70HimaxHID::newTransportString() const { return OSString::withCString("I2C"); }

IOReturn T70HimaxHID::newReportDescriptor(IOMemoryDescriptor **out) const
{
    if (!out) return kIOReturnBadArgument;
    *out = IOBufferMemoryDescriptor::withBytes(T70Descriptor, T70DescriptorBytes, kIODirectionNone);
    return *out ? kIOReturnSuccess : kIOReturnNoMemory;
}

IOReturn T70HimaxHID::getReport(IOMemoryDescriptor *out, IOHIDReportType type, IOOptionBits options)
{
    if (type != kIOHIDReportTypeFeature || (options & 0xffu) != T70_MAX_ID)
        return kIOReturnUnsupported;
    if (!out || out->getLength() < sizeof(T70ContactMax))
        return kIOReturnBadArgument;
    return out->writeBytes(0, T70ContactMax, sizeof(T70ContactMax)) == sizeof(T70ContactMax)
        ? kIOReturnSuccess : kIOReturnIOError;
}

IOReturn T70HimaxHID::submit(AbsoluteTime when, const T70Frame& frame)
{
    T70Report bytes;
    int result = T70Encode(&delivered, &frame, &bytes);
    if (result < 0) return kIOReturnBadArgument;
    if (!result) return kIOReturnSuccess;
    auto *buf = IOBufferMemoryDescriptor::withBytes(&bytes, sizeof(bytes), kIODirectionNone);
    if (!buf) return kIOReturnNoMemory;
    IOReturn status = handleReportWithTime(when, buf, kIOHIDReportTypeInput);
    buf->release();
    if (status == kIOReturnSuccess) delivered = frame;
    return status;
}

T70Status T70HimaxHID::processInterrupt(AbsoluteTime when)
{
    T70Frame frame;
    T70Status status = T70Read(panel, &frame);
    if (status != T70ReadOK) return status;
    return submit(when, frame) == kIOReturnSuccess ? T70ReadOK : T70DispatchError;
}

IOReturn T70HimaxHID::releaseContacts(AbsoluteTime when)
{
    return submit(when, T70Frame{});
}

void T70HimaxHID::handleStop(IOService *provider)
{
    AbsoluteTime now;
    clock_get_uptime(&now);
    releaseContacts(now);
    panel = nullptr;
    IOHIDDevice::handleStop(provider);
}

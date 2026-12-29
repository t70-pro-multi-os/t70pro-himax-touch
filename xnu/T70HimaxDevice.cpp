// ARM64 iPadOS 17.7.11. Generated from UniXNU's pinned IOHIDFamily ABI audit.
#include "OriginalHidDeviceABI.h"
#include "T70HimaxDevice.hpp"
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOWorkLoop.h>
#include <libkern/OSKextLib.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSSymbol.h>
#include <mach/kmod.h>

class T70HimaxDevice : public IOHIDDevice {
    OSDeclareDefaultStructors(T70HimaxDevice)
    IOWorkLoop *loop = nullptr;
    IOTimerEventSource *timer = nullptr;
    T70Panel *panel = nullptr;
    T70Frame delivered = {};
    T70Frame waiting = {};
    bool retry = false;
    unsigned errors = 0;
    unsigned accepted = 0;

    bool submit(const T70Frame &frame)
    {
        T70Report report;
        int result = T70Encode(&delivered, &frame, &report);
        if (result <= 0) return result == 0;
        auto *bytes = IOBufferMemoryDescriptor::withBytes(&report, sizeof(report), kIODirectionNone);
        if (!bytes) return false;
        IOReturn status = handleReport(bytes, 0, 0);
        bytes->release();
        if (status != kIOReturnSuccess) return false;
        delivered = frame;
        if (++accepted <= 4) {
            unsigned active = 0;
            for (auto &point : frame.slot) active += point.down;
            IOLog("HX83132: IOHID accepted report %u, contacts %u\n", accepted, active);
        }
        return true;
    }

    static void poll(OSObject *owner, IOTimerEventSource *source)
    {
        auto *device = OSDynamicCast(T70HimaxDevice, owner);
        if (!device || device->isInactive() || !device->panel) return;
        T70Status status = device->retry ? T70ReadOK : T70Read(device->panel, &device->waiting);
        if (status == T70ReadOK) {
            device->retry = !device->submit(device->waiting);
            device->errors = 0;
        } else if (status != T70Idle && ++device->errors >= 3) {
            device->waiting = {};
            device->retry = !device->submit(device->waiting);
        }
        if (status == T70UnsafeDMA || status == T70Unavailable) {
            device->submit(T70Frame{});
            IOLog("HX83132: controller no longer available (%u)\n", status);
            return;
        }
        source->setTimeoutMS(device->errors || device->retry ? 30 : 8);
    }

public:
    void setPanel(T70Panel *value) { panel = value; }
    IOWorkLoop *getWorkLoop() const override { return loop; }
    OSString *newProductString() const override { return OSString::withCString(T70_PRODUCT); }
    OSString *newTransportString() const override { return OSString::withCString("I2C"); }
    IOReturn newReportDescriptor(IOMemoryDescriptor **out) const override
    {
        if (!out) return kIOReturnBadArgument;
        *out = IOBufferMemoryDescriptor::withBytes(T70Descriptor, T70DescriptorBytes, kIODirectionNone);
        return *out ? kIOReturnSuccess : kIOReturnNoMemory;
    }

    bool start(IOService *owner) override
    {
        setName(T70_PRODUCT);
        loop = IOWorkLoop::workLoop();
        if (!loop || !T70Ready(panel) || !setProperty("HIDDefaultBehavior", true) ||
            !setProperty("Built-In", true) || !setProperty("DisplayIntegrated", true) ||
            !setProperty("DigitizerCollectionDispatch", true) || !IOHIDDevice::start(owner))
            return false;
        timer = IOTimerEventSource::timerEventSource(this, poll);
        if (!timer || loop->addEventSource(timer) != kIOReturnSuccess) {
            OSSafeReleaseNULL(timer);
            IOHIDDevice::stop(owner);
            return false;
        }
        if (timer->setTimeoutMS(8) != kIOReturnSuccess) {
            stop(owner);
            return false;
        }
        return true;
    }

    void stop(IOService *owner) override
    {
        if (timer) {
            timer->cancelTimeout();
            loop->removeEventSource(timer);
            OSSafeReleaseNULL(timer);
        }
        submit(T70Frame{});
        panel = nullptr;
        IOHIDDevice::stop(owner);
    }

    void free() override
    {
        OSSafeReleaseNULL(loop);
        IOHIDDevice::free();
    }
};
OSDefineMetaClassAndStructors(T70HimaxDevice, IOHIDDevice)

// The parent metaclass is owned by the prelinked family. Defer only this
// driver's initializer until the normal kext loader has started that family.
extern "C" {
extern kmod_info_t g_kernel_kmod_info;
void t70HidInit() __asm__("__GLOBAL__sub_I_T70HimaxDevice.cpp");
}

static bool registerDigitizer()
{
    if (OSKextLoadKextWithIdentifier("com.apple.iokit.IOHIDFamily") != kOSReturnSuccess) return false;
    const OSSymbol *name = OSSymbol::withCString("IOHIDDevice");
    auto *parent = name ? OSMetaClass::getMetaClassWithName(name) : nullptr;
    OSSafeReleaseNULL(name);
    if (parent != &IOHIDDevice::gMetaClass || parent->getClassSize() != sizeof(IOHIDDevice))
        return false;
    static int registration = 0;
    int expected = 0;
    if (!__atomic_compare_exchange_n(&registration, &expected, 1, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
        return expected == 2;
    void *handle = OSMetaClass::preModLoad(g_kernel_kmod_info.name);
    if (!handle) {
        __atomic_store_n(&registration, 0, __ATOMIC_RELEASE);
        return false;
    }
    t70HidInit();
    bool ok = OSMetaClass::postModLoad(handle) == kOSReturnSuccess;
    __atomic_store_n(&registration, ok ? 2 : -1, __ATOMIC_RELEASE);
    return ok;
}

IOService *T70StartDigitizer(IOService *owner, T70Panel *panel)
{
    if (!owner || !T70Ready(panel) || !registerDigitizer()) return nullptr;
    auto *device = new T70HimaxDevice;
    if (!device) return nullptr;
    device->setPanel(panel);
    if (!device->init() || !device->attach(owner)) {
        device->release();
        return nullptr;
    }
    if (!device->start(owner)) {
        device->detach(owner);
        device->release();
        return nullptr;
    }
    return device;
}

void T70StopDigitizer(IOService *owner, IOService *device)
{
    device->stop(owner);
    device->detach(owner);
    device->release();
}

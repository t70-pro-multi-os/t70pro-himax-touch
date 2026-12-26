#include <HIDDriverKit/HIDDriverKit.h>
#include <DriverKit/IOKitKeys.h>
#include "T70EventService.h"
#include "T70Digitizer.hpp"

struct T70EventService_IVars {
    T70Digitizer digitizer;
};

bool T70EventService::init()
{
    if (!IOUserHIDEventService::init()) return false;
    ivars = new T70EventService_IVars{};
    return ivars != nullptr;
}

void T70EventService::free()
{
    delete ivars;
    ivars = nullptr;
    IOUserHIDEventService::free();
}

bool T70EventService::handleStart(IOService *provider)
{
    if (!provider || !IOUserHIDEventService::handleStart(provider)) return false;
    OSDictionary *settings = OSDictionary::withCapacity(3);
    if (!settings) return false;
    bool ok = settings->setObject(kIOHIDEventDriverHandlesReport, kOSBooleanTrue) &&
              settings->setObject("DisplayIntegrated", kOSBooleanTrue);
    OSContainer *property = nullptr;
    kern_return_t found = provider->SearchProperty(T70_DISPLAY_UUID, kIOServicePlane,
                                                  kIOServiceSearchPropertyParents, &property);
    OSString *uuid = property ? OSDynamicCast(OSString, property) : nullptr;
    ok = ok && found == kIOReturnSuccess && uuid && uuid->getLength() == 36 &&
         T70ValidUUID(uuid->getCStringNoCopy()) && settings->setObject(T70_DISPLAY_UUID, uuid);
    if (property) property->release();
    ok = ok && SetProperties(settings) == kIOReturnSuccess;
    settings->release();
    return ok;
}

void T70EventService::handleReport(uint64_t timestamp, uint8_t *report,
                                   uint32_t length, IOHIDReportType type, uint32_t id)
{
    if (type != kIOHIDReportTypeInput || !ivars) return;
    ivars->digitizer.receive(timestamp, report, length, id,
        [this](uint64_t stamp, IOHIDDigitizerTouchData *points, uint32_t count) {
            return dispatchDigitizerTouchEvent(stamp, points, count) == kIOReturnSuccess;
        });
}

kern_return_t IMPL(T70EventService, Stop)
{
    if (ivars) {
        ivars->digitizer.send(mach_absolute_time(), T70Frame{},
            [this](uint64_t stamp, IOHIDDigitizerTouchData *points, uint32_t count) {
                return dispatchDigitizerTouchEvent(stamp, points, count) == kIOReturnSuccess;
            });
    }
    return IOUserHIDEventService::Stop(provider, SUPERDISPATCH);
}

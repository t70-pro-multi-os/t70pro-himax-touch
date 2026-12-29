#pragma once

#include <IOKit/IOService.h>
#include "T70Panel.h"

// The I2C provider keeps the controller, DMA and pin lease alive until stop.
IOService *T70StartDigitizer(IOService *owner, T70Panel *panel);
void T70StopDigitizer(IOService *owner, IOService *device);

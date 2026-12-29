# Himax HX83132 touchscreen

This repository contains the HX83132 touchscreen input path for the
[Teclast T70 Pro XNU port](https://github.com/t70-pro-multi-os/xnu-mtk/tree/t70pro).
Active development uses the `t70pro` branch. [한국어 빌드 및 복구 안내](RECOVERY.md)

The target is direct, multi-finger input on the built-in display. Apple describes
[Multi-Touch on MacBook Pro with PROLED XDR](https://www.apple.com/newsroom/2026/10/apple-unveils-groundbreaking-macbook-pro-with-proled-xdr-display/).
The interface used here is Apple's public [HIDDriverKit digitizer API](https://developer.apple.com/documentation/hiddriverkit/iouserhideventservice/dispatchdigitizertouchevent).
The controller side uses the T70 Pro's Himax protocol. Apple's internal panel
wire format has not been established.

## Status

| Layer | Evidence | Still needed |
| --- | --- | --- |
| Panel | G3D1 stock device tree and simulated MediaTek register/DMA transfers | Actual GPIO interrupt, panel power and bus ownership on T70 Pro |
| iPadOS 17.7.11 | T70 QEMU board, retained I²C0, APDMA, original IOHIDFamily and four accepted reports with 1, 2, 1 and 0 active contacts | Physical input, screen alignment and user-space gestures |
| macOS XNU | AArch64 archive compiled for a Cortex-A55 baseline against the macOS 27.2 kernel headers | Matching macOS IOHIDFamily and hardware validation |
| DriverKit | IIG and an arm64e service linked against HIDDriverKit 27.2 | Compatible user space and CPU, entitlements, signing and service registration |
| Contact events | Host replay with Apple's touch structures, ASan and UBSan | Verify display pairing and real gestures in WindowServer |

The compiled DriverKit extension requires arm64e. The current T70 Pro bootstrap
uses plain arm64. The extension has **not** run on the tablet. There is no
flashable image, OS installation, touch injection or mouse-emulation program here.

## Data path

The iPadOS 21H461 kernel uses [T70HimaxDevice.cpp](xnu/T70HimaxDevice.cpp).
It starts after the platform driver validates the board handoff, handles
68-byte events on a work loop and submits a single digitizer collection per
frame. The build runs UniXNU's 207-slot IOHIDDevice audit against the selected
family. The T70 QEMU test exercises this kernel path before root authentication.
The following acquisition and report code also serves the macOS integration.

1. [T70Panel.c](src/T70Panel.c) checks a retained HMXR handoff, an exclusive board
   lease, active IRQ and safe DMA buffers. It asks the existing MT6983 I²C core for
   one combined command 0x30 and a 56- or 68-byte read at 0x48. An uncertain DMA
   completion must be resolved by the controller owner before the memory is reused.
2. [T70Himax.c](src/T70Himax.c) reuses the [shared Himax decoder](https://github.com/t70-pro-multi-os/Mu-Silicium/blob/600daa304e21d0b1b79e676299b7baa23a85436c/Silicon/MediaTek/MediaTekPkg/Library/HimaxCoreLib/HimaxCore.c).
   It validates the full packet including any pen extension. Finger input is
   independent of the pen. This version does not publish a stylus device.
3. [T70HimaxHID.cpp](xnu/T70HimaxHID.cpp) exposes one Digitizers / Touch Screen
   collection (usage page 0x0d, usage 0x04). The input report, ID 1, is 62 bytes
   including the ID. It contains a record count and ten six-byte records. Each
   record carries tip, range, confidence, stable slot ID and two little-endian
   axes. Feature report 2 advertises a ten-contact maximum.
4. [T70EventService](driverkit/T70EventService.cpp) matches the Himax HX83132 I²C product
   only. It uses [IOUserHIDEventService](https://developer.apple.com/documentation/hiddriverkit/iouserhideventservice)
   to dispatch one array of normalized `IOHIDDigitizerTouchData` per changed
   frame. The display pairing follows the [UniXNU macOS profile](https://unixnu.com/porting/macos).
   A lifted finger keeps its previous coordinates for the final event.
   Failed dispatches preserve the previous state. AppKit handles gestures.

## Platform contract

The platform provider must validate the live board, panel identity, firmware
mode, active display and the boot handoff. Provide a stable snapshot of
`{ready=1, address=0x48, irq=9, version=1}` after validating the published HMXR
memory. The GPIO, clocks, interrupt routing, controller lease and coherent DMA
mapping belong to that provider. The driver never programs panel firmware or
toggles the shared GPIO152 reset.

* Supply a ready 400 kHz `MI_CONTROLLER`, a separate 64-byte-aligned coherent
  DMA allocation of at least 192 bytes below the 36-bit limit, and valid
  ownership and IRQ callbacks returning 1 when asserted. Keep the panel
  context stable throughout each call. Select the 56/68-byte mode from the device.
* Pass the real framebuffer UUID to `T70HimaxHID::publish` as a canonical UUID
  string. The service reads it from the registry. Use 0, 90, 180 or 270 degrees
  clockwise from native portrait. Test 270 first for the current 2240×1400
  landscape mapping, then verify all corners on the actual display.
* Call `processInterrupt` from a serialized, sleepable work loop, with the
  interrupt's absolute timestamp. On DMA uncertainty stop reading and keep the
  mapping until the controller owner proves it has stopped. Before suspend,
  rotation changes or detachment, quiesce callbacks and release contacts.
  Terminate the child and release its reference before reclaiming the context.

## Tests

Run [the build script](scripts/build-mac.sh) with Xcode installed. It tests
all 1,024 subsets of the ten contact slots, all four corners in each orientation,
simulated IRQ and DMA transfers, checksum and report failures, a two-finger
pinch sequence and staggered finger lifts. The test sink records events in
memory. It does not send them to the host operating system.

See [RECOVERY.md](RECOVERY.md) for the checked source revisions, toolchain,
commands and output paths.

#!/usr/bin/env bash
# Compile with Xcode on the Mac, keeping generated files under a single output tree.
set -euo pipefail
cd "$(dirname "$0")/.."
repo=$PWD
home=${BUILDER_HOME:-$(cd ../.. && pwd)}
out="${T70_TOUCH_OUT:-$home/out/t70pro-himax-touch}"
mu="${MU_SILICIUM:-$home/teclast-t70pro/Mu-Silicium}"
case "$out" in "$repo"|"$repo"/*|"") echo "Choose an output directory outside the checkout" >&2; exit 1;; esac
mtk="$mu/Silicon/MediaTek/MediaTekPkg"
sdk=$(xcrun --sdk macosx --show-sdk-path)
dk=$(xcrun --sdk driverkit --show-sdk-path)
k="$sdk/System/Library/Frameworks/Kernel.framework/Headers"
resource=$(xcrun clang -print-resource-dir)
export TMPDIR="$out/tmp"
mkdir -p "$out/tmp" "$out/kern" "$out/dk"
kf=(-target arm64-apple-macos14.0 -isysroot "$sdk" -mkernel -DKERNEL -nostdinc -isystem "$k" -isystem "$resource/include" -isystem "$out/include" -Iinclude -I"$mtk/Include" -mgeneral-regs-only -march=armv8.2-a -mcpu=cortex-a55 -ffreestanding -fno-stack-check -Wno-deprecated-declarations -O2)
df=(-target arm64e-apple-driverkit27.0 -isysroot "$dk" -Iinclude -I"$out/dk" -F"$dk/System/DriverKit/System/Library/Frameworks" -I"$dk/System/DriverKit/usr/include" -fno-exceptions -fno-rtti -O2)

# The kernel SDK refers to three headers omitted from its public bundle.
# Fetch only those files from one Apple source revision and validate each.
headers="$out/include/IOKit/hid"
mkdir -p "$headers"
verify_input() {
    local file="$1" pin="$2" actual
    actual=$(shasum -a 256 "$file" | cut -d' ' -f1)
    if [[ "$actual" != "$pin" ]]; then
        echo "Input changed: $file" >&2
        exit 1
    fi
}
apple_header() {
    local file="$headers/$1" pin="$2"
    if [[ ! -f "$file" ]]; then
        curl --fail --silent --show-error --location --proto '=https' \
            "https://raw.githubusercontent.com/apple-oss-distributions/IOHIDFamily/777ccd9698845aadf711e32d843c8c9b777431d9/IOHIDFamily/$1" -o "$file.pending"
        verify_input "$file.pending" "$pin"
        mv "$file.pending" "$file"
    fi
    verify_input "$file" "$pin"
}
apple_header IOHIDPrivateKeys.h bce56d04f39b441a33315bf6d8a459d29e9dd81b8c80454a3e5b5ca732ba3823
apple_header IOHIDTimeSyncKeys.h 2a550f641fca3e0916cd91ca5bb79c5458c3e003635b4c7a1e1530be5715ef9d
apple_header IOHIDEventServiceKeys_Private.h f9e49bef394b9b1adaa72faf35fe50eb2099d0f5183ebee33c732bc107bbbed2
verify_input "$mtk/Include/Library/HimaxCore.h" 6489ee2c2737fbc6dfb336badeb43d18b980552078f77456e2c011cf7eb3deeb
verify_input "$mtk/Library/HimaxCoreLib/HimaxCore.c" 0a1d06e49a9d6b145562188a57672f56768633ac17112940252cdb6a6a43805c
verify_input "$mtk/Include/Library/MtkI2cCore.h" 2604eef55190e06d20af9e3bd54224f8bd6aff9cb0315fbc362ea63bd8930de6
verify_input "$mtk/Library/MtkI2cCoreLib/MtkI2cCore.c" 01b362b99b6df770d714c8a7783aa6e6281eb8040ba0ecce028811776579e0ce

srcs=(src/T70Panel.c src/T70Himax.c src/T70Report.c "$mtk/Library/HimaxCoreLib/HimaxCore.c" "$mtk/Library/MtkI2cCoreLib/MtkI2cCore.c")
mkdir -p "$out/host"
testflags=(-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude -I"$mtk/Include" -Wall -Wextra)
for src in "${srcs[@]}"; do
  xcrun --sdk macosx clang "${testflags[@]}" -std=gnu11 -c "$src" -o "$out/host/$(basename "$src" .c).o"
done
xcrun --sdk macosx clang++ "${testflags[@]}" -Werror -std=c++17 -isystem "$dk/System/DriverKit/System/Library/Frameworks/HIDDriverKit.framework/Headers" tests/replay.cpp "$out"/host/{T70Panel,T70Himax,T70Report,HimaxCore,MtkI2cCore}.o -o "$out/host/replay"
"$out/host/replay"

# This archive is for an IOKit platform provider. It is not a loadable kext.
for src in "${srcs[@]}"; do
    xcrun clang "${kf[@]}" -std=gnu11 -c "$src" -o "$out/kern/$(basename "$src" .c).o"
done
xcrun clang++ "${kf[@]}" -std=c++17 -fno-exceptions -fno-rtti -Wall -Wextra -Werror -c xnu/T70HimaxHID.cpp -o "$out/kern/T70HimaxHID.o"
xcrun libtool -static -o "$out/libT70HimaxHID.a" "$out"/kern/{T70Panel,T70Himax,T70Report,T70HimaxHID,HimaxCore,MtkI2cCore}.o
xcrun lipo -verify_arch arm64 "$out/libT70HimaxHID.a"

# Use Xcode's IIG and framework types for the event-service extension.
bundle="$out/T70EventService.dext/Contents"
mkdir -p "$bundle/MacOS"
exe="$bundle/MacOS/T70EventService"
xcrun --sdk driverkit iig --def driverkit/T70EventService.iig --header "$out/dk/T70EventService.h" --impl "$out/dk/T70EventService.iig.cpp" --deployment-target 27.0 -- -target unknown-apple-driverkit27.0 "${df[@]:2}" -x c++ -std=gnu++17 -D__IIG=1
xcrun --sdk driverkit clang++ "${df[@]}" -std=c++17 -c "$out/dk/T70EventService.iig.cpp" -o "$out/dk/dispatch.o"
xcrun --sdk driverkit clang++ "${df[@]}" -std=c++17 -c driverkit/T70EventService.cpp -o "$out/dk/service.o"
xcrun --sdk driverkit clang "${df[@]}" -std=c11 -c src/T70Report.c -o "$out/dk/report.o"
xcrun --sdk driverkit clang++ "${df[@]}" "$out/dk/service.o" "$out/dk/report.o" "$out/dk/dispatch.o" -framework HIDDriverKit -framework DriverKit -o "$exe"
plutil -lint driverkit/Info.plist
cp driverkit/Info.plist "$bundle/Info.plist"
xcrun lipo -verify_arch arm64e "$exe"
xcrun nm -u "$exe" | grep 'dispatchDigitizerTouchEvent'
xcrun otool -L "$exe" | grep 'HIDDriverKit.framework'
shasum -a 256 "$out/libT70HimaxHID.a" "$exe" "$bundle/Info.plist"

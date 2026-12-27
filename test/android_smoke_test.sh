#!/bin/sh
# Build-independent Android emulator/device smoke test for the BFE Android APK.
# Usage: test/android_smoke_test.sh [path/to/bfe-android-smoke.apk]
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
apk=${1:-"$root/build/android-x86_64/android/bfe-android-smoke.apk"}
package=${BFE_ANDROID_PACKAGE:-org.bluefountain.smoke}
serial=${BFE_ANDROID_SERIAL:-emulator-5554}
avd=${BFE_ANDROID_AVD:-bfe-api36}
sdk=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-"$HOME/Android/Sdk"}}
adb="$sdk/platform-tools/adb"
emulator="$sdk/emulator/emulator"

if [ ! -f "$apk" ]; then
    echo "Android smoke APK not found: $apk" >&2
    echo "Build it with: cmake --build build/android-x86_64 --target bfe-android-apk (or build/android-arm64-v8a)" >&2
    exit 1
fi
if [ ! -x "$adb" ]; then
    echo "adb not found at $adb" >&2
    exit 1
fi

tmp_dir=$(mktemp -d)
started_emulator=0
cleanup() {
    if [ "$started_emulator" = "1" ] && [ "${BFE_ANDROID_KEEP_EMULATOR:-0}" != "1" ]; then
        "$adb" -s "$serial" emu kill >/dev/null 2>&1 || true
    fi
    rm -rf "$tmp_dir"
}
trap cleanup EXIT HUP INT TERM

device_online() {
    "$adb" devices 2>/dev/null | grep -q "^$serial[[:space:]].*device"
}

if ! device_online; then
    if [ ! -x "$emulator" ]; then
        echo "Emulator $serial is not running and $emulator was not found" >&2
        exit 1
    fi
    echo "Starting Android emulator AVD $avd ..."
    "$emulator" -avd "$avd" -no-window -no-audio -no-boot-anim \
        -gpu swiftshader_indirect -no-snapshot -no-metrics -memory 1024 \
        -no-snapshot-save >"$tmp_dir/emulator.log" 2>&1 &
    started_emulator=1
fi

echo "Waiting for $serial ..."
i=0
while [ "$i" -lt 120 ]; do
    device_online && break
    i=$((i + 1))
    sleep 1
done
if ! device_online; then
    echo "Android device $serial did not appear" >&2
    tail -40 "$tmp_dir/emulator.log" 2>/dev/null || true
    exit 1
fi

booted=0
i=0
while [ "$i" -lt 180 ]; do
    booted=$("$adb" -s "$serial" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')
    [ "$booted" = "1" ] && break
    i=$((i + 1))
    sleep 1
done
if [ "$booted" != "1" ]; then
    echo "Android emulator did not finish booting" >&2
    exit 1
fi

i=0
while [ "$i" -lt 60 ]; do
    "$adb" -s "$serial" shell pm path android >/dev/null 2>&1 && break
    i=$((i + 1))
    sleep 1
done

echo "Installing $apk ..."
"$adb" -s "$serial" install -r "$apk" >/dev/null
"$adb" -s "$serial" shell am force-stop "$package/.BfeActivity" >/dev/null 2>&1 || true
"$adb" -s "$serial" shell "run-as $package rm -f files/bfe/android-smoke-log.txt" >/dev/null 2>&1 || true
"$adb" -s "$serial" logcat -c
"$adb" -s "$serial" shell am start -W -n "$package/.BfeActivity" >/dev/null

read_log() {
    "$adb" -s "$serial" shell \
        "run-as $package cat files/bfe/android-smoke-log.txt 2>/dev/null" 2>/dev/null | tr -d '\r' || true
}

wait_log() {
    needle=$1
    tries=${2:-60}
    i=0
    while [ "$i" -lt "$tries" ]; do
        log=$(read_log)
        if printf '%s\n' "$log" | grep -q "$needle"; then
            return 0
        fi
        i=$((i + 1))
        sleep 0.5
    done
    return 1
}

if ! wait_log "UPDATED frames=" 120; then
    echo "Smoke project did not reach update loop" >&2
    read_log >&2 || true
    "$adb" -s "$serial" logcat -d -s AndroidRuntime:E BFEAndroid:V SDL:V 2>/dev/null | tail -80 >&2 || true
    exit 1
fi

log=$(read_log)
printf '%s\n' "$log"
printf '%s\n' "$log" | grep -q '^BOOT project="bfe-android-smoke"' || { echo "missing project boot log" >&2; exit 1; }
printf '%s\n' "$log" | grep -q '^RENDERER-AVAILABLE=#t' || { echo "renderer unavailable" >&2; exit 1; }
printf '%s\n' "$log" | grep -q '^SIZE=' || { echo "missing renderer size" >&2; exit 1; }

# Use the active logical display size (cur=WxH) so rotation does not break
# injected touch coordinates; fall back to physical wm size.
size=$("$adb" -s "$serial" shell \
    "dumpsys window displays 2>/dev/null | grep -m1 -o 'cur=[0-9]*x[0-9]*'" 2>/dev/null |
    tr -d '\r' | sed 's/^cur=//; s/x/ /')
if [ -z "$size" ]; then
    size=$("$adb" -s "$serial" shell wm size 2>/dev/null | tr -d '\r' |
        sed -n 's/.*: \([0-9][0-9]*\)x\([0-9][0-9]*\).*/\1 \2/p' | head -1)
fi
width=$(printf '%s\n' "$size" | awk '{print $1}')
height=$(printf '%s\n' "$size" | awk '{print $2}')
[ -n "$width" ] && [ -n "$height" ] || { width=1080; height=2340; }
echo "Using logical display ${width}x${height}"

echo "Injecting tap and swipe ..."
"$adb" -s "$serial" shell input tap $((width / 2)) $((height / 2))
sleep 0.5
"$adb" -s "$serial" shell input swipe $((width / 4)) $((height / 2)) $((width * 3 / 4)) $((height / 2)) 500

if ! wait_log "TOUCH-UP" 40; then
    echo "Touch events were not delivered to BEAL" >&2
    read_log >&2 || true
    exit 1
fi
log=$(read_log)
printf '%s\n' "$log" | grep -q 'TOUCH-DOWN slot=0' || { echo "missing touch down event" >&2; exit 1; }
printf '%s\n' "$log" | grep -q 'TOUCH-MOVE slot=0' || { echo "missing touch move event" >&2; exit 1; }
printf '%s\n' "$log" | grep -q 'TOUCH-UP slot=0' || { echo "missing touch up event" >&2; exit 1; }

if ! "$adb" -s "$serial" shell "ps -A | grep -q '$package'" >/dev/null 2>&1; then
    echo "Smoke Activity process is not running after touch input" >&2
    exit 1
fi

if command -v python3 >/dev/null 2>&1; then
    cat >"$tmp_dir/check_png.py" <<'PY'
import struct
import sys
import zlib

data = open(sys.argv[1], "rb").read()
if data[:8] != b"\x89PNG\r\n\x1a\n":
    raise SystemExit("screenshot is not a PNG")
pos = 8
idat = b""
w = h = bit_depth = color_type = None
while pos < len(data):
    length = struct.unpack(">I", data[pos:pos + 4])[0]
    kind = data[pos + 4:pos + 8]
    chunk = data[pos + 8:pos + 8 + length]
    pos += 12 + length
    if kind == b"IHDR":
        w, h, bit_depth, color_type, _, _, _ = struct.unpack(">IIBBBBB", chunk)
    elif kind == b"IDAT":
        idat += chunk
    elif kind == b"IEND":
        break
if bit_depth != 8 or color_type != 6:
    raise SystemExit("unexpected screenshot PNG format")
raw = zlib.decompress(idat)
bpp = 4
stride = w * bpp
rows = []
prev = bytearray(stride)
off = 0
for _ in range(h):
    filt = raw[off]
    off += 1
    line = bytearray(raw[off:off + stride])
    off += stride
    if filt == 1:
        for x in range(bpp, stride):
            line[x] = (line[x] + line[x - bpp]) & 255
    elif filt == 2:
        for x in range(stride):
            line[x] = (line[x] + prev[x]) & 255
    elif filt == 3:
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            line[x] = (line[x] + ((a + prev[x]) >> 1)) & 255
    elif filt == 4:
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            p = a + b - c
            pa = abs(p - a)
            pb = abs(p - b)
            pc = abs(p - c)
            pred = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
            line[x] = (line[x] + pred) & 255
    rows.append(bytes(line))
    prev = line

def pixel(x, y):
    o = x * bpp
    return tuple(rows[y][o:o + 3])

def require_close(actual, expected, label):
    if any(abs(a - e) > 4 for a, e in zip(actual, expected)):
        raise SystemExit(f"{label} pixel mismatch: got {actual}, expected {expected}")

if w < 400 or h < 300:
    raise SystemExit(f"screenshot too small: {w}x{h}")
require_close(pixel(100, 450), (36, 122, 224), "smoke rect")
require_close(pixel(w // 2, h // 2), (14, 20, 32), "background")
print(f"Screenshot render check passed ({w}x{h})")
PY
    render_ok=0
    i=0
    while [ "$i" -lt 12 ]; do
        sleep 0.75
        "$adb" -s "$serial" exec-out screencap -p >"$tmp_dir/screen.png" 2>/dev/null || continue
        if python3 "$tmp_dir/check_png.py" "$tmp_dir/screen.png"; then
            render_ok=1
            break
        fi
        i=$((i + 1))
    done
    if [ "$render_ok" != "1" ]; then
        echo "Screenshot render check failed" >&2
        exit 1
    fi
fi

echo "Android smoke test passed"

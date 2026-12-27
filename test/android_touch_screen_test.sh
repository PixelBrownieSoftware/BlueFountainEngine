#!/bin/sh
# Build-independent Android touch-controls screen test.
# Usage: test/android_touch_screen_test.sh [path/to/bfe-android-touch.apk]
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
apk=${1:-"$root/build/android-touch-x86_64/android/bfe-android-touch.apk"}
package=${BFE_ANDROID_PACKAGE:-org.bluefountain.touch}
serial=${BFE_ANDROID_SERIAL:-emulator-5554}
avd=${BFE_ANDROID_AVD:-bfe-api36}
sdk=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-"$HOME/Android/Sdk"}}
adb="$sdk/platform-tools/adb"
emulator="$sdk/emulator/emulator"

if [ ! -f "$apk" ]; then
    echo "Android touch test APK not found: $apk" >&2
    echo "Build it with -DBFE_ANDROID_PROJECT=test/fixtures/android-touch-controls-world -DBFE_ANDROID_PACKAGE=org.bluefountain.touch -DBFE_ANDROID_OUTPUT_NAME=bfe-android-touch" >&2
    exit 1
fi
if [ ! -x "$adb" ]; then
    echo "adb not found at $adb" >&2
    exit 1
fi
if ! command -v python3 >/dev/null 2>&1; then
    echo "python3 is required for the screen test" >&2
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

echo "Installing $apk ..."
"$adb" -s "$serial" install -r "$apk" >/dev/null
"$adb" -s "$serial" shell am force-stop "$package/.BfeActivity" >/dev/null 2>&1 || true
"$adb" -s "$serial" shell "run-as $package rm -f files/bfe/android-touch-log.txt" >/dev/null 2>&1 || true
"$adb" -s "$serial" logcat -c
"$adb" -s "$serial" shell am start -W -n "$package/.BfeActivity" >/dev/null

read_log() {
    "$adb" -s "$serial" shell \
        "run-as $package cat files/bfe/android-touch-log.txt 2>/dev/null" 2>/dev/null | tr -d '\r' || true
}

clear_log() {
    "$adb" -s "$serial" shell \
        "run-as $package rm -f files/bfe/android-touch-log.txt" >/dev/null 2>&1 || true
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
        sleep 0.25
    done
    return 1
}

if ! wait_log "^READY frames=" 120; then
    echo "Touch controls project did not reach ready state" >&2
    read_log >&2 || true
    "$adb" -s "$serial" logcat -d -s AndroidRuntime:E BFEAndroid:V SDL:V 2>/dev/null | tail -80 >&2 || true
    exit 1
fi

log=$(read_log)
printf '%s\n' "$log"
layout=$(printf '%s\n' "$log" | grep '^LAYOUT ' | head -1)
[ -n "$layout" ] || { echo "missing LAYOUT log line" >&2; exit 1; }

field() {
    printf '%s\n' "$layout" | tr ' ' '\n' | sed -n "s/^$1=//p" | head -1
}
display_w=$(field w)
display_h=$(field h)
up_x=$(field up_x); up_y=$(field up_y)
down_x=$(field down_x); down_y=$(field down_y)
left_x=$(field left_x); left_y=$(field left_y)
right_x=$(field right_x); right_y=$(field right_y)
a_x=$(field a_x); a_y=$(field a_y)
b_x=$(field b_x); b_y=$(field b_y)
[ -n "$display_w" ] && [ -n "$display_h" ] || { echo "invalid LAYOUT line: $layout" >&2; exit 1; }
resp_x=$((display_w / 2 - 180 + 20))
resp_y=$((display_h / 2 - 80 + 20))
echo "Layout ${display_w}x${display_h}: dpad=(${up_x},${up_y}/${right_x},${right_y}) A=(${a_x},${a_y}) B=(${b_x},${b_y})"

cat >"$tmp_dir/check_png.py" <<'PY'
import struct
import sys
import zlib

if len(sys.argv) < 4:
    raise SystemExit("usage: check_png.py image width height label:x:y:r,g,b ...")
path = sys.argv[1]
want_w = int(sys.argv[2])
want_h = int(sys.argv[3])
data = open(path, "rb").read()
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
if (w, h) != (want_w, want_h):
    raise SystemExit(f"screenshot size mismatch: got {w}x{h}, expected {want_w}x{want_h}")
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

for spec in sys.argv[4:]:
    label, rest = spec.split(":", 1)
    xs, ys, rgb_text = rest.split(":")
    x = int(xs)
    y = int(ys)
    expected = tuple(int(v) for v in rgb_text.split(","))
    o = x * bpp
    actual = tuple(rows[y][o:o + 3])
    if any(abs(a - e) > 6 for a, e in zip(actual, expected)):
        raise SystemExit(f"{label} pixel mismatch at ({x},{y}): got {actual}, expected {expected}")
    print(f"  {label} pixel ok at ({x},{y}): {actual}")
PY

check_png() {
    png=$1
    shift
    python3 "$tmp_dir/check_png.py" "$png" "$display_w" "$display_h" "$@"
}

capture_png() {
    out=$1
    "$adb" -s "$serial" exec-out screencap -p >"$out"
}

echo "Checking initial idle screen ..."
capture_png "$tmp_dir/idle_initial.png"
check_png "$tmp_dir/idle_initial.png" \
    "idle_a:$a_x:$a_y:58,72,112" \
    "idle_b:$b_x:$b_y:58,72,112" \
    "idle_up:$up_x:$up_y:52,68,96" \
    "idle_right:$right_x:$right_y:52,68,96" \
    "idle_response:$resp_x:$resp_y:30,37,51"

check_control_hold() {
    label=$1
    x=$2
    y=$3
    idle_color=$4
    active_color=$5
    response_active=$6
    clear_log
    "$adb" -s "$serial" shell "input swipe $x $y $x $y 2500" >/dev/null 2>&1 &
    hold_pid=$!
    if ! wait_log "CONTROL NONE->$label" 40; then
        echo "Control $label did not activate" >&2
        read_log >&2 || true
        kill "$hold_pid" 2>/dev/null || true
        exit 1
    fi
    sleep 0.10
    capture_png "$tmp_dir/active_${label}.png"
    if ! check_png "$tmp_dir/active_${label}.png" \
        "${label}_active:$x:$y:$active_color" \
        "response_active:$resp_x:$resp_y:$response_active"; then
        echo "Active screen check failed for $label" >&2
        kill "$hold_pid" 2>/dev/null || true
        exit 1
    fi
    wait "$hold_pid" 2>/dev/null || true
    if ! wait_log "CONTROL $label->NONE" 40; then
        echo "Control $label did not release" >&2
        read_log >&2 || true
        exit 1
    fi
    sleep 0.10
    capture_png "$tmp_dir/idle_${label}.png"
    if ! check_png "$tmp_dir/idle_${label}.png" \
        "${label}_idle:$x:$y:$idle_color" \
        "response_idle:$resp_x:$resp_y:30,37,51"; then
        echo "Idle screen check failed after releasing $label" >&2
        exit 1
    fi
    echo "  $label press/release screen check passed"
}

echo "Testing on-screen controls ..."
check_control_hold "UP" "$up_x" "$up_y" "52,68,96" "90,170,255" "60,120,210"
check_control_hold "DOWN" "$down_x" "$down_y" "52,68,96" "90,170,255" "60,120,210"
check_control_hold "LEFT" "$left_x" "$left_y" "52,68,96" "90,170,255" "60,120,210"
check_control_hold "RIGHT" "$right_x" "$right_y" "52,68,96" "90,170,255" "60,120,210"
check_control_hold "A" "$a_x" "$a_y" "58,72,112" "255,150,60" "230,130,50"
check_control_hold "B" "$b_x" "$b_y" "58,72,112" "90,220,140" "70,180,115"

echo "Testing drag from RIGHT to UP ..."
clear_log
"$adb" -s "$serial" shell "input swipe $right_x $right_y $up_x $up_y 4000" >/dev/null 2>&1 &
drag_pid=$!
if ! wait_log "CONTROL NONE->RIGHT" 40; then
    echo "Drag did not start on RIGHT" >&2
    read_log >&2 || true
    kill "$drag_pid" 2>/dev/null || true
    exit 1
fi
if ! wait_log "CONTROL .*->UP" 60; then
    echo "Drag did not enter UP control" >&2
    read_log >&2 || true
    kill "$drag_pid" 2>/dev/null || true
    exit 1
fi
sleep 0.10
capture_png "$tmp_dir/drag_up.png"
if ! check_png "$tmp_dir/drag_up.png" \
    "up_during_drag:$up_x:$up_y:90,170,255" \
    "right_released:$right_x:$right_y:52,68,96" \
    "response_during_drag:$resp_x:$resp_y:60,120,210"; then
    echo "Drag active screen check failed" >&2
    kill "$drag_pid" 2>/dev/null || true
    exit 1
fi
wait "$drag_pid" 2>/dev/null || true
if ! wait_log "CONTROL UP->NONE" 40; then
    echo "Drag did not release UP" >&2
    read_log >&2 || true
    exit 1
fi
log=$(read_log)
printf '%s\n' "$log" | grep -q '^TOUCH-DOWN ' || { echo "missing TOUCH-DOWN in drag log" >&2; exit 1; }
printf '%s\n' "$log" | grep -q '^TOUCH-MOVE ' || { echo "missing TOUCH-MOVE in drag log" >&2; exit 1; }
printf '%s\n' "$log" | grep -q '^TOUCH-UP ' || { echo "missing TOUCH-UP in drag log" >&2; exit 1; }

if ! "$adb" -s "$serial" shell "ps -A | grep -q '$package'" >/dev/null 2>&1; then
    echo "Touch test Activity process is not running after input" >&2
    exit 1
fi

echo "Android touch controls screen test passed"

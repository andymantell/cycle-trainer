#!/bin/sh
# packaging/gpu-clock.sh against a stand-in /sys: it finds nouveau's card,
# keeps it powered, picks the top clock level, drops to the lowest when hot
# and goes back up once cool.
#   gpu_clock_test.sh <gpu-clock.sh> <scratch dir>
set -u
SCRIPT=$1
DIR=$2
fails=0
check() { if ! eval "$1"; then echo "FAIL: $1"; fails=$((fails + 1)); fi; }

rm -rf "$DIR"
dri="$DIR/sys/kernel/debug/dri"
dev="$DIR/sys/bus/pci/devices/0000:01:00.0"
mkdir -p "$dri/0" "$dri/1" "$dev/power" "$dev/hwmon/hwmon5" "$DIR/bin"
echo "i915 dev=0000:00:02.0 unique=0000:00:02.0" > "$dri/1/name"
echo "nouveau dev=0000:01:00.0 unique=0000:01:00.0" > "$dri/0/name"
cat > "$dri/0/pstate" <<'EOF'
07: core 270-405 MHz memory 810 MHz
0a: core 270-708 MHz memory 1600 MHz
0f: core 270-708 MHz memory 4000 MHz
AC: core 0 MHz memory 0 MHz
EOF
echo auto > "$dev/power/control"

# The temperature, one reading per check: warm, too hot, still hot, cool.
# A stand-in `sleep` moves it on to the next reading between checks.
temp="$dev/hwmon/hwmon5/temp1_input"
echo 70000 > "$temp"
printf '92000\n85000\n79000\n' > "$DIR/readings"
{
  echo '#!/bin/sh'
  echo "head -n1 '$DIR/readings' > '$temp' 2>/dev/null"
  echo "sed -i 1d '$DIR/readings' 2>/dev/null"
  echo 'exit 0'
} > "$DIR/bin/sleep"
chmod +x "$DIR/bin/sleep"

out=$(PATH="$DIR/bin:$PATH" GPU_CLOCK_ROOT=$DIR GPU_CLOCK_ROUNDS=4 sh "$SCRIPT")
echo "$out"
check '[ "$(cat "$dev/power/control")" = on ]'
check '[ "$(echo "$out" | grep -o "clock level [0-9a-f]*" | tr "\n" " ")" = "clock level 0f clock level 07 clock level 0f " ]'
check '[ "$(cat "$dri/0/pstate")" = 0f ]'

# An Intel-only machine: it gives the driver its time (instant here, with
# the stand-in sleep), says so and stops.
rm -rf "$dri/0"
check 'PATH="$DIR/bin:$PATH" GPU_CLOCK_ROOT=$DIR sh "$SCRIPT" | grep -q "no nouveau card"'

[ "$fails" -eq 0 ] && echo "gpu_clock_test: all good"
exit "$fails"

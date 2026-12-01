#!/bin/sh
# Runs the NVIDIA chip of an Optimus laptop (through nouveau, the open
# driver) at its top clock, and keeps an eye on its temperature: above
# HOT it drops to the lowest clock, and below COOL it goes back up.
# kiosk-setup.sh installs it as cycle-trainer-gpu-clock.service when asked
# to use the NVIDIA chip (docs/laptop-setup.md, "Graphics").
#
# Nouveau starts Kepler cards at their slow boot clock; reclocking them is
# marked experimental. A restart, or stopping the service, undoes it.
#
# For tests: GPU_CLOCK_ROOT puts /sys under another folder, and
# GPU_CLOCK_ROUNDS stops it after that many temperature checks.
set -u

root=${GPU_CLOCK_ROOT:-}
hot=${GPU_CLOCK_HOT:-90}
cool=${GPU_CLOCK_COOL:-80}
every=${GPU_CLOCK_EVERY:-10}
rounds=${GPU_CLOCK_ROUNDS:-0}

say() { echo "gpu-clock: $*"; }

# Nouveau's folder under debugfs; its "name" file reads
# "nouveau dev=0000:01:00.0 unique=...". Give the driver a while at boot.
dri="" pci=""
tries=0
while :; do
  for d in "$root"/sys/kernel/debug/dri/*; do
    [ -r "$d/name" ] || continue
    read -r driver rest < "$d/name" || continue
    if [ "$driver" = nouveau ]; then
      dri=$d
      pci=${rest#dev=}
      pci=${pci%% *}
      break 2
    fi
  done
  tries=$((tries + 1))
  if [ "$tries" -ge 30 ]; then say "no nouveau card found; nothing to do"; exit 0; fi
  sleep 1
done

# Keep the chip powered: asleep, it would come back at the boot clock.
echo on > "$root/sys/bus/pci/devices/$pci/power/control"

# The clock levels come from the card's own firmware, slowest first, as
# lines such as "0f: core 270-708 MHz memory 4000 MHz"; "AC:" is the
# current reading, not a level.
levels=$(grep -oE '^[0-9a-f]{2}:' "$dri/pstate" | tr -d :)
low=$(echo "$levels" | head -n1)
top=$(echo "$levels" | tail -n1)
if [ -z "$top" ]; then say "no clock levels in $dri/pstate"; exit 1; fi

set_level() { echo "$1" > "$dri/pstate" && say "clock level $1 ($2)"; }
set_level "$top" "top"
now=$top

temp_file=$(ls "$root/sys/bus/pci/devices/$pci"/hwmon/hwmon*/temp1_input 2>/dev/null | head -n1)
if [ -z "$temp_file" ]; then say "no temperature reading: staying at $top"; exit 0; fi

n=0
while [ "$rounds" -eq 0 ] || [ "$n" -lt "$rounds" ]; do
  # (The reading fails while the chip is asleep; then there's nothing to do.)
  m=$(cat "$temp_file" 2>/dev/null) || m=""
  case $m in '' | *[!0-9]*) t="" ;; *) t=$((m / 1000)) ;; esac
  if [ -z "$t" ]; then
    :
  elif [ "$now" = "$top" ] && [ "$t" -ge "$hot" ]; then
    set_level "$low" "$t C, too hot"; now=$low
  elif [ "$now" = "$low" ] && [ "$t" -le "$cool" ]; then
    set_level "$top" "$t C, cool again"; now=$top
  fi
  n=$((n + 1))
  [ "$rounds" -ne 0 ] && [ "$n" -ge "$rounds" ] || sleep "$every"
done

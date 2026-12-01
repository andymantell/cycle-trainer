#!/bin/sh
# Tries packaging/kiosk-setup.sh on a clean Debian 13 in a Docker container,
# then starts the kiosk's X session under Xvfb to see the game come up:
#
#   packaging/kiosk-test.sh                      # with the latest GitHub release
#   packaging/kiosk-test.sh cycle-trainer-linux-x86_64.tar.gz   # with your own build
#
# Needs Docker and the internet (Debian's package servers, and GitHub for
# the release). A container has no bootloader, console login, GPU or
# Bluetooth, so this checks the packages, the files the set-up writes and
# that the game runs on Debian 13; the boot itself is only testable on the
# laptop (docs/laptop-setup.md).
set -eu

if [ "${1:-}" = --inside ]; then
  # In the container, as root, with the repository at /src.
  step() { printf '\n== %s\n' "$*"; }
  step "The README's install line resolves on Debian 13"
  apt-get update -qq
  line=$(grep -m1 '^sudo apt install' /src/README.md | sed 's/^sudo apt install //')
  # shellcheck disable=SC2086
  apt-get install --dry-run -y $line > /dev/null

  step "The set-up, twice (it must be safe to run again)"
  # systemd as on the laptop, so the set-up's systemctl lines run.
  apt-get install -y -qq --no-install-recommends systemd > /dev/null
  skip=0; [ -f /game.tar.gz ] && skip=1
  KIOSK_SKIP_GAME=$skip sh /src/packaging/kiosk-setup.sh rider
  KIOSK_SKIP_GAME=1 sh /src/packaging/kiosk-setup.sh rider > /dev/null

  step "What it wrote"
  nft -c -f /etc/nftables.conf
  systemctl is-enabled nftables.service bluetooth.service
  grep -q -- '--autologin rider' /etc/systemd/system/getty@tty1.service.d/autologin.conf
  test "$(grep -c 'cycle-trainer kiosk >>>' /home/rider/.profile)" = 1
  bash -n /usr/local/bin/cycle-trainer-kiosk
  if id -nG rider | grep -qw sudo; then echo "FAIL: the rider can use sudo"; exit 1; fi
  # Shut down and Restart on the game's menus: polkit, and the kiosk flag.
  dpkg -s polkitd > /dev/null
  grep -q 'export CYCLE_TRAINER_KIOSK=1' /usr/local/share/cycle-trainer/xinitrc
  if dpkg -s pkexec > /dev/null 2>&1; then echo "FAIL: pkexec is installed"; exit 1; fi
  test -f /etc/apt/apt.conf.d/20auto-upgrades
  unattended-upgrade --dry-run
  test "$(cat /etc/cycle-trainer/gpu)" = intel

  step "KIOSK_GPU=nvidia, then back to intel"
  KIOSK_GPU=nvidia KIOSK_SKIP_GAME=1 sh /src/packaging/kiosk-setup.sh rider > /dev/null
  grep -q DRI_PRIME /usr/local/share/cycle-trainer/xinitrc
  systemctl is-enabled cycle-trainer-gpu-clock.service
  test -x /usr/local/sbin/cycle-trainer-gpu-clock
  KIOSK_SKIP_GAME=1 sh /src/packaging/kiosk-setup.sh rider > /dev/null   # the choice stays
  test "$(cat /etc/cycle-trainer/gpu)" = nvidia
  KIOSK_GPU=intel KIOSK_SKIP_GAME=1 sh /src/packaging/kiosk-setup.sh rider > /dev/null
  test ! -e /etc/systemd/system/cycle-trainer-gpu-clock.service

  home=/home/rider/cycle-trainer
  if [ "$skip" = 1 ]; then
    step "Your build, installed for the rider"
    mkdir -p "$home/versions/local"
    tar -xzf /game.tar.gz -C "$home/versions/local"
    ln -sfn versions/local "$home/current"
    cp "$home/versions/local/run.sh" "$home/run.sh"
    chown -R rider: "$home"
  fi
  [ -x "$home/current/trainer" ] || { echo "FAIL: the game isn't installed in $home"; exit 1; }
  missing=$(ldd "$home/current/trainer" | grep "not found" || true)
  if [ -n "$missing" ]; then echo "FAIL: libraries the set-up didn't install: $missing"; exit 1; fi

  step "The kiosk session under Xvfb"
  apt-get install -y -qq --no-install-recommends xvfb > /dev/null
  # Still running after 20 seconds means the game started and stayed up.
  rc=0
  su - rider -c 'timeout 20 xvfb-run -a -s "-screen 0 1280x720x24" /usr/local/share/cycle-trainer/xinitrc' || rc=$?
  if [ "$rc" -ne 124 ]; then echo "FAIL: the kiosk session stopped by itself (exit $rc)"; exit 1; fi
  # --shot takes a bare file name (raylib drops any folder from it) and
  # writes it in the folder the game runs from.
  su - rider -c 'cd /tmp && xvfb-run -a -s "-screen 0 1280x720x24" ~/cycle-trainer/current/trainer --shot menu.png --view menu --size 1280x720'
  cp /tmp/menu.png /out/kiosk-test-menu.png
  step "All good: the menu as Debian 13 drew it is in kiosk-test-menu.png"
  exit 0
fi

SRC=$(cd "$(dirname "$0")/.." && pwd)
command -v docker >/dev/null || { echo "kiosk-test: needs Docker" >&2; exit 1; }
game=""
if [ -n "${1:-}" ]; then
  [ -f "$1" ] || { echo "kiosk-test: no such file $1" >&2; exit 1; }
  game="-v $(cd "$(dirname "$1")" && pwd)/$(basename "$1"):/game.tar.gz:ro"
fi
# NET_ADMIN so the firewall rules can be checked. The picture lands here.
# shellcheck disable=SC2086
exec docker run --rm --cap-add NET_ADMIN -v "$SRC:/src:ro" -v "$PWD:/out" $game \
  debian:trixie sh /src/packaging/kiosk-test.sh --inside

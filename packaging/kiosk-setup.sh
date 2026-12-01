#!/bin/sh
# Turns a fresh, minimal Debian 13 install into a laptop that boots straight
# into the game: docs/laptop-setup.md says how to get to that point first.
#
#   su -c 'sh kiosk-setup.sh'          # or: sudo sh kiosk-setup.sh [user]
#
# Run as root. It sets up, for a user that rides (default "rider"):
#   - the packages the game needs, and an X server with no window manager
#   - automatic login on the first console, which starts the game
#   - automatic security updates, and a firewall that lets nothing in
#   - a hidden one-second boot menu and a quiet boot
# and then installs the game for that user with packaging/install.sh.
# Running it again is safe: it rewrites its own files and nothing else.
#
# KIOSK_SKIP_GAME=1 leaves the game itself out (kiosk-test.sh installs its own build).
# KIOSK_GPU=nvidia runs the game on the NVIDIA chip of an Optimus laptop,
# at its top clock (packaging/gpu-clock.sh); KIOSK_GPU=intel goes back to
# the built-in graphics. Left out, the last choice stays (intel at first).
set -eu

RIDER=${1:-rider}
RAW=https://raw.githubusercontent.com/andymantell/cycle-trainer/main/packaging
GAME_INSTALL=$RAW/install.sh

say() { printf '\n== %s\n' "$*"; }
[ "$(id -u)" -eq 0 ] || { echo "kiosk-setup: run this as root (su -c, or sudo)" >&2; exit 1; }
case $RIDER in *[!a-z0-9_-]* | "" | -*) echo "kiosk-setup: odd user name '$RIDER'" >&2; exit 1 ;; esac
if ! grep -q '^VERSION_ID="13"' /etc/os-release 2>/dev/null; then
  echo "kiosk-setup: written for Debian 13; carrying on, but check what it does" >&2
fi

say "Packages"
export DEBIAN_FRONTEND=noninteractive
apt-get update
# Debian 13 renamed some libraries for 64-bit time (libcurl4 -> libcurl4t64);
# take whichever name this release has.
pick() { if apt-cache show "$1t64" >/dev/null 2>&1; then echo "$1t64"; else echo "$1"; fi; }
# The game's own libraries (see README, "Installing on the laptop").
game="$(pick libcurl4) $(pick libglib2.0-0) $(pick libasound2) libgl1 libx11-6 libxrandr2 libxinerama1 libxcursor1 libxi6 bluez"
# A bare X server: Xorg's built-in modesetting driver and Mesa (crocus for
# the HD 4000), the keyboard and touchpad through libinput, and xset.
xorg="xserver-xorg-core xserver-xorg-input-libinput xinit xauth x11-xserver-utils libgl1-mesa-dri libglx-mesa0"
# logind (so X runs without root), polkit (so the game's Shut down and
# Restart work: polkit lets the active local session power off, with no
# password and no sudo), sound levels and the volume keys, downloads,
# updates, firewall.
base="libpam-systemd dbus polkitd alsa-utils triggerhappy curl ca-certificates unattended-upgrades nftables"
# shellcheck disable=SC2086
apt-get install -y --no-install-recommends $game $xorg $base

say "The rider's account: $RIDER"
if ! id "$RIDER" >/dev/null 2>&1; then
  # No password (it is locked) and no sudo: the account only ever logs in
  # by itself on the first console.
  useradd --create-home --shell /bin/bash --comment "Cycle trainer" "$RIDER"
fi
home=$(getent passwd "$RIDER" | cut -d: -f6)

say "The session: the game under X, no window manager"
mkdir -p /usr/local/share/cycle-trainer
cat > /usr/local/share/cycle-trainer/xinitrc <<'EOF'
#!/bin/sh
# The whole X session (written by kiosk-setup.sh): no window manager, no
# desktop. The screen never blanks, and when the game closes X closes too.
xset s off s noblank -dpms 2>/dev/null
# Tells the game it is the kiosk: its menus then offer Shut down and Restart.
export CYCLE_TRAINER_KIOSK=1
# On the NVIDIA chip if kiosk-setup.sh was asked for it (KIOSK_GPU=nvidia).
if [ "$(cat /etc/cycle-trainer/gpu 2>/dev/null)" = nvidia ]; then export DRI_PRIME=1; fi
exec "$HOME/cycle-trainer/run.sh"
EOF
cat > /usr/local/bin/cycle-trainer-kiosk <<'EOF'
#!/bin/bash
# Runs at the automatic login on the first console (written by
# kiosk-setup.sh): starts X with the game, and when the game closes, offers
# to start it again, a shell, or the power button. (Shut down and Restart
# are on the game's own menus too: Esc on "Who's riding?".)
log="$HOME/.cache/cycle-trainer-session.log"
mkdir -p "$HOME/.cache"
while :; do
  # X on this console (so logind counts the session as active and lets it
  # at the screen, keyboard and sound). The mouse pointer shows: the game
  # can be used with the mouse.
  startx /usr/local/share/cycle-trainer/xinitrc -- :0 "vt${XDG_VTNR:-1}" -keeptty >"$log" 2>&1
  clear
  # Shut down or Restart chosen in the game: say so rather than offer a
  # start again the laptop is about to cut short.
  if [ "$(systemctl is-system-running 2>/dev/null)" = stopping ]; then
    echo "Switching off..."
    sleep 60
    continue
  fi
  echo "Cycle trainer has closed."
  echo
  echo "  Enter           start it again"
  echo "  s then Enter    a shell (type exit to come back)"
  echo "  power button    switch off"
  echo
  echo "It starts again by itself in 30 seconds."
  answer=""
  read -r -t 30 answer || true
  case $answer in
    s | S) exit 0 ;;
  esac
done
EOF
chmod 755 /usr/local/share/cycle-trainer/xinitrc /usr/local/bin/cycle-trainer-kiosk

# The login shell reads ~/.profile; on the first console it hands over to
# the kiosk. A shell chosen from its menu, and every other console, is an
# ordinary shell.
profile="$home/.profile"
touch "$profile"
sed -i '/# >>> cycle-trainer kiosk >>>/,/# <<< cycle-trainer kiosk <<</d' "$profile"
cat >> "$profile" <<'EOF'
# >>> cycle-trainer kiosk >>> (written by kiosk-setup.sh)
if [ -z "${DISPLAY:-}" ] && [ "$(tty)" = /dev/tty1 ]; then
  /usr/local/bin/cycle-trainer-kiosk
fi
# <<< cycle-trainer kiosk <<<
EOF
chown "$RIDER:" "$profile"

say "Automatic login on the first console"
mkdir -p /etc/systemd/system/getty@tty1.service.d
cat > /etc/systemd/system/getty@tty1.service.d/autologin.conf <<EOF
# Written by kiosk-setup.sh: log $RIDER in on tty1 with no password.
[Service]
ExecStart=
ExecStart=-/sbin/agetty -o '-p -f -- \\\\u' --noclear --autologin $RIDER %I \$TERM
EOF

say "Power button switches off cleanly"
mkdir -p /etc/systemd/logind.conf.d
cat > /etc/systemd/logind.conf.d/cycle-trainer.conf <<'EOF'
# Written by kiosk-setup.sh. A short press of the power button shuts down
# cleanly (this is systemd's default too; it is spelt out here on purpose).
[Login]
HandlePowerKey=poweroff
EOF

say "Automatic security updates"
cat > /etc/apt/apt.conf.d/20auto-upgrades <<'EOF'
// Written by kiosk-setup.sh (the same as dpkg-reconfigure unattended-upgrades).
APT::Periodic::Update-Package-Lists "1";
APT::Periodic::Unattended-Upgrade "1";
EOF

say "Firewall: nothing comes in"
if [ -f /etc/nftables.conf ] && ! grep -q kiosk-setup /etc/nftables.conf; then
  cp /etc/nftables.conf /etc/nftables.conf.before-kiosk
fi
cat > /etc/nftables.conf <<'EOF'
#!/usr/sbin/nft -f
# Written by kiosk-setup.sh. Nothing listens on the network anyway; this
# makes sure nothing new can. Replies to the laptop's own connections
# (updates, Strava), ping and address set-up are let in.
flush ruleset
table inet filter {
  chain input {
    type filter hook input priority filter; policy drop;
    iif lo accept
    ct state established,related accept
    ct state invalid drop
    meta l4proto { icmp, ipv6-icmp } accept
    udp sport 67 udp dport 68 accept
    ip6 saddr fe80::/10 udp sport 547 udp dport 546 accept
  }
  chain forward {
    type filter hook forward priority filter; policy drop;
  }
  chain output {
    type filter hook output priority filter; policy accept;
  }
}
EOF

say "Boot: hidden one-second menu, quiet, Linux only"
mkdir -p /etc/default/grub.d
cat > /etc/default/grub.d/cycle-trainer.cfg <<'EOF'
# Written by kiosk-setup.sh. The menu is hidden; press Esc during the one
# second it waits to see it. (With 0 seconds, Debian bug #902928 reports
# that Shift no longer shows it.)
GRUB_TIMEOUT=1
GRUB_TIMEOUT_STYLE=hidden
GRUB_CMDLINE_LINUX_DEFAULT="quiet loglevel=3"
# Don't list other systems (such as Windows on another disk) in the menu:
# the laptop boots Linux only. The computer's own boot menu still reaches
# them (F12 at power on on a Dell).
GRUB_DISABLE_OS_PROBER=true
EOF
if command -v update-grub >/dev/null; then update-grub; else echo "(no GRUB here: skipped)"; fi

say "Sound: the built-in speakers"
# The game plays to ALSA's default, which is sound card 0. On an Optimus
# laptop with the NVIDIA chip powered (KIOSK_GPU=nvidia), its HDMI-only
# sound card can come up as card 0 and the speakers fall silent. Point the
# default at the first card with an analog output, by name, so the order
# the cards appear in doesn't matter. An asound.conf of someone else's is
# left alone.
analog=$(grep -m1 -E '^[0-9]+-[0-9]+: .*Analog.*playback' /proc/asound/pcm 2>/dev/null | cut -d- -f1 || true)
if [ -n "$analog" ]; then
  n=$(echo "$analog" | sed 's/^0*//')
  card=$(cat "/proc/asound/card${n:-0}/id")
  if [ ! -f /etc/asound.conf ] || grep -q kiosk-setup /etc/asound.conf; then
    cat > /etc/asound.conf <<EOF
# Written by kiosk-setup.sh: sound goes to the $card card's speakers and
# headphone socket, not to an HDMI-only card that may come first.
defaults.pcm.!card $card
defaults.ctl.!card $card
EOF
    echo "Sound plays on card '$card'."
  else
    echo "(/etc/asound.conf isn't kiosk-setup's: left as it is)"
  fi
else
  echo "(no analog sound output found: ALSA's default left as it is)"
fi

say "Volume keys"
# With no desktop nothing answers the laptop's volume keys, so
# triggerhappy does: it reads the key presses and runs amixer, as a
# system user that may use the sound card and nothing else.
if [ -n "${card:-}" ]; then
  if ! id cycle-trainer-keys >/dev/null 2>&1; then
    useradd --system --no-create-home --shell /usr/sbin/nologin --groups audio cycle-trainer-keys
  fi
  mkdir -p /etc/triggerhappy/triggers.d /etc/systemd/system/triggerhappy.service.d
  cat > /etc/triggerhappy/triggers.d/cycle-trainer.conf <<EOF
# Written by kiosk-setup.sh: the volume keys (1 = press, 2 = held down).
KEY_VOLUMEUP    1 /usr/bin/amixer -q -c $card sset Master 5%+ unmute
KEY_VOLUMEUP    2 /usr/bin/amixer -q -c $card sset Master 5%+ unmute
KEY_VOLUMEDOWN  1 /usr/bin/amixer -q -c $card sset Master 5%-
KEY_VOLUMEDOWN  2 /usr/bin/amixer -q -c $card sset Master 5%-
KEY_MUTE        1 /usr/bin/amixer -q -c $card sset Master toggle
EOF
  cat > /etc/systemd/system/triggerhappy.service.d/cycle-trainer.conf <<'EOF'
# Written by kiosk-setup.sh: run the volume keys' commands as
# cycle-trainer-keys (in the audio group), not nobody.
[Service]
ExecStart=
ExecStart=/usr/sbin/thd --triggers /etc/triggerhappy/triggers.d/ --socket /run/thd.socket --user cycle-trainer-keys --deviceglob /dev/input/event*
EOF
  echo "The volume keys change the $card card's Master level."
else
  echo "(no analog sound output found: volume keys left alone)"
fi

say "Graphics chip"
mkdir -p /etc/cycle-trainer
gpu=${KIOSK_GPU:-$(cat /etc/cycle-trainer/gpu 2>/dev/null || echo intel)}
case $gpu in intel | nvidia) ;; *) echo "kiosk-setup: KIOSK_GPU is intel or nvidia, not '$gpu'" >&2; exit 1 ;; esac
echo "$gpu" > /etc/cycle-trainer/gpu
unit=/etc/systemd/system/cycle-trainer-gpu-clock.service
if [ "$gpu" = nvidia ]; then
  # Next to this script when run from a copy of the repository, else
  # downloaded like the game's installer.
  here=$(dirname "$0")
  if [ -f "$here/gpu-clock.sh" ]; then
    install -m 755 "$here/gpu-clock.sh" /usr/local/sbin/cycle-trainer-gpu-clock
  else
    f=$(mktemp)
    curl -fsSL -o "$f" "$RAW/gpu-clock.sh"
    install -m 755 "$f" /usr/local/sbin/cycle-trainer-gpu-clock
    rm -f "$f"
  fi
  cat > "$unit" <<'EOF'
# Written by kiosk-setup.sh (KIOSK_GPU=nvidia): the NVIDIA chip at its top
# clock, dropping to its lowest while too hot. Stop it to undo.
[Unit]
Description=Cycle trainer: NVIDIA chip at its top clock
After=sys-kernel-debug.mount

[Service]
ExecStart=/usr/local/sbin/cycle-trainer-gpu-clock

[Install]
WantedBy=multi-user.target
EOF
  echo "The game runs on the NVIDIA chip (nouveau) at its top clock."
else
  if [ -f "$unit" ]; then
    if command -v systemctl >/dev/null; then systemctl disable --now cycle-trainer-gpu-clock.service || true; fi
    rm -f "$unit" /usr/local/sbin/cycle-trainer-gpu-clock
  fi
  echo "The game runs on the built-in (Intel) graphics."
fi

say "Services"
if command -v systemctl >/dev/null; then
  systemctl enable nftables.service bluetooth.service
  if [ -n "${card:-}" ]; then systemctl enable triggerhappy.service; fi
  # Nothing here needs the network before the game starts (it looks for
  # updates again ten minutes after a failed check), so boot doesn't wait.
  for unit in NetworkManager-wait-online.service ifupdown-wait-online.service systemd-networkd-wait-online.service; do
    if systemctl is-enabled "$unit" >/dev/null 2>&1; then systemctl disable "$unit"; fi
  done
  if [ "$gpu" = nvidia ]; then systemctl enable cycle-trainer-gpu-clock.service; fi
  if [ -d /run/systemd/system ]; then
    systemctl daemon-reload
    systemctl restart nftables.service
    if [ -n "${card:-}" ]; then systemctl restart triggerhappy.service; fi
    if [ "$gpu" = nvidia ]; then systemctl restart cycle-trainer-gpu-clock.service; fi
  fi
fi

if [ "${KIOSK_SKIP_GAME:-0}" != 1 ]; then
  say "The game"
  # Downloaded first, not piped: in a pipe a failed download would be
  # an empty script that "succeeds", and the set-up would say Done.
  su - "$RIDER" -c "f=\$(mktemp) && curl -fsSL -o \$f $GAME_INSTALL && sh \$f; rc=\$?; rm -f \$f; exit \$rc"
fi

say "Done"
echo "Restart the laptop: it should log $RIDER in and start the game."
echo "Ctrl+Alt+F2 gives a login prompt for your own account at any time."

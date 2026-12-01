# Setting up the laptop from scratch

How to turn the old Dell (Intel HD 4000 with an NVIDIA GT 640M) into a
machine that switches on straight into the game: the smallest Linux that
runs it, no desktop and no window manager, security updates by
themselves, and a clean way out to a shell and to switch off.

Most of it is one script, [`packaging/kiosk-setup.sh`](../packaging/kiosk-setup.sh),
run once on a fresh install. This page says what to install first, what the
script does and why, and what is still to be tried on the real laptop.

**What hasn't been tried yet.** Everything here has been checked against
Debian's own documentation, and there is a script to try the set-up in a
Debian 13 container (see [How this is tested](#how-this-is-tested)), but
none of it has run on the Dell itself. The list of things to check there is at the end:
[Still to try on the laptop](#still-to-try-on-the-laptop).

## Contents

- [What you end up with](#what-you-end-up-with)
- [Why this set-up](#why-this-set-up)
- [1. Before you start](#1-before-you-start)
- [2. Install a minimal Debian 13](#2-install-a-minimal-debian-13)
- [3. Run the kiosk set-up](#3-run-the-kiosk-set-up)
- [Graphics: the HD 4000 and the GT 640M](#graphics-the-hd-4000-and-the-gt-640m)
- [Wi-Fi, sound and Bluetooth](#wi-fi-sound-and-bluetooth)
- [Getting out, and switching off](#getting-out-and-switching-off)
- [Security and updates](#security-and-updates)
- [Making the boot faster](#making-the-boot-faster)
- [Undoing it](#undoing-it)
- [How this is tested](#how-this-is-tested)
- [Still to try on the laptop](#still-to-try-on-the-laptop)
- [Sources](#sources)

## What you end up with

1. Power on. The boot menu is hidden (Esc in the first second shows it)
   and the boot is quiet.
2. Linux logs the `rider` account in on the first console by itself, with
   no password and no login screen.
3. That login starts a bare X server with the game full screen in it:
   no desktop, no window manager, no mouse pointer, and the screen never
   blanks.
4. The game updates itself from GitHub releases as it already does
   (`~/cycle-trainer/run.sh`, see the README).
5. Quit the game (Esc on the profiles screen) and a text screen offers:
   Enter to start it again, `s` for a shell, or the power button to switch
   off. Left alone, the game starts again after 30 seconds.
6. A short press of the power button shuts down cleanly at any time.

## Why this set-up

**Debian 13 ("trixie"), netinstall, nothing else ticked.** The game needs
64-bit Linux with glibc 2.35 or later (Debian 12, Ubuntu 22.04 or newer).
Debian 13 is the current stable release (13.0 in August 2025; 13.8 on
21 November 2026), with full security support until August 2028 and LTS
until June 2030. Debian 12 left regular security support in July 2026,
so it isn't worth starting on now. Debian's netinstall without a desktop
is about as small as a general distribution gets while keeping ordinary
`apt` security updates, and its installer now brings the non-free
firmware that the Wi-Fi and Bluetooth chips usually need by itself.

**Xorg with no window manager, not a Wayland kiosk.** The game is built
on raylib with GLFW for X11 only (see `CMakeLists.txt`), so a Wayland
kiosk compositor such as `cage` would still have to run it through
Xwayland: two display servers instead of one. A bare X server started
with `startx` from the console, running only the game, is the fewest
moving parts. GLFW asks X not to blank the screen while a window is full
screen, and the session also turns blanking and DPMS off with `xset`, so
the screen stays on during a long steady ride with no key pressed.

**Automatic console login rather than a display manager.** A display
manager (GDM, LightDM and so on) is another service with its own login
screen and its own updates. systemd's console login can log one account
in by itself, and the account's `~/.profile` starts X. The account has
no password and no `sudo`, so the automatic login gives nobody more than
the game.

## 1. Before you start

- **An SSD**, if the laptop still has its original hard disk. On a
  laptop this age it is likely to make more difference to the boot time
  than everything else on this page put together (not measured on this
  Dell).
- **A USB stick** of 1 GB or more, and the Debian 13 **amd64
  netinst** image from [debian.org](https://www.debian.org/distrib/netinst),
  written to it (for example with `dd`, balenaEtcher or Raspberry Pi
  Imager).
- **The BIOS** (F2 at power on on most Dells of this age): boot from the
  internal disk first, turn on a "Fast Boot" option if it has one, and
  turn off network (PXE) boot. Whether this Dell offers UEFI or only
  legacy BIOS boot doesn't matter to anything here.
- **Your Wi-Fi name and password**, or a network cable for the install.

## 2. Install a minimal Debian 13

Boot the stick and choose **Install** (the text installer). Go through it
as usual, with these choices:

- **Root password: leave it empty.** Debian then locks the root account
  and gives the first user `sudo`. That first user is your own admin
  account (say `andy`), with a real password. It is not the account that
  rides; the script makes that one.
- **Network:** pick the Wi-Fi network and type its password, or use a
  cable. The installer keeps that set-up for the installed system.
- **Partitioning:** "Guided - use entire disk" with everything in one
  partition is fine.
- **Software selection** (the "tasksel" screen): **untick everything**,
  including "Debian desktop environment", "GNOME" and "SSH server".
  "Standard system utilities" is optional; leaving it unticked is
  smaller. You can add any tool later with `apt`.
- **GRUB:** install it to the primary disk.

When it restarts you get a text login. Log in as your own account.

## 3. Run the kiosk set-up

```bash
sudo apt install curl
curl -fsSLO https://raw.githubusercontent.com/andymantell/cycle-trainer/main/packaging/kiosk-setup.sh
less kiosk-setup.sh            # read it first: it runs as root
sudo sh kiosk-setup.sh         # or: sudo sh kiosk-setup.sh <name> for another account name
sudo reboot
```

It is safe to run again; it rewrites its own files and nothing else. It:

| Step | What it does |
|---|---|
| Packages | The game's libraries (the README's list, under Debian 13's new names such as `libcurl4t64`), Xorg's core server with its built-in modesetting driver, Mesa, libinput for the keyboard and touchpad, `xinit`, `xset`, BlueZ, ALSA's tools, `unattended-upgrades` and `nftables`. All with `--no-install-recommends`, so nothing else comes along |
| The rider | A `rider` account with a locked password and no `sudo` |
| The session | `/usr/local/bin/cycle-trainer-kiosk` (starts X, then the menu when the game closes), `/usr/local/share/cycle-trainer/xinitrc` (the whole X session: `xset`, then `~/cycle-trainer/run.sh`), and a marked block at the end of the rider's `~/.profile` that runs the kiosk on the first console only |
| Automatic login | `/etc/systemd/system/getty@tty1.service.d/autologin.conf`: the first console logs `rider` in by itself |
| Power button | `/etc/systemd/logind.conf.d/cycle-trainer.conf`: a short press shuts down cleanly (systemd's default, spelt out) |
| Updates | `/etc/apt/apt.conf.d/20auto-upgrades`: turns on `unattended-upgrades` (the same file `dpkg-reconfigure unattended-upgrades` writes) |
| Firewall | `/etc/nftables.conf`: drops everything coming in except replies to the laptop's own connections, ping and address set-up. The old file is kept as `/etc/nftables.conf.before-kiosk` |
| Boot | `/etc/default/grub.d/cycle-trainer.cfg`: menu hidden, one second to press Esc, `quiet loglevel=3`, other systems such as Windows left out of the menu; then `update-grub` |
| Services | Turns on `nftables` and `bluetooth`; turns off any "wait for the network" service, since nothing needs the network before the game starts |
| The game | Runs [`packaging/install.sh`](../packaging/install.sh) as `rider`, into `/home/rider/cycle-trainer` |

After the restart the game should come up by itself. Then go through
"Your first ride" in the README.

## Graphics: the HD 4000 and the GT 640M

**Use the Intel HD 4000 only.** This needs nothing installed beyond what
the script installs.

- Debian 13 has **no NVIDIA driver for this card**. The GT 640M is a
  Kepler GPU (check: `lspci -nn | grep -i nvidia`; some "GT 640M LE"
  chips are the older Fermi), and NVIDIA's 470 driver branch was
  announced as the last for Kepler. Debian's release notes for 13 say the 470 packages "are no
  longer supported upstream and have been removed from trixie".
  Installing NVIDIA's own `.run` driver would mean an unmaintained driver
  rebuilt against every kernel update, which is the opposite of easy
  security updates.
- **Mesa** runs the HD 4000 with OpenGL 4.2 (both its `crocus` driver
  and the older `i965` expose 4.2 on Ivy Bridge); the game needs 3.3.
- **Leave `nouveau` (the open NVIDIA driver) loaded; don't blacklist it.**
  On Optimus laptops it turns runtime power management on by default
  (`runpm`), which should switch the GT 640M off while nothing uses it.
  Without a driver nothing would power it down, and it would sit there
  using battery and making heat. To check, after boot:

  ```bash
  cat /sys/bus/pci/devices/0000:01:00.0/power/runtime_status   # "suspended" is what we want
  ```

  (`lspci | grep -i nvidia` gives the address if it isn't `01:00.0`.)
  If the BIOS has an option to switch the NVIDIA chip off entirely, that
  is fine too; most Optimus laptops don't.

**Optional experiment: the GT 640M through nouveau.** Mesa can run one
program on the second GPU with `DRI_PRIME=1`. Nouveau runs Kepler cards
at their low boot-time clock speed unless reclocked by hand (which is
experimental), so it is likely to be slower than the HD 4000, but it is
easy to compare from a shell on the laptop:

```bash
~/cycle-trainer/current/trainer --bench 60
DRI_PRIME=1 ~/cycle-trainer/current/trainer --bench 60
```

Only if the second is clearly faster would it be worth adding
`DRI_PRIME=1` to the session. **F1** in the game shows the frame-time
panel either way.

## Wi-Fi, sound and Bluetooth

**Wi-Fi.** The installer sets up the network it was given, and Debian's
installer looks for and installs the firmware the Wi-Fi chip needs. To
see what it set up: `ip a` and `cat /etc/network/interfaces`. A network
cable needs nothing. The game doesn't need the network at boot: it looks
for updates again ten minutes after a check that failed, and Strava
uploads wait and retry.

**Strava sign-in on the kiosk.** There is no web browser on the laptop,
so press **P** on Strava's settings to sign in on your phone instead (see
"Strava" in the README).

**Sound.** The game plays through ALSA directly: no PulseAudio or
PipeWire, which a single full-screen program doesn't need. If it is
silent, from a shell run `alsamixer`, unmute (M) and raise Master and
Speaker, then save the levels with `sudo alsactl store`. `--no-sound`
leaves the sound card alone.

**Bluetooth.** BlueZ runs as the `bluetooth` service, and its default
policy lets an ordinary user talk to it, so the rider needs no extra
groups. Run the README's checks from a shell:
`~/cycle-trainer/current/trainer --ble-scan`. Intel Bluetooth chips get
their firmware from the same `firmware-iwlwifi` package as Intel Wi-Fi,
which the installer adds when it sees one.

## Getting out, and switching off

| To | Do |
|---|---|
| Switch off | A short press of the power button, at any time. The ride being ridden is already on disk, so a ride cut short this way is filed at the next start |
| A shell as the rider | Quit the game (Esc on the profiles screen), then `s` and Enter. `exit` goes back to the game |
| A shell as yourself (admin) | **Ctrl+Alt+F2** at any time, even mid-ride, and log in. **Ctrl+Alt+F1** goes back to the game |
| The boot menu | Press **Esc** during the blank second before Linux starts |
| Windows, or another system on a second disk | Tap **F12** at power on for the Dell's own boot menu and pick that disk. The set-up stops GRUB listing other systems (`GRUB_DISABLE_OS_PROBER=true`) so it never waits on a menu |
| See why the game stopped | `~/.cache/cycle-trainer-session.log` (the rider's), and `~/.local/share/xorg/Xorg.0.log` for X |

**Closing the lid** suspends the laptop (systemd's default). The trainer's
Bluetooth connection won't survive that; open the lid and the game
reconnects as it does after any drop-out. To make the lid do nothing,
add `HandleLidSwitch=ignore` to `/etc/systemd/logind.conf.d/cycle-trainer.conf`.

## Security and updates

**What can be reached from outside: nothing.** No SSH server, no desktop
services, no display manager, and `nftables` drops anything coming in
that isn't a reply to the laptop's own connections. The only port the
game opens is the Strava sign-in's, during sign-in, on `localhost` only.

**What runs:** systemd, the console login, X with the game, D-Bus,
BlueZ, the network set-up from the installer, and the update timers.

**Security updates are automatic.** `unattended-upgrades` installs
updates from Debian 13 itself and from `trixie-security` (its default
list). apt's timers fetch at about 06:00 and 18:00 and install at about
06:00, and catch up shortly after boot when the laptop was off at those
times. So an update can install in the background soon after switching
on; on this laptop that might show as a brief stutter if it happens
mid-ride. A new kernel takes effect at the next boot, which on a
laptop that is switched off after each ride is the next ride. To see what
it did: `/var/log/unattended-upgrades/`.

**Moving to the next Debian release** is not automatic, by design. Debian
13 is supported until 2030; the release notes for the next one say how.

**The game's own updates** come from this repository's GitHub releases,
and are only installed if they're signed with the release key, which only
the Release workflow (through the `RELEASE_SIGNING_KEY` secret) and your
own safe copy hold. Someone who could replace a release's files can't get
their build onto the laptop without that key. Someone with full access to
the GitHub account could still change the workflow or the secret, so keep
two-factor sign-in on that account.

**At the keyboard.** The automatic login gives whoever is at the laptop
the rider's account: the game, and a shell with no `sudo`. Your admin
account keeps its own password. A BIOS password would stop someone
booting another system from a USB stick, if that matters at home.

## Making the boot faster

The script already does the main things: one hidden second in GRUB, a
quiet kernel, no display manager, no desktop, nothing waiting for the
network, and X starting straight from the console login.

**On the Dell (1 December 2026):** 12 seconds from pressing the power
button to the game on screen, with the set-up exactly as above.

**Measure before changing anything else:**

```bash
systemd-analyze                                 # firmware, loader, kernel and userspace times
systemd-analyze critical-chain getty@tty1.service   # what the login waited for
systemd-analyze blame | head -20               # the slowest services
```

Things worth trying only if those numbers point at them:

- **The firmware and loader times** are the BIOS: Fast Boot, and nothing
  in the boot order before the disk.
- **The kernel time** includes loading the initramfs. A smaller one
  loads faster from a slow disk: set `MODULES=dep` in
  `/etc/initramfs-tools/initramfs.conf`, then `sudo update-initramfs -u`.
  It then only carries what this laptop needs, so keep the USB stick for
  rescue.
- **A slow service** in `blame` can usually be turned off with
  `sudo systemctl disable <name>` if the laptop doesn't need it. Leave
  `apt-daily*` (the updates), `bluetooth` and `nftables` alone.
- **No boot menu at all** (`GRUB_TIMEOUT=0` in
  `/etc/default/grub.d/cycle-trainer.cfg`, then `sudo update-grub`)
  saves the last second, but then there is no way into the menu except
  the USB stick: Debian bug #902928 reports that holding Shift no longer
  brings the menu up with a hidden menu and a timeout of 0.

## Undoing it

Everything the script writes is in these files; delete them (and the
block between the `cycle-trainer kiosk` markers in `/home/rider/.profile`),
then `sudo update-grub` and `sudo systemctl daemon-reload`:

```
/etc/systemd/system/getty@tty1.service.d/autologin.conf
/etc/systemd/logind.conf.d/cycle-trainer.conf
/etc/default/grub.d/cycle-trainer.cfg
/etc/apt/apt.conf.d/20auto-upgrades
/etc/nftables.conf            (the original is /etc/nftables.conf.before-kiosk)
/usr/local/bin/cycle-trainer-kiosk
/usr/local/share/cycle-trainer/
```

## How this is tested

[`packaging/kiosk-test.sh`](../packaging/kiosk-test.sh) tries the set-up
in a clean Debian 13 Docker container, on any computer with Docker:

```bash
packaging/kiosk-test.sh                                      # with the latest release
packaging/kiosk-test.sh cycle-trainer-linux-x86_64.tar.gz    # with your own build (packaging/package.sh)
```

It checks that the README's install line resolves on Debian 13, runs
`kiosk-setup.sh` twice, checks what it wrote (the firewall rules parse,
the services are enabled, the rider has no `sudo`,
`unattended-upgrade --dry-run` runs), checks `ldd` finds every library
the game needs, then starts the kiosk's X session under Xvfb to see the
game come up and stay up, and saves the menu as Debian 13 drew it in
`kiosk-test-menu.png`. It isn't part of CI.

A container has no bootloader, console login, GPU or Bluetooth, so the
boot itself (GRUB, the automatic login, Xorg on the real screen, the
power button) can only be checked on the laptop. A virtual machine
(QEMU) could test the boot-to-game part end to end; that is a possible
later step, not done yet.

## Still to try on the laptop

- Done on 1 December 2026: the whole boot, from a hidden menu through
  the automatic login and Xorg on the HD 4000 to the game full screen,
  in 12 seconds. Still to check: that Esc in the first second shows the
  menu, and where the time goes (`systemd-analyze`).
- Done on 1 December 2026: `--bench 60` at 1920×1080 gave **38 fps on
  the HD 4000** (26.2 ms a frame on average, worst 28.9 ms) and **23 fps
  on the GT 640M through nouveau** with `DRI_PRIME=1` (42.6 ms, worst
  87.3 ms), so the kiosk stays on Intel. The card's `runtime_active_time`
  rose by about 70 seconds over that run, so it really drew it. Run
  benchmarks from the rider's shell (quit the game, then `s`), for
  example `startx ~/cycle-trainer/current/trainer --bench 60 -- :0
  vt$XDG_VTNR -keeptty > ~/bench.txt 2>&1`.
- That the screen doesn't blank or sleep during a long ride with no key
  pressed.
- Sound through ALSA from the laptop's speakers or headphone socket.
- The power button shuts down cleanly from the game, and Ctrl+Alt+F2 /
  F1 switch consoles out of and back into the game.
- Which Wi-Fi and Bluetooth chips this Dell has, and that the installer
  found their firmware.
- Whether background updates are noticeable during a ride.

## Sources

Read for this page (29 November 2026):

- Debian 13 release information, dates and support: [debian.org/releases/trixie](https://www.debian.org/releases/trixie/)
- Debian 12 leaving regular security support: [Debian news, 12 July 2026](https://www.debian.org/News/2026/20260712.en.html)
- Debian 13 release notes, removal of the NVIDIA 470 packages: [Issues to be aware of for trixie](https://www.debian.org/releases/trixie/release-notes/issues), and [What's new](https://www.debian.org/releases/trixie/release-notes/whats-new.html) (64-bit `time_t`, kernel 6.12)
- State of the 470 packages in Debian: [tracker.debian.org](https://tracker.debian.org/pkg/xserver-xorg-video-nvidia-tesla-470)
- Firmware in the installer: [Debian 13 installation guide, 2.2](https://www.debian.org/releases/trixie/amd64/ch02s02.en.html)
- nouveau's `runpm` and reclocking options: [nouveau kernel module parameters](https://nouveau.freedesktop.org/KernelModuleParameters.html)
- Power button default: [logind.conf(5)](https://www.freedesktop.org/software/systemd/man/logind.conf.html)
- BlueZ's D-Bus policy for ordinary users: [bluetooth.conf](https://kernel.googlesource.com/pub/scm/bluetooth/bluez/+/master/src/bluetooth.conf)
- GLFW turning the X screensaver off for full-screen windows: [GLFW 3.4 `src/x11_window.c`](https://github.com/glfw/glfw/blob/3.4/src/x11_window.c) (`acquireMonitor`)
- What `unattended-upgrades` installs by default: [50unattended-upgrades.Debian](https://github.com/mvo5/unattended-upgrades/blob/master/data/50unattended-upgrades.Debian)
- apt's update timers: `apt-daily.timer` and `apt-daily-upgrade.timer` as shipped in the `debian:trixie` image
- Debian 13's `libcurl4t64` and other renamed packages: by running the set-up in a `debian:trixie` container
- GRUB's hidden menu with a timeout of 0: [Debian bug #902928](https://alioth-lists.debian.net/pipermail/pkg-grub-devel/2018-July/015953.html)
- Mesa's crocus driver on Ivy Bridge: [Phoronix](https://www.phoronix.com/review/ivy-bridge-crocus)
- NVIDIA ending Kepler support with R470: [TechPowerUp](https://www.techpowerup.com/282478/nvidia-to-end-kepler-support-with-r470-drivers-9-years-after-release-support-roadmap)
- Nouveau reclocking on Kepler: [Phoronix](https://www.phoronix.com/review/nouveau-linux44-reclock) (from search results, not read in full)

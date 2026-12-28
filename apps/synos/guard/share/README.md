# guard/share — the rights the package gives

`packaging/` installs these. Nothing here runs as part of a synos service, and synos works without any
of them: `synos-guard --once check` then says what is missing. A user has the rights after
`sudo usermod -aG synos <user>` **and a new login**.

| file | goes to | gives members of `synos` |
|---|---|---|
| `sysusers.d/synos.conf` | `/usr/lib/sysusers.d/` | the group itself |
| `limits.d/95-synos.conf` | `/etc/security/limits.d/` | FIFO up to 89, locked memory, nice down to -11 |
| `tmpfiles.d/synos-cpufreq.conf` | `/usr/lib/tmpfiles.d/` | writing the governor and the energy preference |
| `systemd/system/synos-cpufreq.service` | `/usr/lib/systemd/system/`, enabled | the same, for a cpufreq driver that loads late |
| `udev/90-synos.rules` | `/usr/lib/udev/rules.d/` | `/dev/cpu_dma_latency`; and USB sound devices stay awake |
| `systemd/system/user@.service.d/50-synos.conf.optional` | not installed | the limits on a system without `pam_limits` for user services |
| `systemd/user/synos-rt.conf.optional` | not installed | notes for a drop-in of one service |

After installing: `systemd-sysusers`, `systemd-tmpfiles --create synos-cpufreq.conf`, `udevadm control --reload`,
`udevadm trigger --name-match=cpu_dma_latency`, `systemctl daemon-reload`.
Removing the files takes the rights away at the next boot.

## Why this way

- **tmpfiles and not udev for the governor.** A frequency policy is not a device: the kernel's `dev_uevent_filter`
  lets events through only for devices, so udev never hears of a policy (read in the kernel source;
  `policy0` also has no `uevent` file).
- **Limits and not file capabilities.** `cap_sys_nice` on a program would let it change every thread
  of the machine, and works for that one program only.
- **Not rtkit.** It grants at most priority 20 by default, below what the table asks for.

## Verified, and not

Verified 2026-12-28:
- Ubuntu 22.04: `/etc/pam.d/systemd-user` has `pam_limits.so`, so `limits.d` reaches user services there.
- In a user unit (systemd 249): `LimitRTPRIO=80` changes nothing when the user's limit is 0; `AllowedCPUs=2` changes
  nothing; `CPUAffinity=2` works.
- Kernel 6.12: without `RLIMIT_NICE` a thread can enter `SCHED_IDLE` and not leave it; "reset on fork" cannot be cleared.
- Armbian's build repository: the RK3588 kernels start with `ondemand` and have `cpufreq-dt` built in; its boot script writes
  the governor's value and not its rights. `rockchip64-current` has `RT_GROUP_SCHED` built in but off by default.
- The tmpfiles, sysusers and service files parse and do what they say in a private root (`tests/share.sh`).

NOT verified: any of these installed on a real machine; that Debian 12 and 13 have `pam_limits` in `systemd-user`
(Ubuntu's comes from Debian's packaging, but I could not read Debian's own file); the udev rules on a live device
(`ID_USB_INTERFACES` was read on a real sound device and has the form the rule expects); `z` on a real sysfs.

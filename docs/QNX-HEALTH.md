# CIC health checks: what the QNX bench can measure

These are read-only observations for a bench with an existing QNX shell.
They are not prerequisites for using the USB menu. No coding, USB insertion,
remount, installation, or log clearing is required. Do not post raw logs,
file paths from a vehicle, phone identifiers, or screenshots of private data.

## Snapshot

```sh
uname -r
mount
df -k
pidin -p HmiMain times
pidin -p HmiMain mem
pidin -p HmiMain fds
command -v sloginfo
```

Tested on a volatile CIC guest reporting QNX 6.3.2. All commands above
returned data there. On a different image, treat missing commands, permission
errors, empty tables and missing mounts as **unavailable**, not zero.
`pidin fds` was added in 6.3.2. Do not assume it exists on earlier images.
If collecting system events locally, avoid `sloginfo -c`: it clears the buffer.
The test guest had `/bin/sloginfo` but no `wc`. Count records on the host.

| Observation on one guest, without a phone | What to compare |
|---|---|
| `times`: user 11.732 → 11.823 s, system 2.778 → 2.889 s | Same PID and boot. Subtract the totals and divide by a measured guest elapsed interval, not host wall time. These two samples alone are not a CPU percentage. |
| `mem`: code 17M, data 18M at both samples | Read process columns once, not once per thread. Separate shared mappings and stacks. This is neither private heap usage nor proof of leak freedom. |
| `fds`: descriptor rows present | Compare actual descriptor entries after settling. Exclude headings, command echoes and process names. A restricted listing is not a full count. |
| `mount` and `df -k`: five output lines each | Match the intended filesystem and numeric columns. Free space describes retained data, not bytes written over time. |

Two negative controls on that snapshot: `df -k /mnt/hbdebug` returned
status 0 and “No such file or directory”; `df -k /mnt/EFS_RO` returned
status 0 without a data row. Neither result measures the vehicle HDD.

## Comparison protocol

Keep the build, snapshot, input sequence and settling interval fixed.
Compare stock, plugin idle and an active session separately. Run each at
least three times, logging disabled then enabled. Record the PID, guest
monotonic timestamps, CPU counters, memory, descriptor and thread counts,
file count and retained bytes. Count bytes actually accepted by writes,
dropped bytes and errors separately from final file sizes. A rotated file
can stay small even during sustained writing.

Repeat connection and call/resume sequences; compare the idle baseline
after each cycle. Report successes and failures alongside median and p95
latency. Flag process restarts instead of subtracting counters across PIDs.
Do not count a failed phone connection as a completed CarPlay session.

These checks do not establish DSP utilization, real USB electrical behavior,
flash wear, fan response or cabin-temperature limits. Those require physical
measurements, not a VM estimate.

## Optional ASIX adapter: guest observation, 2026-12-28

The coding stick does not require Ethernet. This separate VMCIC test used
an emulated adapter, not an adapter plugged into an E84. The guest booted
without it. The test did not run the coding menu or a writer.

| Phase | Guest observation | HmiMain |
|---|---|---|
| Before insertion | No `en0` entry under `/dev/io-net` | Running |
| Adapter attached | `en0` appeared; `nicinfo` reported an ASIX controller and 100 Mb/s full duplex | Same PID |
| Adapter removed | `en0` disappeared | Same PID |

The reported link rate is not a throughput measurement. The guest lacked
the `usb` utility, so this trace does not establish a physical adapter's
USB ID. No claim is made about other firmware, physical adapters, or which
CAFD a vehicle supports.

For a repeat on an isolated bench, capture `ls /dev/io-net` and
`pidin -p HmiMain times` at all three stages, plus `nicinfo` while attached.
Check the supervisor log for HmiMain termination immediately afterwards.
In a separate process-loss control, the supervisor logged termination and
did not restart HmiMain during the 45-second observation. A missing log
entry alone cannot rule out a hang or a rotated log. Keep addresses private.

Reference: QNX Neutrino 6.3.2 Utilities Reference, `pidin`, `df` and
`sloginfo`; Library Reference, `write` and `fsync`.

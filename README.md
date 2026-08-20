# lan-device-monitor

`lan-device-monitor` is a Linux-only, read-only C++17 command-line utility for recording devices visible in a local interface's kernel neighbour tables. It has no GUI, TUI, daemon, telemetry, cloud service, packet-content capture, port scan, authentication attempt, or network configuration feature.

## Features

- Deterministic active-interface selection, with explicit `--interface` validation.
- Correct IPv4 CIDR arithmetic for `/0` through `/32`; large networks are noted and never range-probed.
- Passive IPv4 discovery from `/proc/net/arp` and IPv6 discovery through the rtnetlink `RTM_GETNEIGH` API.
- MAC-first identity, IP-change recognition, randomized/missing-MAC ambiguity marking, and IPv6-aware fallback identity.
- Small bundled offline OUI seed table with `Unknown` fallback; extend `data/oui.csv` and the compiled table together in a future release.
- Local JSON history, atomic replacement, corruption backup, state transitions, missed-scan grace periods, text/JSON/Markdown output.

## Safety and limitations

Use only on networks you are authorized to monitor. Discovery is passive: it reads the kernel neighbour cache and deliberately sends no ICMP, ARP, NDP, or port probes. A device missing from the cache is **not** proof that it is absent: it may be asleep, silent, isolated, in another VLAN, firewall-protected, or simply never contacted by this host. Reverse DNS is attempted only after neighbour collection in an isolated helper process, with a 250 ms cap per unicast neighbour; unsuccessful or timed-out lookups are simply `unknown`.

## Supported environments

Any modern Linux distribution with `getifaddrs(3)`, `/proc/net/arp`, `/proc/net/route`, and rtnetlink (`NETLINK_ROUTE`) available — kernels and glibc/musl versions found on current Debian, Ubuntu, Fedora, RHEL, and Alpine are all supported. No `arp`, `ifconfig`, or `route` binaries are required. Works as an unprivileged user; discovery is limited to what the kernel already exposes to that user, and is not enhanced by root.

## Requirements and build

Linux, a C++17 compiler, CMake 3.16+, and standard Linux headers are required. No network dependency is downloaded at build time.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
sudo cmake --install build
```

## Usage

```sh
lan-device-monitor scan --interface eth0
lan-device-monitor watch --interval 30 --missed-scans 3
lan-device-monitor list
lan-device-monitor history --format markdown
lan-device-monitor report --format json --output report.json
```

### Watch-mode example

```text
$ lan-device-monitor watch --interval 30 --missed-scans 3
LAN Device Monitor 1.0.0
Monitoring interface: wlan0
Network: 192.168.1.0/24
Interval: 30 seconds
[12:04:17] Device appeared
          IP:       192.168.1.54
          MAC:      12:34:56:78:9a:bc
          Hostname: unknown
[12:07:42] Device disappeared
          IP:       192.168.1.54
          MAC:      12:34:56:78:9a:bc
^C
Monitoring stopped.
```

`watch` polls at the configured interval, applies the `--missed-scans` grace period before declaring a device `MISSING`, and exits cleanly (code 0) on `SIGINT`/`SIGTERM`, closing any open sockets/file handles and leaving no child processes behind.

## History behavior

History defaults to `$XDG_CONFIG_HOME/lan-device-monitor/history.json`, or `$HOME/.config/lan-device-monitor/history.json` (override with `--history-file PATH`). It contains device metadata (MAC, last IP, hostname, vendor, interface, first/last seen, observation and appearance/disappearance counters) and state-change events, never packet payloads or credentials. Writes are atomic (temp file + rename) so a crash mid-write cannot corrupt the file. If the existing file is unreadable/corrupt, it is renamed with a `.corrupt-<epoch>` suffix and monitoring continues with fresh in-memory history rather than crashing.

## JSON output example

JSON output is structured (objects and arrays, not embedded presentation text) and designed for scripts and future tooling. `--output FILE` writes only to the specified file. ANSI color is never emitted, so redirected output remains clean. Example (`lan-device-monitor report --format json`), abbreviated:

```json
{
    "version": "1.0.0",
    "timestamp": "2026-08-12T23:55:54Z",
    "interface": "eth0",
    "network": "169.254.0.20/30",
    "current_devices": [
        {
            "id": "mac:33:33:00:00:00:02",
            "ip": "ff02::2",
            "mac": "33:33:00:00:00:02",
            "hostname": "unknown",
            "vendor": "Unknown",
            "interface": "eth0",
            "state": "ACTIVE",
            "identity_ambiguous": true,
            "first_seen": "2026-08-12T23:55:20Z",
            "last_seen": "2026-08-12T23:55:54Z",
            "observations": 6,
            "appearances": 1,
            "disappearances": 0,
            "missed_scans": 0
        }
    ],
    "previously_observed_devices": [],
    "statistics": { "known_devices": 4 },
    "history_events": [],
    "discovery_limitations": [
        "Discovery reads the kernel neighbour tables only; silent, sleeping, segmented, or uncontacted devices may not appear."
    ]
}
```

## Exit codes

| Code | Meaning |
|---:|---|
| 0 | Success |
| 2 | Invalid CLI usage |
| 3 | Interface/network discovery error |
| 4 | History/output I/O error |
| 5 | Permission error (reserved) |
| 70 | Internal error |

## Limitations

- Discovery is passive (kernel neighbour tables only); a device absent from the results is not proof it is off the network — see "Safety and limitations" above.
- The bundled OUI vendor table is a small seed dataset, not a comprehensive registry; most vendors will show as `Unknown` until the table is extended.
- Reverse DNS is best-effort and time-boxed; environments without a resolver simply show `unknown` hostnames.
- IPv6 privacy/temporary addresses can make an address-only identity unstable across scans; identity falls back to the MAC when available and is explicitly flagged `ambiguous` otherwise.
- Very large subnets (more than 65,536 addresses) are reported but not enumerated by default; pass `--allow-large-scan` to acknowledge scanning them.

## Development and testing

Development build with tests and strict warnings:

```sh
cmake -S . -B build -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Debug -DLDM_ENABLE_WERROR=ON
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
cppcheck --enable=warning,performance,portability --std=c++17 --error-exitcode=1 -I include src tests
```

Tests are split into two CTest targets:

- `unit` — a self-contained binary (`ldm_unit_tests`) covering IPv4/CIDR parsing, interface selection, MAC parsing/validation, vendor lookup, device identity, state transitions and grace periods, history (de)serialization and corrupt-file recovery, JSON/Markdown/text rendering, and CLI parsing/error handling — all against deterministic fixtures and mocked discovery providers, never the host LAN.
- `cli_integration` — a shell script (`tests/integration.sh`) that exercises the compiled `lan-device-monitor` binary directly: `--help`/`--version`, invalid-interface handling, JSON schema validation, Markdown output, history persistence, `watch` + `SIGINT`, and (when the sandbox allows unprivileged network namespaces) an isolated `veth` pair scan so no test depends on or scans the real/uncontrolled LAN.

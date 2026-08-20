# Changelog

## Unreleased - 2026-08-19

- Fixed a text-output formatting bug where a long IPv6 address (or any value at or beyond a
  column's display width) could run directly into the next column with no separating
  whitespace, e.g. an IPv6/MAC pair rendering as `fe80::a699:a8ff:fe7e:df32a4:99:a8:7e:df:32`.
  JSON output was never affected. Applies to scan, list, and history text rendering.
- Fixed IPv6 multicast neighbour entries (all-nodes/all-routers/solicited-node/mDNS groups in
  `ff00::/8`, resolved to `33:33:xx:xx:xx:xx` MACs) being counted and listed as discovered LAN
  devices. These are group destinations, not individual hosts, and are now excluded from
  discovery and device counts; this is noted in the report's limitations section.
- Improved automatic interface selection to prefer a physical LAN interface (detected via
  `/sys/class/net/<name>/device`) over virtual interfaces such as `docker0`, `br-*`, or `veth*`,
  which previously could be picked first based on alphabetical ordering alone. Explicit
  `--interface` selection is unaffected and still supports virtual interfaces directly; automatic
  selection still falls back to a virtual interface if no physical one is available.

## 1.0.0 - 2026-08-12

- Initial Linux-only passive LAN neighbour monitor.
- C++17/CMake build, JSON history, state tracking, text/JSON/Markdown reports, tests, man page, and package metadata.

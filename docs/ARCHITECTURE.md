# Architecture

## Boundaries

The executable coordinates separate CLI, network, discovery, devices, history/state analysis, and output components. `core.hpp` is the deliberately small public model boundary; platform code lives in `network` and `discovery`.

## Linux networking

`LinuxInterfaceProvider` uses `getifaddrs(3)`, interface flags/indexes, and `/proc/net/route` (the kernel's machine-readable routing table) for address/prefix and default-gateway metadata. It does not parse `ifconfig`, `route`, or `arp` command output. IPv4 neighbours come from `/proc/net/arp`; IPv6 neighbours are requested from rtnetlink with `RTM_GETNEIGH` and `NETLINK_ROUTE`. A small `DiscoveryProvider` abstraction permits deterministic mocked providers in downstream tests.

The current discovery mode is passive and non-invasive. It reads the neighbour cache only, rate-limits no probes because it sends none, stores no traffic, and reports the fundamental completeness limitation. CIDR calculations use 32-bit host-order arithmetic with `/0` and `/32` special handling; networks over 65,536 addresses are annotated and never enumerated.

## Identity and state

A normalized globally administered MAC produces `mac:<mac>` identity. Missing MACs use interface-qualified IPv4 identity or IPv6 identity and are marked ambiguous; locally administered/randomized MACs are also marked ambiguous. Hostnames cannot displace identity. `apply_scan` updates a single history model atomically: first observation is `NEW`, subsequent observations are `ACTIVE`, missing-but-within-grace is `SEEN`, and a threshold crossing is `MISSING`, emitting one `DISAPPEARED` event. Reappearance emits `APPEARED`.

## Persistence and presentation

`HistoryStore` writes an intentionally dependency-free JSON schema using a same-directory temporary file then rename. Load uses a strict schema-focused reader; malformed input is backed up and replaced with fresh in-memory history rather than crashing. The renderer independently produces text tables, structured JSON, and Markdown tables. Output formatting contains no discovery logic.

## Vendor names and hostnames

Vendor lookup is offline and conservative: a small seed table is in code and documented alongside `data/oui.csv`; no matching OUI is `Unknown`. A future larger generated table may replace it without changing the lookup API. Reverse DNS runs only after all neighbours have been collected. It uses a short-lived isolated helper process and a 250 ms `poll(2)` deadline per unicast address; the parent kills and reaps an overdue helper, so DNS cannot block core neighbour collection or leak a child process. Failures retain `unknown`.

## Security

No external command is required. No child process, active network probe, port scan, packet capture, credentials, configuration write, or daemon exists. SIGINT/SIGTERM set an atomic flag, and watch mode uses no persistent sockets or child processes between scans.

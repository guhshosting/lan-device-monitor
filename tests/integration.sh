#!/usr/bin/env bash
set -euo pipefail
bin="$1"; build="$2"; tmp="${build}/integration-tmp"
rm -rf "$tmp"; mkdir -p "$tmp/config"; export XDG_CONFIG_HOME="$tmp/config"
"$bin" --help > "$tmp/help"; grep -q 'Usage:' "$tmp/help"
"$bin" --version > "$tmp/version"; grep -q '1.0.0' "$tmp/version"
"$bin" version > "$tmp/version-command"; grep -q '1.0.0' "$tmp/version-command"
if "$bin" scan --interface not-an-interface >"$tmp/no" 2>"$tmp/err"; then exit 1; fi
grep -q 'does not exist' "$tmp/err"
"$bin" list --format json > "$tmp/list.json"; python3 -m json.tool "$tmp/list.json" >/dev/null
"$bin" history --format markdown > "$tmp/history.md"; grep -q 'Device History' "$tmp/history.md"
"$bin" report --format json > "$tmp/report.json"; python3 -m json.tool "$tmp/report.json" >/dev/null
"$bin" scan --format markdown --output "$tmp/scan.md"; grep -q 'LAN Device Monitor' "$tmp/scan.md"
"$bin" watch --interval 1 --quiet --history-file "$tmp/watch.json" > "$tmp/watch.out" &
watch_pid=$!
sleep 2
kill -INT "$watch_pid"
wait "$watch_pid"
"$bin" list --history-file "$tmp/watch.json" --format json > "$tmp/watch-list.json"; python3 -m json.tool "$tmp/watch-list.json" >/dev/null
if unshare -Urn true 2>/dev/null; then
  mkdir -p "$tmp/namespace"
  unshare -Urn /bin/bash -c 'set -e
    ip link set lo up
    ip link add veth-a type veth peer name veth-b
    ip addr add 192.0.2.1/30 dev veth-a
    ip addr add 192.0.2.2/30 dev veth-b
    ip link set veth-a up
    ip link set veth-b up
    "$1" scan --interface veth-a --history-file "$2/history.json" --format json > "$2/scan.json"
    python3 -m json.tool "$2/scan.json" >/dev/null
    grep -q "\"network\":\"192.0.2.0/30\"" "$2/scan.json"
    if grep -Eq "\"ip\":\"ff0[0-9a-f]" "$2/scan.json"; then echo "multicast IP leaked into device list" >&2; exit 1; fi
    if grep -Eq "\"mac\":\"33:33:" "$2/scan.json"; then echo "multicast MAC leaked into device list" >&2; exit 1; fi
  ' _ "$bin" "$tmp/namespace"
fi

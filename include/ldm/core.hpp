#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace ldm {
enum class ExitCode { Ok=0, Usage=2, Network=3, History=4, Permission=5, Internal=70 };
enum class DeviceState { New, Active, Seen, Missing, Unknown };
enum class OutputFormat { Text, Json, Markdown };

std::string state_name(DeviceState value);
std::string now_utc();
std::string json_escape(const std::string& value);
std::string lower(std::string value);

struct IPv4 {
  std::uint32_t value{}; // host-order representation
  static std::optional<IPv4> parse(const std::string& text);
  std::string str() const;
};
struct IPv4Network { IPv4 address; std::uint8_t prefix{}; IPv4 network; IPv4 broadcast; std::uint64_t host_count{}; };
std::optional<IPv4Network> make_network(IPv4 address, int prefix);

struct InterfaceInfo {
  std::string name; unsigned int index{}; bool up{}; bool loopback{};
  std::optional<IPv4> ipv4; int prefix{-1}; std::optional<IPv4> gateway;
  // True when the interface is backed by real hardware (detected via the presence of
  // /sys/class/net/<name>/device). False for software-only interfaces such as Docker
  // bridges (docker0, br-*), veth pairs, tun/tap, VPN, and virtual bridges (virbr*).
  // Kept last with a default so existing positional-init call sites remain valid.
  bool is_physical{};
};
class InterfaceProvider {
 public:
  virtual ~InterfaceProvider() = default;
  virtual std::vector<InterfaceInfo> interfaces() const = 0;
};
class LinuxInterfaceProvider final : public InterfaceProvider { public: std::vector<InterfaceInfo> interfaces() const override; };
std::optional<InterfaceInfo> select_interface(const std::vector<InterfaceInfo>& values, const std::string& requested, std::string& error);

struct MacAddress {
  std::string value;
  static std::optional<MacAddress> parse(const std::string& text);
  bool locally_administered() const;
};
struct Device {
  std::string id; std::string ip; std::string mac; std::string hostname{"unknown"}; std::string vendor{"Unknown"};
  std::string interface_name; DeviceState state{DeviceState::Unknown}; bool identity_ambiguous{};
  std::string first_seen; std::string last_seen; unsigned long observations{}; unsigned long appearances{}; unsigned long disappearances{}; unsigned missed_scans{};
};
std::string device_identity(const Device& device);
std::string vendor_for_mac(const std::string& mac);
std::string reverse_hostname(const std::string& ip, unsigned timeout_ms = 250);

// IPv6 multicast groups (ff00::/8) - e.g. ff02::1 (all-nodes), ff02::2 (all-routers),
// ff02::fb (mDNS), ff02::1:ffxx:xxxx (solicited-node) - are resolved as permanent entries
// in the kernel neighbour table for link-layer multicast delivery. They are destinations,
// not individual LAN hosts, and must never be reported/counted as discovered devices.
// IPv6 multicast is always mapped to an Ethernet MAC in the 33:33:00:00:00:00/32 range
// (RFC 2464), so both checks are exposed for defense in depth and unit testing.
bool is_ipv6_multicast_address(const std::string& ip);
bool is_ipv6_multicast_mac(const std::string& mac);

struct DiscoveryResult { std::vector<Device> devices; std::vector<std::string> limitations; };
class DiscoveryProvider { public: virtual ~DiscoveryProvider()=default; virtual DiscoveryResult discover(const InterfaceInfo& iface) const=0; };
class LinuxDiscoveryProvider final : public DiscoveryProvider { public: DiscoveryResult discover(const InterfaceInfo& iface) const override; };

struct Event { std::string timestamp; std::string type; std::string device_id; std::string ip; std::string mac; };
struct HistoryData { int schema_version{1}; std::map<std::string, Device> devices; std::vector<Event> events; };
class HistoryStore {
 public:
  explicit HistoryStore(std::string path); const std::string& path() const;
  bool load(HistoryData& data, std::string& warning) const;
  bool save(const HistoryData& data, std::string& error) const;
 private: std::string path_;
};
std::string default_history_path();
std::vector<Event> apply_scan(HistoryData& history, std::vector<Device>& observed, const std::string& iface, unsigned missed_scans);

struct Options {
  std::string command; std::string interface_name; std::string history_file; std::string output_file;
  OutputFormat format{OutputFormat::Text}; unsigned interval{30}; unsigned missed_scans{3}; bool verbose{}; bool quiet{}; bool no_color{}; bool allow_large_scan{};
};
struct ParseResult { std::optional<Options> options; std::string error; bool help{}; bool version{}; };
ParseResult parse_cli(int argc, char** argv);
std::string help_text();

struct ScanView { std::string timestamp; std::optional<InterfaceInfo> iface; std::optional<IPv4Network> network; std::vector<Device> devices; std::vector<Device> known; std::vector<Event> events; std::vector<std::string> limitations; };
std::string render_scan(const ScanView&, OutputFormat, bool verbose);
std::string render_list(const HistoryData&, OutputFormat);
std::string render_history(const HistoryData&, OutputFormat);
std::string render_report(const ScanView&, const HistoryData&, OutputFormat);
bool write_output(const std::string& file, const std::string& text, std::string& error);
}

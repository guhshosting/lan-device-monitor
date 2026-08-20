#include "ldm/core.hpp"
#include <arpa/inet.h>
#include <cstring>
#include <ifaddrs.h>
#include <net/if.h>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <unistd.h>
namespace ldm {
std::optional<IPv4> IPv4::parse(const std::string& text) { in_addr a{}; if(inet_pton(AF_INET,text.c_str(),&a)!=1)return std::nullopt; return IPv4{ntohl(a.s_addr)}; }
std::string IPv4::str() const { in_addr a{}; a.s_addr=htonl(value); char b[INET_ADDRSTRLEN]{}; return inet_ntop(AF_INET,&a,b,sizeof(b)) ? std::string(b) : std::string{}; }
std::optional<IPv4Network> make_network(IPv4 a,int p) { if(p<0||p>32)return std::nullopt; std::uint32_t mask=p==0?0U:(0xffffffffU << (32-p)); std::uint32_t net=a.value&mask; std::uint32_t broad=net|~mask; std::uint64_t hosts=p==32?1ULL:(1ULL<<(32-p)); return IPv4Network{a,static_cast<std::uint8_t>(p),IPv4{net},IPv4{broad},hosts}; }
namespace {
// A real hardware NIC (Ethernet/Wi-Fi) has a /sys/class/net/<name>/device symlink pointing
// at the backing PCI/USB/platform device. Software-only interfaces created by the kernel or
// userspace daemons - Docker bridges (docker0, br-*), veth pairs, bonds, tun/tap, VPN, and
// libvirt bridges (virbr*) - have no such backing device. This is the same signal tools like
// NetworkManager use to distinguish "real" links, and it works without parsing any command
// output or hardcoding driver/name prefixes that vary across distributions.
bool is_physical_interface(const std::string& name) { return access(("/sys/class/net/" + name + "/device").c_str(), F_OK) == 0; }
int prefix_from_netmask(const sockaddr* sa) { if(!sa||sa->sa_family!=AF_INET)return -1; auto m=ntohl(reinterpret_cast<const sockaddr_in*>(sa)->sin_addr.s_addr); int p=0; bool zero=false; for(int i=31;i>=0;--i){bool one=(m&(1U<<i))!=0U;if(one&&zero)return -1;if(one)++p;else zero=true;}return p; }
std::map<std::string,IPv4> gateways() { std::map<std::string,IPv4> out; std::ifstream f("/proc/net/route"); std::string line; std::getline(f,line); while(std::getline(f,line)){std::istringstream s(line);std::string ifn,dest,gw; if(s>>ifn>>dest>>gw && dest=="00000000"){ unsigned long x=0; try{x=std::stoul(gw,nullptr,16);}catch(...){continue;} std::uint32_t v=((x&0xffU)<<24U)|((x&0xff00U)<<8U)|((x&0xff0000U)>>8U)|((x&0xff000000U)>>24U);out[ifn]=IPv4{v};}}return out;}}
std::vector<InterfaceInfo> LinuxInterfaceProvider::interfaces() const { std::vector<InterfaceInfo> out; std::map<std::string,InterfaceInfo> m; ifaddrs* all=nullptr; if(getifaddrs(&all)!=0)return out; for(ifaddrs* p=all;p;p=p->ifa_next){if(!p->ifa_name)continue;auto& x=m[p->ifa_name];x.name=p->ifa_name;x.index=if_nametoindex(p->ifa_name);x.up=(p->ifa_flags&IFF_UP)!=0;x.loopback=(p->ifa_flags&IFF_LOOPBACK)!=0;x.is_physical=is_physical_interface(x.name);if(p->ifa_addr&&p->ifa_addr->sa_family==AF_INET){auto* a=reinterpret_cast<sockaddr_in*>(p->ifa_addr);x.ipv4=IPv4{ntohl(a->sin_addr.s_addr)};x.prefix=prefix_from_netmask(p->ifa_netmask);}}freeifaddrs(all);auto g=gateways();for(auto& p:m){auto it=g.find(p.first);if(it!=g.end())p.second.gateway=it->second;out.push_back(p.second);}std::sort(out.begin(),out.end(),[](const InterfaceInfo&a,const InterfaceInfo&b){return a.name<b.name;});return out; }
std::optional<InterfaceInfo> select_interface(const std::vector<InterfaceInfo>& values, const std::string& requested, std::string& error) {
  if (!requested.empty()) {
    const auto it = std::find_if(values.begin(), values.end(), [&requested](const InterfaceInfo& x) { return x.name == requested; });
    if (it == values.end()) { error = "interface does not exist: " + requested; return std::nullopt; }
    if (!it->up) { error = "interface is down: " + requested; return std::nullopt; }
    if (it->loopback) { error = "loopback is not a LAN interface: " + requested; return std::nullopt; }
    return *it;
  }
  // Prefer a physical (hardware-backed) LAN interface when auto-selecting, so a Docker
  // bridge, veth pair, or other virtual interface that happens to sort first
  // alphabetically (e.g. "docker0" before "wlo1") is not picked over the real Wi-Fi/
  // Ethernet link a user actually wants monitored. Virtual interfaces remain fully
  // selectable via an explicit --interface flag (handled above), and are still used
  // automatically as a fallback if no physical interface is currently up with an IPv4
  // address - e.g. inside a container or VM where none exists.
  const auto physical = std::find_if(values.begin(), values.end(), [](const InterfaceInfo& x) { return x.up && !x.loopback && x.ipv4.has_value() && x.is_physical; });
  if (physical != values.end()) return *physical;
  const auto it = std::find_if(values.begin(), values.end(), [](const InterfaceInfo& x) { return x.up && !x.loopback && x.ipv4.has_value(); });
  if (it != values.end()) return *it;
  error = "no active non-loopback IPv4 interface found";
  return std::nullopt;
}
}

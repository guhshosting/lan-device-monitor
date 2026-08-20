#include "ldm/core.hpp"
#include <arpa/inet.h>
#include <csignal>
#include <fstream>
#include <linux/neighbour.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <net/if.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include <cstring>
#include <map>
#include <sstream>
namespace ldm {
bool is_ipv6_multicast_address(const std::string& ip) { in6_addr addr{}; if (inet_pton(AF_INET6, ip.c_str(), &addr) != 1) return false; return addr.s6_addr[0] == 0xffU; }
bool is_ipv6_multicast_mac(const std::string& mac) { return lower(mac).rfind("33:33:", 0) == 0; }
namespace { bool valid_neigh(unsigned short s){return (s&(NUD_PERMANENT|NUD_NOARP|NUD_REACHABLE|NUD_STALE|NUD_DELAY|NUD_PROBE))!=0U && (s&NUD_FAILED)==0U;}
std::string mac_text(const unsigned char* p, int n){std::ostringstream o;for(int i=0;i<n;++i){if(i)o<<':';const char h[]="0123456789abcdef";o<<h[(p[i]>>4)&15]<<h[p[i]&15];}return o.str();}
void add(std::map<std::string,Device>& out,const std::string& ip,const std::string& mac,const InterfaceInfo& iface){Device d;d.ip=ip;d.mac=mac;d.interface_name=iface.name;d.vendor=vendor_for_mac(mac);d.identity_ambiguous=mac.empty() || (MacAddress::parse(mac)&&MacAddress::parse(mac)->locally_administered()) || (!ip.empty()&&ip.find(':')!=std::string::npos&&mac.empty());d.id=device_identity(d);d.state=DeviceState::Unknown;out[d.id]=d;}
void ipv6_neighbours(std::map<std::string,Device>& out,const InterfaceInfo& iface,std::vector<std::string>& lim){int fd=socket(AF_NETLINK,SOCK_RAW,NETLINK_ROUTE);if(fd<0){lim.push_back("IPv6 neighbour table unavailable (netlink socket denied)");return;}sockaddr_nl local{};local.nl_family=AF_NETLINK;if(bind(fd,reinterpret_cast<sockaddr*>(&local),sizeof(local))<0){close(fd);lim.push_back("IPv6 neighbour table unavailable (netlink bind failed)");return;}struct {nlmsghdr h;ndmsg n;} req{};req.h.nlmsg_len=NLMSG_LENGTH(sizeof(ndmsg));req.h.nlmsg_type=RTM_GETNEIGH;req.h.nlmsg_flags=NLM_F_REQUEST|NLM_F_DUMP;req.h.nlmsg_seq=1;req.n.ndm_family=AF_INET6;if(send(fd,&req,req.h.nlmsg_len,0)<0){close(fd);lim.push_back("IPv6 neighbour table unavailable (netlink request failed)");return;} char buf[8192];bool done=false;while(!done){ssize_t len=recv(fd,buf,sizeof(buf),0);if(len<=0)break;for(auto* h=reinterpret_cast<nlmsghdr*>(buf);NLMSG_OK(h,static_cast<unsigned>(len));h=NLMSG_NEXT(h,len)){if(h->nlmsg_type==NLMSG_DONE){done=true;break;}if(h->nlmsg_type==NLMSG_ERROR)continue;auto* n=reinterpret_cast<ndmsg*>(NLMSG_DATA(h));if(n->ndm_ifindex!=static_cast<int>(iface.index)||!valid_neigh(n->ndm_state))continue;std::string ip,mac;int r=NLMSG_PAYLOAD(h,sizeof(*n));for(auto* a=RTM_RTA(n);RTA_OK(a,r);a=RTA_NEXT(a,r)){if(a->rta_type==NDA_DST){char x[INET6_ADDRSTRLEN]{};if(inet_ntop(AF_INET6,RTA_DATA(a),x,sizeof(x)))ip=x;}else if(a->rta_type==NDA_LLADDR)mac=mac_text(static_cast<const unsigned char*>(RTA_DATA(a)),RTA_PAYLOAD(a));}if(!ip.empty() && !is_ipv6_multicast_address(ip) && !is_ipv6_multicast_mac(mac))add(out,ip,mac,iface);}}
close(fd);}}
std::string reverse_hostname(const std::string& ip, unsigned timeout_ms) {
  sockaddr_storage storage{};
  socklen_t length = 0;
  auto* v4 = reinterpret_cast<sockaddr_in*>(&storage);
  auto* v6 = reinterpret_cast<sockaddr_in6*>(&storage);
  if (inet_pton(AF_INET, ip.c_str(), &v4->sin_addr) == 1) { v4->sin_family = AF_INET; length = sizeof(*v4); }
  else if (inet_pton(AF_INET6, ip.c_str(), &v6->sin6_addr) == 1) { v6->sin6_family = AF_INET6; length = sizeof(*v6); }
  else return "unknown";
  int fd[2]{};
  if (pipe(fd) != 0) return "unknown";
  pid_t child = fork();
  if (child == 0) {
    close(fd[0]); char host[NI_MAXHOST]{};
    if (getnameinfo(reinterpret_cast<const sockaddr*>(&storage), length, host, sizeof(host), nullptr, 0, NI_NAMEREQD) == 0) {
      const auto ignored = write(fd[1], host, std::strlen(host));
      (void)ignored;
    }
    close(fd[1]); _exit(0);
  }
  close(fd[1]);
  if (child < 0) { close(fd[0]); return "unknown"; }
  pollfd pfd{fd[0], POLLIN, 0};
  std::string result;
  if (poll(&pfd, 1, static_cast<int>(timeout_ms)) > 0 && (pfd.revents & POLLIN) != 0) {
    char buffer[NI_MAXHOST]{};
    const ssize_t read_count = read(fd[0], buffer, sizeof(buffer) - 1);
    if (read_count > 0) result.assign(buffer, static_cast<std::size_t>(read_count));
  }
  close(fd[0]);
  int status = 0;
  if (waitpid(child, &status, WNOHANG) == 0) { kill(child, SIGKILL); (void)waitpid(child, &status, 0); }
  return result.empty() ? "unknown" : result;
}
DiscoveryResult LinuxDiscoveryProvider::discover(const InterfaceInfo& iface) const {DiscoveryResult r;std::map<std::string,Device> byid;std::ifstream f("/proc/net/arp");if(!f){r.limitations.push_back("IPv4 ARP neighbour table is unavailable");}else{std::string line;std::getline(f,line);while(std::getline(f,line)){std::istringstream s(line);std::string ip,hw,fl,mac,mask,dev;if(!(s>>ip>>hw>>fl>>mac>>mask>>dev)||dev!=iface.name)continue;auto parsed=MacAddress::parse(mac);if(!parsed)continue;unsigned flags=0;try{flags=std::stoul(fl,nullptr,16);}catch(...){continue;}if((flags&2U)==0U)continue;add(byid,ip,parsed->value,iface);}}ipv6_neighbours(byid,iface,r.limitations);for(auto& pair:byid){pair.second.hostname=reverse_hostname(pair.second.ip);r.devices.push_back(pair.second);}r.limitations.push_back("Discovery reads the kernel neighbour tables only; silent, sleeping, segmented, or uncontacted devices may not appear. No active probes or port scans are sent. Reverse DNS is capped at 250 ms per unicast neighbour.");r.limitations.push_back("IPv6 multicast neighbour entries (e.g. all-nodes/all-routers/solicited-node/mDNS groups in ff00::/8, MAC 33:33:xx:xx:xx:xx) are excluded; they are group destinations, not individual hosts.");return r;}
}

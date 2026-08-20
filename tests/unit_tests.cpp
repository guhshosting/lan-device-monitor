#include "ldm/core.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <unistd.h>
using namespace ldm;
namespace {int fails=0;void check(bool b,const char* n){if(!b){++fails;std::cerr<<"FAIL: "<<n<<"\n";}}Device sample(const std::string&ip="192.168.2.10",const std::string&mac="00:50:56:aa:bb:cc"){Device d;d.ip=ip;d.mac=mac;d.interface_name="eth0";d.vendor=vendor_for_mac(mac);d.id=device_identity(d);return d;}}
int main(){auto a=IPv4::parse("192.168.10.33");check(a&&a->str()=="192.168.10.33","IPv4 parse/format");check(!IPv4::parse("999.1.1.1"),"IPv4 invalid");auto n=make_network(*a,20);check(n&&n->network.str()=="192.168.0.0"&&n->broadcast.str()=="192.168.15.255"&&n->host_count==4096,"CIDR /20");auto z=make_network(*a,0);check(z&&z->network.str()=="0.0.0.0"&&z->host_count==4294967296ULL,"CIDR /0");check(!make_network(*a,33),"CIDR invalid");
std::string e;std::vector<InterfaceInfo> ifs={{"lo",1,true,true,{},-1,{}},{"eth1",2,false,false,{},-1,{}},{"eth0",3,true,false,*IPv4::parse("10.0.0.2"),24,{}}};auto x=select_interface(ifs,"",e);check(x&&x->name=="eth0","interface auto");check(!select_interface(ifs,"missing",e)&&e.find("does not exist")!=std::string::npos,"interface invalid");check(!select_interface(ifs,"eth1",e)&&e.find("down")!=std::string::npos,"interface down");
// Regression: automatic selection must prefer a physical LAN interface over a virtual one
// even when the virtual interface sorts first alphabetically (e.g. "docker0" < "wlo1").
InterfaceInfo docker0; docker0.name="docker0"; docker0.index=4; docker0.up=true; docker0.ipv4=*IPv4::parse("172.17.0.1"); docker0.prefix=16; docker0.is_physical=false;
InterfaceInfo wlo1; wlo1.name="wlo1"; wlo1.index=5; wlo1.up=true; wlo1.ipv4=*IPv4::parse("192.168.4.10"); wlo1.prefix=22; wlo1.is_physical=true;
std::vector<InterfaceInfo> mixed={docker0, wlo1};
auto picked=select_interface(mixed,"",e); check(picked&&picked->name=="wlo1","auto-select prefers physical over virtual");
// Explicit --interface must still allow selecting a virtual interface directly.
auto forced=select_interface(mixed,"docker0",e); check(forced&&forced->name=="docker0","explicit selection still allows virtual interface");
// If no physical interface is available (e.g. inside a container/VM), auto-selection must
// still fall back to a virtual one rather than failing outright.
std::vector<InterfaceInfo> virtual_only={docker0}; auto fallback=select_interface(virtual_only,"",e); check(fallback&&fallback->name=="docker0","auto-select falls back to virtual interface when no physical one exists");
auto m=MacAddress::parse("AA:BB:CC:00:11:22");check(m&&m->value=="aa:bb:cc:00:11:22","MAC normalize");check(!MacAddress::parse("bad"),"MAC invalid");auto lm=MacAddress::parse("02:00:00:00:00:01");check(lm&&lm->locally_administered(),"randomized MAC");check(vendor_for_mac("00:50:56:00:00:01")=="VMware, Inc.","vendor lookup");check(vendor_for_mac("ff:ff:ff:ff:ff:ff")=="Unknown","vendor fallback");
auto d=sample();check(device_identity(d)=="mac:00:50:56:aa:bb:cc","MAC identity");auto i6=sample("fe80::1","");check(device_identity(i6)=="ipv6:fe80::1","IPv6 identity");check(i6.identity_ambiguous==false,"IPv6 fixture identity flag is explicit");
check(reverse_hostname("not-an-ip", 1)=="unknown","hostname invalid input");
HistoryData h;std::vector<Device> obs{d};auto events=apply_scan(h,obs,"eth0",2);check(events.size()==1&&obs[0].state==DeviceState::New,"new state");obs={sample("192.168.2.99")};events=apply_scan(h,obs,"eth0",2);check(events.empty()&&obs[0].state==DeviceState::Active&&h.devices.begin()->second.ip=="192.168.2.99","IP change state");obs.clear();events=apply_scan(h,obs,"eth0",2);check(h.devices.begin()->second.state==DeviceState::Seen,"missed grace");events=apply_scan(h,obs,"eth0",2);check(events.size()==1&&h.devices.begin()->second.state==DeviceState::Missing,"missing state");obs={sample()};events=apply_scan(h,obs,"eth0",2);check(events.size()==1&&h.devices.begin()->second.appearances==2,"reappearance");
std::string path="/tmp/ldm-unit-"+std::to_string(getpid())+"/history.json";HistoryStore hs(path);std::string err;check(hs.save(h,err),"history save");HistoryData loaded;std::string warning;check(hs.load(loaded,warning)&&loaded.devices.size()==1&&!loaded.events.empty(),"history deserialize");std::ofstream corrupt(path);corrupt<<"{broken";corrupt.close();HistoryData fresh;warning.clear();check(hs.load(fresh,warning)&&fresh.devices.empty()&&warning.find("corrupt")!=std::string::npos,"corrupt history backup");
ScanView view;view.timestamp="2026-01-01T00:00:00Z";view.iface=ifs[2];view.network=make_network(*ifs[2].ipv4,24);view.devices={sample()};view.events=h.events;view.limitations={"fixture limitation"};auto js=render_scan(view,OutputFormat::Json,true);check(js.find("\"devices\":[{")!=std::string::npos&&js.find("LAN Device Monitor")==std::string::npos,"clean JSON");check(render_scan(view,OutputFormat::Markdown,true).find("| IP Address |")!=std::string::npos,"Markdown output");check(render_list(h,OutputFormat::Text).find("Known Devices")!=std::string::npos,"list output");
// Regression: IPv6 multicast neighbour entries (all-nodes/all-routers/mDNS/solicited-node
// groups) must be recognized as non-host destinations, both by address (ff00::/8) and by the
// RFC 2464 33:33:xx:xx:xx:xx multicast MAC range, so they are never treated as discovered devices.
check(is_ipv6_multicast_address("ff02::2"),"multicast ff02::2 detected");
check(is_ipv6_multicast_address("ff02::c"),"multicast ff02::c detected");
check(is_ipv6_multicast_address("ff02::16"),"multicast ff02::16 detected");
check(is_ipv6_multicast_address("ff02::fb"),"multicast ff02::fb (mDNS) detected");
check(is_ipv6_multicast_address("ff02::1:ff00:1234"),"multicast solicited-node address detected");
check(!is_ipv6_multicast_address("fe80::a699:a8ff:fe7e:df32"),"link-local unicast is not multicast");
check(!is_ipv6_multicast_address("2001:db8::1"),"global unicast is not multicast");
check(!is_ipv6_multicast_address("not-an-ip"),"invalid address is not multicast");
check(is_ipv6_multicast_mac("33:33:00:00:00:02"),"multicast MAC detected");
check(is_ipv6_multicast_mac("33:33:ff:12:34:56"),"multicast MAC range detected");
check(!is_ipv6_multicast_mac("a4:99:a8:7e:df:32"),"ordinary unicast MAC is not multicast");
check(!is_ipv6_multicast_mac(""),"empty MAC is not multicast");
// Regression: the text-column formatter must never let two fields run together when a value
// (e.g. a full-length IPv6 address) is as long as or longer than its column budget - see the
// real-machine report of "fe80::a699:a8ff:fe7e:df32a4:99:a8:7e:df:32" with no separating space.
Device long_ip; long_ip.ip="fe80::a699:a8ff:fe7e:df32"; long_ip.mac="a4:99:a8:7e:df:32"; long_ip.hostname="unknown"; long_ip.vendor="Unknown"; long_ip.interface_name="wlo1"; long_ip.state=DeviceState::Active; long_ip.id=device_identity(long_ip);
ScanView long_view; long_view.timestamp="2026-01-01T00:00:00Z"; long_view.iface=wlo1; long_view.devices={long_ip};
auto text_out=render_scan(long_view,OutputFormat::Text,false);
check(text_out.find("df32a4:99")==std::string::npos,"IPv6 and MAC text columns are not concatenated");
auto ip_pos=text_out.find(long_ip.ip);
check(ip_pos!=std::string::npos && ip_pos+long_ip.ip.size()<text_out.size() && text_out[ip_pos+long_ip.ip.size()]==' ',"IPv6 field is always followed by a separating space");
check(text_out.find(long_ip.mac)!=std::string::npos,"MAC still fully present after the IPv6 field");
HistoryData hist_long; hist_long.events={{"2026-01-01T00:00:00Z","APPEARED",long_ip.id,long_ip.ip,long_ip.mac}};
auto history_text=render_history(hist_long,OutputFormat::Text);
check(history_text.find("df32a4:99")==std::string::npos,"history IPv6 and MAC columns are not concatenated");
// Also stress-test with a full 39-character IPv6 address that exceeds every column budget,
// to prove separation is guaranteed rather than merely wide enough for the shortened case above.
Device full_ip; full_ip.ip="2001:0db8:85a3:0000:0000:8a2e:0370:7334"; full_ip.mac="aa:bb:cc:dd:ee:ff"; full_ip.hostname="unknown"; full_ip.vendor="Unknown"; full_ip.interface_name="wlo1"; full_ip.state=DeviceState::Active; full_ip.id=device_identity(full_ip);
ScanView full_view; full_view.timestamp="2026-01-01T00:00:00Z"; full_view.iface=wlo1; full_view.devices={full_ip};
auto full_text=render_scan(full_view,OutputFormat::Text,false);
auto full_ip_pos=full_text.find(full_ip.ip);
check(full_ip_pos!=std::string::npos && full_ip_pos+full_ip.ip.size()<full_text.size() && full_text[full_ip_pos+full_ip.ip.size()]==' ',"full-length IPv6 field is still followed by a separating space");
check(full_text.find("7334aa:bb")==std::string::npos,"full-length IPv6 does not merge into the MAC column");
const char* av1[]={"ldm","scan","--format","xml"};auto p1=parse_cli(4,const_cast<char**>(av1));check(!p1.options&&!p1.error.empty(),"CLI invalid format");const char* av2[]={"ldm","watch","--interval","0"};auto p2=parse_cli(4,const_cast<char**>(av2));check(!p2.options,"CLI invalid interval");const char* av3[]={"ldm","report","--format","json"};auto p3=parse_cli(4,const_cast<char**>(av3));check(p3.options&&p3.options->format==OutputFormat::Json,"CLI valid");check(!write_output("/definitely/not/writable/out","x",err),"output error");
if(fails){std::cerr<<fails<<" test(s) failed\n";return 1;}std::cout<<"All unit tests passed\n";return 0;}

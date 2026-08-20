#include "ldm/core.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <iomanip>
#include <sstream>
namespace ldm {
std::string lower(std::string s){std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});return s;}
std::string state_name(DeviceState s){switch(s){case DeviceState::New:return "NEW";case DeviceState::Active:return "ACTIVE";case DeviceState::Seen:return "SEEN";case DeviceState::Missing:return "MISSING";case DeviceState::Unknown:return "UNKNOWN";}return "UNKNOWN";}
std::string now_utc(){auto t=std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());std::tm b{};gmtime_r(&t,&b);std::ostringstream o;o<<std::put_time(&b,"%Y-%m-%dT%H:%M:%SZ");return o.str();}
std::string json_escape(const std::string& s){std::ostringstream o;for(unsigned char c:s){switch(c){case '"':o<<"\\\"";break;case '\\':o<<"\\\\";break;case '\b':o<<"\\b";break;case '\f':o<<"\\f";break;case '\n':o<<"\\n";break;case '\r':o<<"\\r";break;case '\t':o<<"\\t";break;default:if(c<0x20){o<<"\\u"<<std::hex<<std::setw(4)<<std::setfill('0')<<static_cast<unsigned>(c)<<std::dec;}else o<<c;}}return o.str();}
std::optional<MacAddress> MacAddress::parse(const std::string& raw){if(raw.size()!=17)return std::nullopt;std::string x=lower(raw);for(int i=0;i<17;++i){if(i%3==2){if(x[i]!=':')return std::nullopt;}else if(!std::isxdigit(static_cast<unsigned char>(x[i])))return std::nullopt;}return MacAddress{x};}
bool MacAddress::locally_administered() const {auto n=std::stoi(value.substr(0,2),nullptr,16);return (n&2)!=0;}
std::string device_identity(const Device& d){auto mac=MacAddress::parse(d.mac);if(mac){return "mac:"+mac->value;}if(!d.ip.empty()&&d.ip.find(':')!=std::string::npos)return "ipv6:"+lower(d.ip);if(!d.ip.empty())return "ip:"+d.interface_name+":"+d.ip;return "unknown:"+d.interface_name;}
std::string vendor_for_mac(const std::string& mac){auto m=MacAddress::parse(mac);if(!m)return "Unknown";static const std::map<std::string,std::string> table={{"00:00:0c","Cisco Systems"},{"00:1a:2b","Apple, Inc."},{"00:1b:63","Apple, Inc."},{"00:1c:b3","Apple, Inc."},{"00:50:56","VMware, Inc."},{"52:54:00","QEMU virtual NIC"},{"00:15:5d","Microsoft Corporation"},{"b8:27:eb","Raspberry Pi Foundation"},{"dc:a6:32","Raspberry Pi Trading Ltd"}};auto it=table.find(m->value.substr(0,8));return it==table.end()?"Unknown":it->second;}
}

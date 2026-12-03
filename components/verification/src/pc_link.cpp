#include "verification/pc_link.hpp"
#include "verification/presentation.hpp"
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cctype>
#include <limits>

namespace verification::pc {
std::uint32_t crc32(const char* p,std::size_t n,std::uint32_t previous){
    auto c=~previous;while(n--){c^=static_cast<unsigned char>(*p++);for(int i=0;i<8;++i)c=(c>>1)^((0u-(c&1u))&0xedb88320u);}return ~c;
}
namespace {
const char* digits="0123456789abcdef";
int hex(char c){auto* p=std::find(digits,digits+16,c);return p==digits+16?-1:static_cast<int>(p-digits);}
bool token(const std::string& s){return !s.empty() && std::all_of(s.begin(),s.end(),[](unsigned char c){return std::isalnum(c)||c=='_'||c=='-';});}
bool number(const std::string& s,std::uint32_t& value,int base){
    if(s.empty()||s.size()>10||s.find_first_not_of(base==16?"0123456789abcdef":"0123456789")!=std::string::npos)return false;
    char* end;auto n=std::strtoull(s.c_str(),&end,base);if(*end||n>UINT32_MAX)return false;value=static_cast<std::uint32_t>(n);return true;
}
}
std::string encode(const Frame& f){
    if(!token(f.type)||f.session.size()!=32||f.session.find_first_not_of(digits)!=std::string::npos||f.payload.size()>kPayload)return {};
    std::string body="NMT1|"+f.type+"|"+f.session+"|"+std::to_string(f.sequence)+"|";
    for(unsigned char c:f.payload){body+=digits[c>>4];body+=digits[c&15];}
    char crc[10];std::snprintf(crc,sizeof(crc),"%08lx",static_cast<unsigned long>(crc32(body.data(),body.size())));
    return "@"+body+"|"+crc+"\n";
}
bool decode(const std::string& raw,Frame& f){
    auto line=raw;while(!line.empty()&&(line.back()=='\r'||line.back()=='\n'))line.pop_back();
    if(line.size()>1100||line.rfind("@NMT1|",0)!=0)return false;
    auto last=line.rfind('|');if(last==std::string::npos||line.size()-last!=9)return false;
    std::uint32_t checksum;if(!number(line.substr(last+1),checksum,16)||checksum!=crc32(line.data()+1,last-1))return false;
    std::size_t a=6;auto b=line.find('|',a);if(b==std::string::npos)return false;Frame result;result.type=line.substr(a,b-a);
    a=b+1;b=line.find('|',a);if(b==std::string::npos)return false;result.session=line.substr(a,b-a);
    a=b+1;b=line.find('|',a);if(b==std::string::npos||!number(line.substr(a,b-a),result.sequence,10))return false;
    if(!token(result.type)||result.session.size()!=32||result.session.find_first_not_of(digits)!=std::string::npos)return false;
    auto data=line.substr(b+1,last-b-1);if(data.size()%2||data.size()>2*kPayload)return false;
    for(std::size_t i=0;i<data.size();i+=2){int hi=hex(data[i]),lo=hex(data[i+1]);if(hi<0||lo<0)return false;result.payload+=static_cast<char>((hi<<4)|lo);}
    f=std::move(result);return true;
}
bool configuration(const std::string& p,Config& c){
    if(p.size()>kPayload||std::any_of(p.begin(),p.end(),[](unsigned char x){return x<32||x>126;}))return false;
    std::string fields[5];std::size_t a=0;
    for(int i=0;i<4;++i){auto b=p.find('|',a);if(b==std::string::npos)return false;fields[i]=p.substr(a,b-a);a=b+1;}fields[4]=p.substr(a);
    auto m=metadata(fields[1].c_str(),fields[2].c_str(),fields[4].c_str(),fields[3]=="1");
    if(!m.valid||!token(fields[0])||fields[0].size()>48||fields[4].size()>150)return false;
    c={fields[0],fields[4],p,m.reference,m.uncertainty};return true;
}
bool Link::hello(const Frame& f,std::uint64_t now){
    if(f.type!="HELLO"||f.sequence!=0||(f.payload!="1"&&f.payload!="CHECK1")||f.session.size()!=32||f.session.find_first_not_of(digits)!=std::string::npos)return false;
    *this=Link{};session_=f.session;next_=1;last_=now;check_only_=f.payload=="CHECK1";return true;
}
bool Link::accept(const Frame& f){if(f.session!=session_||f.sequence!=next_||next_==UINT32_MAX)return false;++next_;return true;}
bool Link::configure(const std::string& p){if(check_only_||armed_||!configuration(p,config_))return false;configured_=true;return true;}
std::string Link::proof() const {char p[9];std::snprintf(p,sizeof(p),"%08lx",static_cast<unsigned long>(crc32(config_.canonical.data(),config_.canonical.size())));return p;}
bool Link::arm(const std::string& proof_value,std::uint64_t now){if(check_only_||!configured_||proof_value!=proof())return false;armed_=true;last_=now;return true;}
bool Link::check(const std::string& challenge,std::uint64_t now){
    if(!check_only_||check_closed_||now<last_||now-last_>=kLeaseMs||challenge.size()!=32||challenge.find_first_not_of(digits)!=std::string::npos)return false;
    last_=now;checked_=true;return true;
}
CheckReply Link::check_frame(const Frame& f,std::uint64_t now){
    if(!check_only_||f.session!=session_)return CheckReply::Ignore;
    if(accept(f)){
        if(f.type=="CHECK"&&check(f.payload,now))return CheckReply::Probe;
        if(f.type=="CHECKEND"&&f.payload.empty()){end_check();return CheckReply::Closed;}
    }
    drop();return CheckReply::Rejected;
}
bool Link::ready(std::uint64_t now) const {return armed_&&now>=last_&&now-last_<kLeaseMs;}
void Link::transferred(std::size_t bytes,std::uint32_t crc){char p[64];std::snprintf(p,sizeof(p),"%lu:%08lx",static_cast<unsigned long>(bytes),static_cast<unsigned long>(crc));transfer_=p;saved_=false;}
bool Link::saved(const std::string& proof_value){if(transfer_.empty()||proof_value!=transfer_)return false;saved_=true;return true;}
const TestInfo& test_info(int n){
    static const TestInfo tests[]={
        {12,"Stimulation current","Unavailable: current calibration, rated fixture and stimulation workflow missing.",false},
        {13,"Current versus load","Unavailable: calibrated stimulation and load/scope fixtures required.",false},
        {14,"EMG amplitude accuracy","Fixture: 100 Hz / nominal 1 mVpp, bias + settling. PC reference, uncertainty, IDs and confirmation required.",true},
        {15,"Impedance accuracy","Unavailable: calibrated impedance implementation and resistor/meter fixtures required.",false},
        {16,"Rails / grounds","Rail scope/load fixture + unpowered ground-resistance checks required. Calibrated stimulation workflow unavailable.",false},
        {17,"Pulse width","Unavailable: pulse/scope fixture and approved calibrated stimulation workflow required.",false},
        {18,"TOF train timing","Unavailable: stimulation timing workflow and external analyzer required.",false},
        {19,"Current range","Host unit test (Block A). Device keypad step needs a plan revision: no current entry field.",false},
        {20,"Acquisition timing","External timing characterization and fixture required.",false},
        {21,"TOF algorithm","Host unit test (Block A): 298 Python reference vectors.",false},
        {22,"State machine","Host unit test (Block A): all 144 state x event pairs.",false},
        {23,"System measurement","End-to-end calibrated system and external instrumentation required.",false},
        {24,"Result latency","End-to-end timing instrumentation and calibrated system required.",false},
        {25,"Impedance warning","Calibrated impedance measurement and warning workflow required.",false},
        {26,"Fault / stop timing","Fault-injection fixtures and external latency measurements required.",false},
        {27,"Timing under UI load","UI-load protocol and external timing measurements required.",false},
        {28,"Watchdog / safe start","Controlled fault injection and external output monitoring required.",false},
        {29,"Endurance","Endurance protocol, fixtures and persistent evidence capture required.",false},
        {30,"Display contents","State/content inventory and plan-specific inspection harness required.",false},
        {31,"Touch / start","Human-factors fixtures/protocol and event instrumentation required.",false},
        {32,"Touch geometry","Geometry export/analyzer and physical caliper cross-check required.",false}};
    return tests[(n>=12&&n<=32)?n-12:2];
}
}

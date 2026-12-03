#pragma once
#include <cstdint>
#include <string>

namespace verification::pc {
constexpr std::size_t kPayload=480;
constexpr std::uint64_t kLeaseMs=5000;
std::uint32_t crc32(const char* data,std::size_t size,std::uint32_t previous=0);
struct Frame { std::string type,session,payload; std::uint32_t sequence=0; };
std::string encode(const Frame& frame);
bool decode(const std::string& line,Frame& frame);
struct Config { std::string run,ids,canonical; double reference=0,uncertainty=0; };
enum class CheckReply { Ignore, Probe, Closed, Rejected };
bool configuration(const std::string& payload,Config& config);
class Link {
public:
    bool hello(const Frame& frame,std::uint64_t now);
    bool accept(const Frame& frame);
    bool configure(const std::string& payload);
    bool arm(const std::string& proof,std::uint64_t now);
    bool ready(std::uint64_t now) const;
    bool can_run(std::uint64_t now) const { return ready(now) && !consumed_; }
    void ping(std::uint64_t now) { if(armed_&&(now<last_||now-last_>=kLeaseMs)){armed_=false;return;}last_=now; }
    void drop() { armed_=false;checked_=false;check_closed_=true; }
    bool check_only() const { return check_only_; }
    bool connected(std::uint64_t now) const { return check_only_&&checked_&&now>=last_&&now-last_<kLeaseMs; }
    bool check(const std::string& challenge,std::uint64_t now);
    CheckReply check_frame(const Frame& frame,std::uint64_t now);
    void end_check() { checked_=false;check_closed_=true; }
    void consume() { consumed_=true; }
    void transferred(std::size_t bytes,std::uint32_t crc);
    bool saved(const std::string& proof);
    bool host_saved() const { return saved_; }
    std::string proof() const;
    const Config& config() const { return config_; }
    const std::string& session() const { return session_; }
private:
    std::string session_,transfer_;
    Config config_;
    std::uint32_t next_=0;
    std::uint64_t last_=0;
    bool configured_=false,armed_=false,consumed_=false,saved_=false;
    bool check_only_=false,checked_=false,check_closed_=false;
};
struct TestInfo { int number; const char* name; const char* readiness; bool implemented; };
const TestInfo& test_info(int number);
}

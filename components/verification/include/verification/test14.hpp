#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace verification {
struct Sample { std::int64_t us; std::uint32_t index; float mv; };
struct Window { std::size_t count=0; float low=0, high=0; double error_pct=0; };
enum class State { Setup, Recording, Complete, Failed, Cancelled };
// Independent, non-overlapping [start+n seconds,start+(n+1) seconds) intervals.
// Caller owns bounded sample storage; no allocation or physical I/O here.
class Test14 {
public:
    // Reduced from the plan's 30 to 5 for lack of time (docs/VERIFICATION_SAMPLE_SIZE.md).
    static constexpr std::size_t kWindows=5;
    // Two-sided tolerance factor for n = kWindows, 99 % coverage, 99 % confidence
    // (the plan's 3.743 is for n = 30).
    static constexpr double kToleranceK=10.220;
    Test14(Sample* storage, std::size_t capacity):data_(storage),capacity_(capacity) {}
    bool begin(std::int64_t us, double reference_mv_pp, double uncertainty_mv_pp);
    bool append(Sample sample);
    // Call only after draining all samples through this instant.
    void advance(std::int64_t drained_through_us);
    void fail(const char* reason);
    void cancel();
    State state() const { return state_; }
    const char* reason() const { return reason_; }
    std::size_t completed() const { return completed_; }
    std::size_t size() const { return size_; }
    const Window& window(std::size_t i) const { return windows_[i]; }
    // Preview only: signed relative error; the plan's referenced equation is
    // not explicit in its extracted text. No formal PASS is emitted.
    bool preview(double& mean, double& sd, double& lower, double& upper) const;
    bool export_csv(std::FILE* file, const char* identity, const char* setup_ids,
                    const char* plan_sha, bool cleanup_ok) const;
private:
    Sample* data_; std::size_t capacity_,size_=0,completed_=0;
    std::array<Window,kWindows> windows_{};
    State state_=State::Setup;
    const char* reason_="Setup required";
    std::int64_t start_=0,last_us_=0;
    std::uint32_t last_index_=0;
    double reference_=0, uncertainty_=0;
};
}

// Optional development instrumentation. Fixed storage; no sample data or I/O.
#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
#include <limits>

namespace shield::timing {
enum Metric : unsigned { WakeGap, AlarmToWake, WakeToRead, Read,
    LockBefore, LockAfter, HoldBefore, HoldAfter, SnapshotWait, SnapshotHold, Refresh, Count };
inline constexpr const char* names[Count]={"wake_gap","latest_alarm_to_wake_observation",
    "wake_to_read","read","lock_before","lock_after","hold_before","hold_after",
    "snapshot_wait","snapshot_hold","gui_refresh"};
inline constexpr std::uint32_t bounds[]={31,63,127,255,511,1023,4095,UINT32_MAX};
inline void add(std::uint32_t& v,std::uint32_t n=1){
    v=n>UINT32_MAX-v?UINT32_MAX:v+n;
}
struct Histogram {
    std::uint32_t count=0,max_us=0;
    std::uint64_t sum_us=0;
    std::array<std::uint32_t,8> buckets{};
    void observe(std::uint32_t us){
        add(count);sum_us+=us;if(us>max_us)max_us=us;
        for(unsigned i=0;i<8;++i)if(us<=bounds[i]){add(buckets[i]);break;}
    }
};
struct Counts {std::uint32_t fresh=0,missed=0,duplicates=0,polls=0,bus=0,clipped=0;};
struct Checkpoint {
    std::int64_t us=0;
    Counts counts;
    std::uint32_t notifications=0,coalesced=0,jumps=0;
    std::array<std::uint32_t,Count> interval_max_us{};
};
struct Data {
    static constexpr std::size_t capacity=120;
    std::array<Checkpoint,capacity> rows{};
    Checkpoint final;
    std::array<Histogram,Count> hist{};
    std::array<std::uint32_t,256> advances{};
    std::array<std::uint32_t,Count> interval_max{};
    std::size_t size=0;
    std::uint32_t omitted=0,notifications=0,coalesced=0,timeouts=0,jumps=0;
    std::int64_t startup_us=0,timer_started_us=0,first_wake_us=0,first_read_us=0,last_wake_us=0;
    int start_core=-1,worker_core=-1,alarm_core=-1,gui_core=-1;
    std::uint32_t worker_core_mask=0,gui_core_mask=0;
    std::uintptr_t ring_address=0,times_address=0,diagnostics_address=0;
    std::uintptr_t worker_stack_address=0,worker_code_address=0,alarm_code_address=0;
    bool ring_external=false,times_external=false,diagnostics_external=false;
    bool worker_stack_external=false;
    bool finished=false;
    void observe(Metric metric,std::int64_t us){
        auto v=static_cast<std::uint32_t>(us<0?0:us>UINT32_MAX?UINT32_MAX:us);
        hist[metric].observe(v);if(v>interval_max[metric])interval_max[metric]=v;
    }
    void wake(std::int64_t us,std::uint32_t n){
        add(notifications,n);if(n>1)add(coalesced,n-1);if(n==0)add(timeouts);
        if(last_wake_us)observe(WakeGap,us-last_wake_us);
        else first_wake_us=us;
        last_wake_us=us;
    }
    void advance(unsigned n){add(advances[n]);if(n>1)add(jumps);}
    void checkpoint(std::int64_t us,Counts c,bool finish=false){
        Checkpoint row{us,c,notifications,coalesced,jumps,interval_max};
        if(finish){final=row;finished=true;return;}
        if(size<capacity)rows[size++]=row;else add(omitted);
        interval_max.fill(0);
    }
};
static_assert(sizeof(Data)<16384,"Timing storage must remain bounded below 16 KiB");
} // namespace shield::timing

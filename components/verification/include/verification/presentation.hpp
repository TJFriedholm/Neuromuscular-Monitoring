#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace verification {
struct Metadata { double reference=0,uncertainty=0; bool valid=false;
    bool reference_valid=false,uncertainty_valid=false,ids_valid=false; };
Metadata metadata(const char* reference,const char* uncertainty,const char* ids,bool confirmed);
enum class SignalState { Missing, Starting, Live, Invalid, StaleOrFault, Stopped };
struct Signal {
    static constexpr std::size_t kPoints=512;
    static constexpr std::int32_t kGap=std::numeric_limits<std::int32_t>::max();
    std::array<std::int32_t,kPoints> uv{};
    SignalState state=SignalState::Missing;
    float rate=0;
    std::int32_t range_uv=250;
    std::size_t samples=0,invalid=0;
};
Signal present_signal(bool requested,bool healthy,bool fault,float measured_rate,
                      const float* mv,std::size_t n);
struct Controls { bool record,preview,export_csv,discard; bool stop=true; };
Controls controls(bool setup,bool metadata_valid,bool busy,bool clean,bool exporting);
}

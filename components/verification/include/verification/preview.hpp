#pragma once
#include "verification/pc_link.hpp"
namespace verification {
// Called under the application mutex, before reserving its sole worker.
inline bool preview_permitted(bool busy,bool exporting,bool clean,bool check_only){
    return !busy&&!exporting&&clean&&!check_only;
}
// Caller holds the application mutex and reserves busy before unlocking.
// A check-only latch is never cleared by a local Preview action.
inline bool reserve_preview(pc::Link& logger,bool busy,bool exporting,bool clean){
    if(!preview_permitted(busy,exporting,clean,logger.check_only()))return false;
    logger=pc::Link{};return true;
}
enum class PreviewEnd { Stopped, CancelledBeforeStart, StartFailed, AcquisitionFault };
struct PreviewOutcome { PreviewEnd reason; bool clean; };
// Runs only for an explicitly queued Preview job. Backend is the existing
// ADC/ShieldEmg worker adapter; no recorder/metadata/export interface exists.
template<class Backend> PreviewOutcome run_preview(Backend& backend){
    auto reason=PreviewEnd::CancelledBeforeStart;
    if(backend.allowed()){
        if(backend.start()){
            reason=PreviewEnd::Stopped;
            while(!backend.cancelled()){
                if(!backend.healthy()){reason=PreviewEnd::AcquisitionFault;break;}
                backend.pause();
            }
        }else reason=backend.cancelled()?PreviewEnd::CancelledBeforeStart:PreviewEnd::StartFailed;
    }
    return {reason,backend.stop()};
}
}

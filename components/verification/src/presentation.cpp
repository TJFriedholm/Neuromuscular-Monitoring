#include "verification/presentation.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace verification {
Metadata metadata(const char* ref,const char* unc,const char* ids,bool confirmed){
    Metadata result{};
    if(!ref || !unc || !ids)return result;
    char *a=nullptr,*b=nullptr;
    result.reference=std::strtod(ref,&a);result.uncertainty=std::strtod(unc,&b);
    result.reference_valid=a!=ref && *a==0 && std::isfinite(result.reference) && result.reference>0;
    result.uncertainty_valid=b!=unc && *b==0 && std::isfinite(result.uncertainty) && result.uncertainty>=0;
    result.ids_valid=std::strlen(ids)>=3 && std::strspn(ids," \t\r\n")!=std::strlen(ids);
    result.valid=confirmed && result.reference_valid && result.uncertainty_valid && result.ids_valid;
    return result;
}
Controls controls(bool setup,bool valid,bool busy,bool clean,bool exporting){
    const bool idle=!busy && !exporting;
    return {setup && valid && idle && clean,setup && idle && clean,
            !setup && idle && clean,!setup && idle};
}
Signal present_signal(bool requested,bool healthy,bool fault,float rate,const float* mv,std::size_t n){
    Signal result;result.uv.fill(Signal::kGap);
    if(fault){result.state=SignalState::StaleOrFault;return result;}
    // A STOP request hides the trace immediately, even before worker cleanup.
    if(!requested){result.state=SignalState::Stopped;return result;}
    if(!healthy){result.state=requested?SignalState::Starting:SignalState::Stopped;return result;}
    n=std::min(n,Signal::kPoints);
    if(!mv || !n)return result;
    result.samples=n;result.state=SignalState::Live;
    if(std::isfinite(rate) && rate>0)result.rate=rate;
    double peak=0;
    for(std::size_t i=0;i<n;++i){double uv=static_cast<double>(mv[i])*1000;
        if(!std::isfinite(uv) || std::fabs(uv)>1000000000){++result.invalid;continue;}
        result.uv[Signal::kPoints-n+i]=static_cast<std::int32_t>(std::lround(uv));peak=std::max(peak,std::fabs(uv));}
    result.range_uv=static_cast<std::int32_t>(std::max(250.0,std::ceil(peak/250)*250));
    if(result.invalid)result.state=SignalState::Invalid;
    return result;
}
}

#include "verification/test14.hpp"
#include <algorithm>
#include <cmath>

namespace verification {
bool Test14::begin(std::int64_t us,double reference,double uncertainty) {
    if(state_==State::Recording || !data_ || capacity_==0 || us<0 ||
       !std::isfinite(reference) || reference<=0 || !std::isfinite(uncertainty) || uncertainty<0) return false;
    size_=completed_=0; windows_={}; start_=last_us_=us; reference_=reference;uncertainty_=uncertainty;
    state_=State::Recording;reason_="Recording";return true;
}
void Test14::fail(const char* reason) { state_=State::Failed;reason_=reason; }
void Test14::cancel() {if(state_==State::Recording){state_=State::Cancelled;reason_="Operator stopped";}}
void Test14::advance(std::int64_t us) {
    if(state_!=State::Recording)return;
    while(completed_<kWindows && us>=start_+static_cast<std::int64_t>(completed_+1)*1000000) {
        auto& w=windows_[completed_];
        if(w.count<2){fail("Insufficient samples in one-second window");return;}
        w.error_pct=100.0*((w.high-w.low)-reference_)/reference_;
        ++completed_;
    }
    if(completed_==kWindows){state_=State::Complete;reason_="5 windows recorded; export and review required";}
}
bool Test14::append(Sample s) {
    if(state_!=State::Recording)return false;
    if(s.us<start_ || s.us<last_us_){fail("Non-monotonic sample timestamp");return false;}
    if(size_ && s.index!=last_index_+1){fail("Sample sequence gap or overwrite");return false;}
    // Advance before inserting a boundary sample so it belongs to the next
    // window. An endpoint sample at exactly kWindows seconds is not part of the dataset.
    advance(s.us);
    if(state_!=State::Recording)return state_==State::Complete;
    if(size_==capacity_){fail("Raw sample storage full");return false;}
    data_[size_++]=s;last_index_=s.index;last_us_=s.us;
    if(!std::isfinite(s.mv)){fail("Invalid, clipped or missed sample");return false;}
    auto& w=windows_[completed_];
    if(w.count++==0){w.low=w.high=s.mv;}else{w.low=std::min(w.low,s.mv);w.high=std::max(w.high,s.mv);}
    return true;
}
bool Test14::preview(double& mean,double& sd,double& lower,double& upper) const {
    if(state_!=State::Complete)return false;
    mean=0;for(auto& w:windows_)mean+=w.error_pct;mean/=kWindows;
    double sum=0;for(auto& w:windows_)sum+=(w.error_pct-mean)*(w.error_pct-mean);
    sd=std::sqrt(sum/(kWindows-1));lower=mean-kToleranceK*sd;upper=mean+kToleranceK*sd;return true;
}
namespace {
void quoted(std::FILE* f,const char* s) {
    std::fputc('"',f);
    for(;*s;++s){if(*s=='"')std::fputc('"',f);std::fputc(*s=='\n'||*s=='\r'?' ':*s,f);}
    std::fputc('"',f);
}
}
bool Test14::export_csv(std::FILE* f,const char* identity,const char* ids,const char* plan,bool cleanup) const {
    if(state_==State::Recording || state_==State::Setup || !f)return false;
    std::fprintf(f,"NMT_TEST14_BEGIN\nmeta,schema,1\nmeta,firmware,");quoted(f,identity);
    std::fprintf(f,"\nmeta,setup_ids,");quoted(f,ids);
    std::fprintf(f,"\nmeta,plan_sha256,%s\nmeta,gain,47.5\nmeta,reference_mv_pp,%.9g\nmeta,uncertainty_mv_pp,%.9g\n",plan,reference_,uncertainty_);
    std::fprintf(f,"meta,session_start_us,%lld\nmeta,raw_sample_count,%u\nmeta,windows,%u\n",static_cast<long long>(start_),static_cast<unsigned>(size_),static_cast<unsigned>(kWindows));
    std::fprintf(f,"meta,source_hz,100\nmeta,filters,analog_HP_10.6Hz_LP_408Hz_no_added_digital_filter\nmeta,timestamps,host_MCU_RDATA_read_time_us_not_DRDY\nmeta,state,%d\nmeta,cleanup_ok,%d\nmeta,reason,",static_cast<int>(state_),cleanup?1:0);quoted(f,reason_);
    std::fprintf(f,"\nmeta,formal_verification,NOT_ASSESSED\nsample_header,index,read_time_us,input_mv\n");
    for(std::size_t i=0;i<size_;++i)std::fprintf(f,"sample,%lu,%lld,%.9g\n",static_cast<unsigned long>(data_[i].index),static_cast<long long>(data_[i].us),static_cast<double>(data_[i].mv));
    std::fprintf(f,"window_header,number,start_us,end_us,samples,rate_sps,p2p_mv,signed_relative_error_pct_preview\n");
    for(std::size_t i=0;i<completed_;++i){auto& w=windows_[i];auto a=start_+static_cast<std::int64_t>(i)*1000000;
        std::fprintf(f,"window,%u,%lld,%lld,%u,%u,%.9g,%.9g\n",static_cast<unsigned>(i+1),static_cast<long long>(a),static_cast<long long>(a+1000000),static_cast<unsigned>(w.count),static_cast<unsigned>(w.count),static_cast<double>(w.high-w.low),w.error_pct);}
    double mean,sd,lo,hi;
    if(preview(mean,sd,lo,hi))std::fprintf(f,"preview,mean_error_pct,%.9g,sd,%.9g,lower,%.9g,upper,%.9g\n",mean,sd,lo,hi);
    std::fprintf(f,"NMT_TEST14_END\n");return std::fflush(f)==0 && !std::ferror(f);
}
}

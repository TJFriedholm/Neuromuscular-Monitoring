#include "unity.h"
#include "verification/preview.hpp"
#include "verification/pc_link.hpp"
#include "verification/presentation.hpp"
#include "verification/test14.hpp"
#include <limits>
using namespace verification;
void setUp(){} void tearDown(){}
namespace {
struct Backend {
    bool permit=true,stop_requested=false,start_ok=true,cleanup_ok=true,healthy_now=true;
    int starts=0,stops=0,ticks=0,stop_after=3,fault_after=-1;
    bool allowed(){return permit&&!stop_requested;}
    bool start(){++starts;return start_ok;}
    bool cancelled(){return stop_requested;}
    bool healthy(){return healthy_now;}
    void pause(){++ticks;if(ticks==fault_after)healthy_now=false;if(ticks==stop_after)stop_requested=true;}
    bool stop(){++stops;return cleanup_ok;}
};
void test_preview_needs_no_metadata_logger_or_dataset(){
    pc::Link link;Sample data[2]{{123,5,.123f},{456,6,.456f}};Test14 retained(data,2);
    TEST_ASSERT_FALSE(link.can_run(0));TEST_ASSERT_FALSE(metadata("","","",false).valid);
    TEST_ASSERT_TRUE(preview_permitted(false,false,true,link.check_only()));
    Backend backend;TEST_ASSERT_EQUAL(0,backend.starts); // boot is idle until explicit job dispatch
    auto result=run_preview(backend);
    TEST_ASSERT_EQUAL(static_cast<int>(PreviewEnd::Stopped),static_cast<int>(result.reason));
    TEST_ASSERT_TRUE(result.clean);TEST_ASSERT_EQUAL(1,backend.starts);TEST_ASSERT_EQUAL(1,backend.stops);
    TEST_ASSERT_EQUAL(static_cast<int>(State::Setup),static_cast<int>(retained.state()));TEST_ASSERT_EQUAL(0,retained.size());
    TEST_ASSERT_FLOAT_WITHIN(.00001,.123f,data[0].mv);TEST_ASSERT_FALSE(link.ready(0));
}
void test_preview_excludes_record_export_cleanup_and_check_session(){
    TEST_ASSERT_FALSE(preview_permitted(true,false,true,false)); // record/preview/queued cleanup owns worker
    TEST_ASSERT_FALSE(preview_permitted(false,true,true,false));
    TEST_ASSERT_FALSE(preview_permitted(false,false,false,false));
    pc::Link link;link.hello({"HELLO",std::string(32,'a'),"CHECK1",0},0);
    TEST_ASSERT_FALSE(preview_permitted(false,false,true,link.check_only()));
    link.end_check();TEST_ASSERT_FALSE(preview_permitted(false,false,true,link.check_only()));
    link.drop();TEST_ASSERT_FALSE(preview_permitted(false,false,true,link.check_only()));
}
void test_cancelled_queued_job_does_not_start(){
    Backend backend;backend.stop_requested=true;auto result=run_preview(backend);
    TEST_ASSERT_EQUAL(0,backend.starts);TEST_ASSERT_EQUAL(1,backend.stops);
    TEST_ASSERT_EQUAL(static_cast<int>(PreviewEnd::CancelledBeforeStart),static_cast<int>(result.reason));
}
void test_start_failure_still_cleans_up(){
    Backend backend;backend.start_ok=false;auto result=run_preview(backend);
    TEST_ASSERT_EQUAL(static_cast<int>(PreviewEnd::StartFailed),static_cast<int>(result.reason));
    TEST_ASSERT_EQUAL(1,backend.stops);TEST_ASSERT_TRUE(result.clean);
}
void test_stale_fault_stops_without_publishing_old_data(){
    Backend backend;backend.stop_after=20;backend.fault_after=2;auto result=run_preview(backend);
    TEST_ASSERT_EQUAL(static_cast<int>(PreviewEnd::AcquisitionFault),static_cast<int>(result.reason));TEST_ASSERT_EQUAL(2,backend.ticks);TEST_ASSERT_EQUAL(1,backend.stops);
    float old_samples[]={1,2};auto view=present_signal(false,false,true,2000,old_samples,2);
    TEST_ASSERT_EQUAL(static_cast<int>(SignalState::StaleOrFault),static_cast<int>(view.state));TEST_ASSERT_EQUAL(0,view.samples);TEST_ASSERT_EQUAL_FLOAT(0,view.rate);
}
void test_cleanup_failure_blocks_new_owners_until_successful_retry(){
    Backend backend;backend.cleanup_ok=false;auto result=run_preview(backend);
    TEST_ASSERT_FALSE(result.clean);TEST_ASSERT_FALSE(preview_permitted(false,false,result.clean,false));
    backend.cleanup_ok=true;bool clean=backend.stop();TEST_ASSERT_TRUE(preview_permitted(false,false,clean,false));
    TEST_ASSERT_EQUAL(2,backend.stops);
}
void test_invalid_preview_samples_remain_gaps_and_stop_hides_rate(){
    float samples[]={.1f,std::numeric_limits<float>::quiet_NaN(),.2f};
    auto live=present_signal(true,true,false,1950,samples,3);
    TEST_ASSERT_EQUAL(static_cast<int>(SignalState::Invalid),static_cast<int>(live.state));TEST_ASSERT_EQUAL(1,live.invalid);TEST_ASSERT_EQUAL(Signal::kGap,live.uv[510]);
    auto stopped=present_signal(false,true,false,1950,samples,3);TEST_ASSERT_EQUAL_FLOAT(0,stopped.rate);TEST_ASSERT_EQUAL(0,stopped.samples);
}
void test_reservation_drops_ordinary_readiness_but_cannot_clear_check_latch(){
    pc::Link link;const std::string nonce(32,'b');link.hello({"HELLO",nonce,"1",0},100);
    TEST_ASSERT_TRUE(link.configure("unit_run|1|.01|1|UNIT_FIXTURE"));TEST_ASSERT_TRUE(link.arm(link.proof(),100));
    TEST_ASSERT_FALSE(reserve_preview(link,true,false,true));TEST_ASSERT_TRUE(link.can_run(100));
    TEST_ASSERT_FALSE(reserve_preview(link,false,true,true));TEST_ASSERT_TRUE(link.can_run(100));
    TEST_ASSERT_FALSE(reserve_preview(link,false,false,false));TEST_ASSERT_TRUE(link.can_run(100));
    TEST_ASSERT_TRUE(reserve_preview(link,false,false,true));TEST_ASSERT_FALSE(link.ready(100));TEST_ASSERT_TRUE(link.session().empty());TEST_ASSERT_TRUE(link.config().canonical.empty());
    TEST_ASSERT_FALSE(link.arm(link.proof(),100));
    link.hello({"HELLO",nonce,"CHECK1",0},200);link.end_check();
    TEST_ASSERT_FALSE(reserve_preview(link,false,false,true));TEST_ASSERT_TRUE(link.check_only());TEST_ASSERT_TRUE(link.session()==nonce);
}
}
int main(){UNITY_BEGIN();RUN_TEST(test_preview_needs_no_metadata_logger_or_dataset);RUN_TEST(test_preview_excludes_record_export_cleanup_and_check_session);RUN_TEST(test_cancelled_queued_job_does_not_start);RUN_TEST(test_start_failure_still_cleans_up);RUN_TEST(test_stale_fault_stops_without_publishing_old_data);RUN_TEST(test_cleanup_failure_blocks_new_owners_until_successful_retry);RUN_TEST(test_invalid_preview_samples_remain_gaps_and_stop_hides_rate);RUN_TEST(test_reservation_drops_ordinary_readiness_but_cannot_clear_check_latch);return UNITY_END();}

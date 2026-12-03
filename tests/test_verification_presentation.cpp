#include "unity.h"
#include "verification/presentation.hpp"
#include <cmath>
#include <limits>
using namespace verification;
void setUp(){}void tearDown(){}
static void test_required_metadata_is_never_optional(){
    TEST_ASSERT_TRUE(metadata("1.001","0.01","meter-42",true).valid);
    for(auto ref:{"","0","-1","nan","inf","1oops"})TEST_ASSERT_FALSE(metadata(ref,"0.01","meter-42",true).valid);
    for(auto unc:{"","-1","nan","inf",".01bad"})TEST_ASSERT_FALSE(metadata("1",unc,"meter-42",true).valid);
    TEST_ASSERT_FALSE(metadata("1","0.01","",true).valid);TEST_ASSERT_FALSE(metadata("1","0.01","   ",true).valid);
    TEST_ASSERT_FALSE(metadata("1","0.01","meter-42",false).valid);
}
static void test_stop_available_and_actions_obey_ownership(){
    for(bool setup:{false,true})for(bool valid:{false,true})for(bool busy:{false,true})for(bool clean:{false,true})for(bool exporting:{false,true}){
        auto c=controls(setup,valid,busy,clean,exporting);TEST_ASSERT_TRUE(c.stop);
        if(busy || exporting || !clean)TEST_ASSERT_FALSE(c.record);
        if(exporting || busy || !clean || setup)TEST_ASSERT_FALSE(c.export_csv);
        if(!valid || !setup)TEST_ASSERT_FALSE(c.record);
    }
    TEST_ASSERT_TRUE(controls(true,true,false,true,false).record);
    TEST_ASSERT_TRUE(controls(true,false,false,true,false).preview);
    TEST_ASSERT_TRUE(controls(false,false,false,true,false).export_csv);
}
static void test_real_units_and_no_interpolated_invalid_samples(){
    const float values[]={-.125f,std::numeric_limits<float>::quiet_NaN(),.375f};
    auto s=present_signal(true,true,false,1952,values,3);
    TEST_ASSERT_EQUAL(static_cast<int>(SignalState::Invalid),static_cast<int>(s.state));
    TEST_ASSERT_EQUAL(-125,s.uv[509]);TEST_ASSERT_EQUAL(Signal::kGap,s.uv[510]);TEST_ASSERT_EQUAL(375,s.uv[511]);
    TEST_ASSERT_EQUAL(1,s.invalid);TEST_ASSERT_EQUAL(500,s.range_uv);TEST_ASSERT_EQUAL(1952,s.rate);
    TEST_ASSERT_EQUAL(Signal::kGap,s.uv[0]);
}
static void test_stale_stopped_or_missing_cannot_display_old_trace_or_rate(){
    const float old[]={1,2,3};
    for(auto s:{present_signal(true,false,true,1952,old,3),present_signal(false,false,false,1952,old,3),present_signal(false,true,false,1952,old,3),present_signal(true,true,false,1952,nullptr,0)}){
        TEST_ASSERT_EQUAL(0,s.rate);for(auto point:s.uv)TEST_ASSERT_EQUAL(Signal::kGap,point);
    }
    auto starting=present_signal(true,false,false,1952,old,3);TEST_ASSERT_EQUAL(static_cast<int>(SignalState::Starting),static_cast<int>(starting.state));
}
static void test_rate_pending_autoscale_and_nonfinite_values(){
    const float values[]={2.75f,-3.1f};auto s=present_signal(true,true,false,0,values,2);
    TEST_ASSERT_EQUAL(3250,s.range_uv);TEST_ASSERT_EQUAL(0,s.rate);TEST_ASSERT_EQUAL(2750,s.uv[510]);
    const float invalid[]={std::numeric_limits<float>::infinity(),1e37f};s=present_signal(true,true,false,2000,invalid,2);
    TEST_ASSERT_EQUAL(2,s.invalid);for(auto point:s.uv)TEST_ASSERT_EQUAL(Signal::kGap,point);
}
int main(){UNITY_BEGIN();RUN_TEST(test_required_metadata_is_never_optional);RUN_TEST(test_stop_available_and_actions_obey_ownership);
    RUN_TEST(test_real_units_and_no_interpolated_invalid_samples);RUN_TEST(test_stale_stopped_or_missing_cannot_display_old_trace_or_rate);
    RUN_TEST(test_rate_pending_autoscale_and_nonfinite_values);return UNITY_END();}

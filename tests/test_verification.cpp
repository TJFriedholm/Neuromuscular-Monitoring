#include "unity.h"
#include "verification/test14.hpp"
#include <cmath>
#include <limits>
#include <string>
using namespace verification;
void setUp(){} void tearDown(){}
static void test_five_disjoint_windows_and_preview() {
    static_assert(Test14::kWindows==5,"reduced sample size, docs/VERIFICATION_SAMPLE_SIZE.md");
    Sample data[128];Test14 t(data,128);TEST_ASSERT_TRUE(t.begin(100,1,.01));
    for(unsigned i=0;i<5;++i){TEST_ASSERT_TRUE(t.append({100+i*1000000LL,2*i,-.5f}));
        TEST_ASSERT_TRUE(t.append({101+i*1000000LL,2*i+1,.5f}));}
    t.advance(5000100);TEST_ASSERT_EQUAL(static_cast<int>(State::Complete),static_cast<int>(t.state()));
    TEST_ASSERT_EQUAL(5,t.completed());TEST_ASSERT_EQUAL(10,t.size());
    for(unsigned i=0;i<5;++i)TEST_ASSERT_EQUAL(2,t.window(i).count);
    double m,s,l,h;TEST_ASSERT_TRUE(t.preview(m,s,l,h));TEST_ASSERT_EQUAL(0,m);TEST_ASSERT_EQUAL(0,s);
}
static void test_missing_clipped_stale_and_overflow_never_complete() {
    for(int mode=0;mode<4;++mode){Sample data[8];Test14 t(data,mode==3?1:8);t.begin(0,1,.1);
        t.append({1,0,0});
        if(mode==0)t.append({2,1,std::numeric_limits<float>::quiet_NaN()});
        if(mode==1)t.append({2,3,1});
        if(mode==2)t.fail("stale acquisition");
        if(mode==3)t.append({2,1,1});
        TEST_ASSERT_EQUAL(static_cast<int>(State::Failed),static_cast<int>(t.state()));
        double a,b,c,d;TEST_ASSERT_FALSE(t.preview(a,b,c,d));}
}
static void test_boundary_belongs_to_next_window_and_empty_fails() {
    Sample data[8];Test14 t(data,8);t.begin(0,1,0);t.append({0,0,-.5f});t.append({999999,1,.5f});
    t.append({1000000,2,2});TEST_ASSERT_EQUAL(1,t.completed());TEST_ASSERT_EQUAL(2,t.window(0).count);
    TEST_ASSERT_EQUAL(1,t.window(1).count);t.advance(2000000);
    TEST_ASSERT_EQUAL(static_cast<int>(State::Failed),static_cast<int>(t.state()));
}
static void test_cancel_bad_setup_and_monotonicity() {
    Sample data[8];Test14 t(data,8);TEST_ASSERT_FALSE(t.begin(0,0,.1));TEST_ASSERT_FALSE(t.begin(0,1,-1));
    TEST_ASSERT_TRUE(t.begin(0,1,.1));TEST_ASSERT_FALSE(t.begin(0,1,.1));t.cancel();
    TEST_ASSERT_EQUAL(static_cast<int>(State::Cancelled),static_cast<int>(t.state()));
    TEST_ASSERT_TRUE(t.begin(10,1,.1));TEST_ASSERT_FALSE(t.append({9,0,1}));
}
static void test_export_retains_failed_data_and_quotes_metadata() {
    Sample data[8];Test14 t(data,8);t.begin(0,1,.01);t.append({1,0,.5f});t.cancel();
    auto* f=std::tmpfile();TEST_ASSERT_NOT_NULL(f);
    TEST_ASSERT_TRUE(t.export_csv(f,"elf","meter,\"one\"","plan",true));
    std::rewind(f);std::string all;char buf[256];while(std::fgets(buf,sizeof(buf),f))all+=buf;std::fclose(f);
    TEST_ASSERT_TRUE(all.find("NOT_ASSESSED")!=std::string::npos);
    TEST_ASSERT_TRUE(all.find("\"meter,\"\"one\"\"\"")!=std::string::npos);
    TEST_ASSERT_TRUE(all.find("sample,0,1,0.5")!=std::string::npos);
    TEST_ASSERT_TRUE(all.find("meta,session_start_us,0")!=std::string::npos);
    TEST_ASSERT_TRUE(all.find("meta,raw_sample_count,1")!=std::string::npos);
    TEST_ASSERT_TRUE(all.find("NMT_TEST14_END")!=std::string::npos);
}
static void test_preview_uses_sample_sd_and_does_not_assert_formal_pass() {
    Sample data[128];Test14 t(data,128);t.begin(0,1,.01);
    for(unsigned i=0;i<5;++i){float amplitude=1.0f+(static_cast<float>(i)-2.0f)/100;
        t.append({i*1000000LL,2*i,0});t.append({i*1000000LL+1,2*i+1,amplitude});}
    t.advance(5000000);double mean,sd,low,high;TEST_ASSERT_TRUE(t.preview(mean,sd,low,high));
    TEST_ASSERT_FLOAT_WITHIN(.0001,0,mean);TEST_ASSERT_FLOAT_WITHIN(.0001,std::sqrt(2.5),sd);
    TEST_ASSERT_FLOAT_WITHIN(.001,-10.220*std::sqrt(2.5),low);TEST_ASSERT_FLOAT_WITHIN(.001,10.220*std::sqrt(2.5),high);
    TEST_ASSERT_EQUAL(static_cast<int>(State::Complete),static_cast<int>(t.state())); // recording completeness is not acceptance
}
int main(){UNITY_BEGIN();RUN_TEST(test_five_disjoint_windows_and_preview);
    RUN_TEST(test_missing_clipped_stale_and_overflow_never_complete);
    RUN_TEST(test_boundary_belongs_to_next_window_and_empty_fails);
    RUN_TEST(test_cancel_bad_setup_and_monotonicity);RUN_TEST(test_export_retains_failed_data_and_quotes_metadata);
    RUN_TEST(test_preview_uses_sample_sd_and_does_not_assert_formal_pass);return UNITY_END();}

#include "nmt_bench_diag/stimulation.hpp"
#include "unity.h"
#include <limits>

void setUp() {}
void tearDown() {}
struct Fake {
    bool fault = false, cleanup = true, set_ok = true, enable_ok = true;
    int failure_at = -1, attempts = 0, enables = 0, disables = 0, sets = 0;
    bool faulted() { return fault; }
    bool set_amplitude_code(std::uint8_t) { ++sets; return set_ok; }
    bool enable_output(bool on) { if (on) { ++enables; return enable_ok; } ++disables; return cleanup; }
    bool fire_pulse(unsigned) { return attempts++ != failure_at; }
};
static void bounded_and_cleaned() {
    Fake driver; int waits = 0;
    auto r = bench_diag::sequence(driver, 4, 21, 250, [&] {++waits;});
    TEST_ASSERT_TRUE(r.ok); TEST_ASSERT_EQUAL(4,r.fired);
    TEST_ASSERT_EQUAL(3,waits); TEST_ASSERT_EQUAL(1,driver.disables);
}
static void failures_stop_and_cleanup_is_required() {
    for (int fail = 0; fail < 4; ++fail) {
        Fake driver; driver.failure_at = fail;
        auto r = bench_diag::sequence(driver,4,10,250,[] {});
        TEST_ASSERT_FALSE(r.ok); TEST_ASSERT_EQUAL(fail,r.fired);
        TEST_ASSERT_EQUAL(fail+1,driver.attempts); TEST_ASSERT_EQUAL(1,driver.disables);
    }
    Fake driver; driver.cleanup = false;
    auto r = bench_diag::sequence(driver,1,10,250,[] {});
    TEST_ASSERT_FALSE(r.ok); TEST_ASSERT_FALSE(r.cleanup); TEST_ASSERT_EQUAL(1,r.fired);
    Fake set_failure; set_failure.set_ok = false;
    TEST_ASSERT_FALSE(bench_diag::sequence(set_failure,4,10,250,[] {}).ok);
    TEST_ASSERT_EQUAL(0,set_failure.enables); TEST_ASSERT_EQUAL(0,set_failure.attempts);
    TEST_ASSERT_EQUAL(1,set_failure.disables);
    Fake enable_failure; enable_failure.enable_ok = false;
    TEST_ASSERT_FALSE(bench_diag::sequence(enable_failure,4,10,250,[] {}).ok);
    TEST_ASSERT_EQUAL(0,enable_failure.attempts); TEST_ASSERT_EQUAL(1,enable_failure.disables);
}
static void unsafe_requests_never_enable() {
    for (unsigned count : {0u,2u,5u,30u}) {
        Fake driver;
        TEST_ASSERT_FALSE(bench_diag::sequence(driver,count,10,250,[] {}).ok);
        TEST_ASSERT_EQUAL(0,driver.enables); TEST_ASSERT_EQUAL(0,driver.sets);
    }
    Fake driver;
    TEST_ASSERT_FALSE(bench_diag::sequence(driver,1,shield::kBenchMaxPulseCode+1,250,[] {}).ok);
    TEST_ASSERT_FALSE(bench_diag::sequence(driver,1,10,301,[] {}).ok);
    driver.fault = true;
    TEST_ASSERT_FALSE(bench_diag::sequence(driver,1,10,250,[] {}).ok);
    TEST_ASSERT_EQUAL(0,driver.enables);
}
static void unmeasured_and_capped_targets_are_rejected() {
    std::uint8_t code = 17;
    const shield::AmplitudeTable empty;
    TEST_ASSERT_FALSE(bench_diag::calibrated_code(empty,1,250,250,&code));
    // Synthetic unit fixture ONLY, never emitted as calibration data.
    const shield::AmplitudeTable t({{0,0},{3,21},{30,240}});
    TEST_ASSERT_FALSE(bench_diag::calibrated_code(t,30,250,250,&code));
    TEST_ASSERT_FALSE(bench_diag::calibrated_code(t,1,200,250,&code));
    TEST_ASSERT_FALSE(bench_diag::calibrated_code(t,NAN,250,250,&code));
    TEST_ASSERT_EQUAL(17,code);
    TEST_ASSERT_TRUE(bench_diag::calibrated_code(t,3,250,250,&code));
    TEST_ASSERT_EQUAL(21,code);
}
int main() {
    UNITY_BEGIN(); RUN_TEST(bounded_and_cleaned);
    RUN_TEST(failures_stop_and_cleanup_is_required); RUN_TEST(unsafe_requests_never_enable);
    RUN_TEST(unmeasured_and_capped_targets_are_rejected); return UNITY_END();
}

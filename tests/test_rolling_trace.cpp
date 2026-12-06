// Incremental EMG strip (nmt_device/rolling_trace.hpp).

#include <cmath>
#include <limits>
#include <vector>

#include "nmt_device/rolling_trace.hpp"
#include "nmt_device/trace.hpp"
#include "unity.h"

using device::RollingTrace;

void setUp() {}
void tearDown() {}

static const float kNaN = std::numeric_limits<float>::quiet_NaN();

static void test_samples_per_point() {
    TEST_ASSERT_EQUAL_UINT32(18, RollingTrace::samples_per_point(1952.0f, 3.0f, 320));
    TEST_ASSERT_EQUAL_UINT32(1, RollingTrace::samples_per_point(10.0f, 3.0f, 320));
    TEST_ASSERT_EQUAL_UINT32(0, RollingTrace::samples_per_point(0.0f, 3.0f, 320));
    TEST_ASSERT_EQUAL_UINT32(0, RollingTrace::samples_per_point(kNaN, 3.0f, 320));
    TEST_ASSERT_EQUAL_UINT32(0, RollingTrace::samples_per_point(2000.0f, 3.0f, 0));
}

static void test_new_strip_is_flat() {
    RollingTrace t(4);
    std::int32_t out[4] = {1, 1, 1, 1};
    t.render(out, 4);
    for (int i = 0; i < 4; ++i) TEST_ASSERT_EQUAL_INT32(0, out[i]);
}

static void test_point_is_sample_furthest_from_zero() {
    RollingTrace t(2);
    t.reset(3);
    const float s[] = {0.1f, -0.5f, 0.2f, 0.3f, kNaN, 0.25f};
    t.add(s, 6);
    std::int32_t out[2];
    t.render(out, 2);
    TEST_ASSERT_EQUAL_INT32(-500, out[0]);
    TEST_ASSERT_EQUAL_INT32(300, out[1]);
}

static void test_all_nan_point_is_zero() {
    RollingTrace t(1);
    t.reset(2);
    const float s[] = {kNaN, kNaN};
    t.add(s, 2);
    std::int32_t out[1] = {7};
    t.render(out, 1);
    TEST_ASSERT_EQUAL_INT32(0, out[0]);
}

static void test_partial_point_is_not_shown_until_complete() {
    RollingTrace t(2);
    t.reset(4);
    const float a[] = {1.0f, 1.0f, 1.0f};
    t.add(a, 3);
    std::int32_t out[2];
    t.render(out, 2);
    TEST_ASSERT_EQUAL_INT32(0, out[1]);
    const float b[] = {2.0f};
    t.add(b, 1);
    t.render(out, 2);
    TEST_ASSERT_EQUAL_INT32(2000, out[1]);
}

static void test_split_adds_equal_one_add() {
    std::vector<float> s(90);
    for (std::size_t i = 0; i < s.size(); ++i) s[i] = std::sin(0.37f * static_cast<float>(i));
    RollingTrace one(5), split(5);
    one.reset(18);
    split.reset(18);
    one.add(s.data(), s.size());
    split.add(s.data(), 7);
    split.add(s.data() + 7, 40);
    split.add(s.data() + 47, 43);
    std::int32_t a[5], b[5];
    one.render(a, 5);
    split.render(b, 5);
    TEST_ASSERT_EQUAL_INT32_ARRAY(a, b, 5);
}

static void test_oldest_points_scroll_off() {
    RollingTrace t(3);
    t.reset(1);
    const float s[] = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f};
    t.add(s, 5);
    std::int32_t out[3];
    t.render(out, 3);
    TEST_ASSERT_EQUAL_INT32(3000, out[0]);
    TEST_ASSERT_EQUAL_INT32(4000, out[1]);
    TEST_ASSERT_EQUAL_INT32(5000, out[2]);
}

static void test_matches_decimate_trace_on_whole_buckets() {
    // 320 points of 18 samples: the same result as decimating those samples.
    std::vector<float> s(320 * 18);
    for (std::size_t i = 0; i < s.size(); ++i) {
        s[i] = (i % 97 == 0) ? kNaN : 0.01f * std::sin(0.05f * static_cast<float>(i)) * (i % 7);
    }
    RollingTrace t(320);
    t.reset(18);
    t.add(s.data(), s.size());
    std::vector<std::int32_t> a(320), b(320);
    t.render(a.data(), 320);
    device::decimate_trace(s.data(), s.size(), b.data(), 320);
    TEST_ASSERT_EQUAL_INT32_ARRAY(b.data(), a.data(), 320);
}

static void test_reset_clears_and_zero_bucket_ignores_input() {
    RollingTrace t(2);
    t.reset(1);
    const float s[] = {1.0f, 2.0f};
    t.add(s, 2);
    t.reset(0);
    t.add(s, 2);
    std::int32_t out[2] = {9, 9};
    t.render(out, 2);
    TEST_ASSERT_EQUAL_INT32(0, out[0]);
    TEST_ASSERT_EQUAL_INT32(0, out[1]);
    TEST_ASSERT_EQUAL_UINT32(0, t.bucket());
}

static void test_render_with_wrong_size_writes_nothing() {
    RollingTrace t(2);
    std::int32_t out[3] = {5, 5, 5};
    t.render(out, 3);
    TEST_ASSERT_EQUAL_INT32(5, out[0]);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_samples_per_point);
    RUN_TEST(test_new_strip_is_flat);
    RUN_TEST(test_point_is_sample_furthest_from_zero);
    RUN_TEST(test_all_nan_point_is_zero);
    RUN_TEST(test_partial_point_is_not_shown_until_complete);
    RUN_TEST(test_split_adds_equal_one_add);
    RUN_TEST(test_oldest_points_scroll_off);
    RUN_TEST(test_matches_decimate_trace_on_whole_buckets);
    RUN_TEST(test_reset_clears_and_zero_bucket_ignores_input);
    RUN_TEST(test_render_with_wrong_size_writes_nothing);
    return UNITY_END();
}

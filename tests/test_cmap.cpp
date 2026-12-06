// Tests for cmap::measure: the peak-to-peak response to one stimulus
// (ADR-0024). Synthetic pulses: CMAP shape, stimulus artifact, noise,
// clipping and gaps.

#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

#include "cmap/cmap.hpp"
#include "unity.h"

void setUp() {}
void tearDown() {}

namespace {

constexpr float kFs = 1952.0f;    // measured on the shield, 2026-11-24
constexpr float kGain = 47.5f;    // ADR-0020
constexpr float kNan = std::numeric_limits<float>::quiet_NaN();
constexpr float kPi = 3.14159265f;
// At 0.51 ms per sample the grid misses the wave's peaks by up to about 2 %.
constexpr float kGrid = 0.03f;

// 100 ms of record with the pulse at 50 ms.
constexpr std::size_t kN = 196;
constexpr std::size_t kPulse = 98;

float t_ms(std::size_t i) { return (static_cast<float>(i) - kPulse) * 1000.0f / kFs; }

// A biphasic CMAP-like wave of the given peak-to-peak, centred at `at_ms`
// after the pulse, about 6 ms long.
float cmap_wave(float t, float p2p_mv, float at_ms) {
    const float d = t - at_ms;
    if (d < -3.0f || d > 3.0f) return 0.0f;
    return 0.5f * p2p_mv * std::sin(kPi * d / 3.0f);
}

std::vector<float> record(float p2p_mv, float at_ms = 8.0f, float offset_mv = 0.0f) {
    std::vector<float> v(kN);
    for (std::size_t i = 0; i < kN; ++i) v[i] = offset_mv + cmap_wave(t_ms(i), p2p_mv, at_ms);
    return v;
}

// Deterministic Gaussian noise (Box-Muller on a fixed LCG).
struct Noise {
    std::uint32_t state = 12345u;
    float uniform() {
        state = state * 1664525u + 1013904223u;
        return (static_cast<float>(state >> 8) + 0.5f) / 16777216.0f;
    }
    float gauss(float sigma) {
        const float u1 = uniform(), u2 = uniform();
        return sigma * std::sqrt(-2.0f * std::log(u1)) * std::cos(2.0f * kPi * u2);
    }
};

cmap::Result run(const std::vector<float>& v, std::size_t pulse = kPulse) {
    return cmap::measure(v.data(), v.size(), pulse, kFs, kGain);
}

std::size_t first_response() { return kPulse + cmap::response_first_offset(kFs); }

}  // namespace

// --- geometry ---

static void test_window_sizes_at_the_measured_rate() {
    TEST_ASSERT_EQUAL_size_t(39, cmap::samples_before(kFs));  // 20 ms
    TEST_ASSERT_EQUAL_size_t(6, cmap::response_first_offset(kFs));  // first sample at >= 3 ms
    TEST_ASSERT_EQUAL_size_t(40, cmap::samples_after(kFs));  // up to 20 ms inclusive
}

// --- valid responses ---

static void test_cmap_peak_to_peak_is_measured() {
    const cmap::Result r = run(record(2.0f));
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL(cmap::Status::Ok, r.status);
    TEST_ASSERT_FLOAT_WITHIN(kGrid * 2.0f, 2.0f, r.p2p_mv);
}

static void test_baseline_is_mean_before_the_pulse_and_offset_does_not_change_p2p() {
    const cmap::Result r = run(record(1.0f, 8.0f, 0.5f));
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, r.baseline_mv);
    TEST_ASSERT_FLOAT_WITHIN(kGrid * 1.0f, 1.0f, r.p2p_mv);
    TEST_ASSERT_EQUAL_size_t(39, r.baseline_samples);
    TEST_ASSERT_EQUAL_size_t(34, r.window_samples);
}

static void test_flat_signal_is_a_valid_zero() {
    const cmap::Result r = run(record(0.0f));
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, r.p2p_mv);
}

static void test_artifact_inside_blanking_is_ignored() {
    std::vector<float> v = record(1.5f);
    // Stimulus artifact: full scale, then clipped (NaN from the driver), all
    // inside 0-3 ms.
    for (std::size_t i = kPulse; i < first_response(); ++i) {
        v[i] = (i % 2) ? 43.0f : kNan;
    }
    const cmap::Result r = run(v);
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_FLOAT_WITHIN(kGrid * 1.5f, 1.5f, r.p2p_mv);
}

static void test_response_after_the_window_is_not_counted() {
    const cmap::Result r = run(record(2.0f, 26.0f));  // whole wave after 23 ms
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, r.p2p_mv);
}

static void test_noise_alone_stays_below_theta() {
    // 36 uV rms, the worst measured noise (ADR-0023). θ = 0.30 mV.
    Noise n;
    int over = 0;
    for (int trial = 0; trial < 200; ++trial) {
        std::vector<float> v(kN);
        for (float& x : v) x = n.gauss(0.036f);
        const cmap::Result r = run(v);
        TEST_ASSERT_TRUE(r.valid);
        if (r.p2p_mv > 0.30f) ++over;
    }
    TEST_ASSERT_EQUAL_INT(0, over);
}

static void test_noisy_cmap_is_close_to_its_amplitude() {
    Noise n;
    std::vector<float> v = record(2.0f);
    for (float& x : v) x += n.gauss(0.036f);
    const cmap::Result r = run(v);
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_FLOAT_WITHIN(0.25f, 2.0f, r.p2p_mv);
}

// --- invalid: never reads as zero ---

static void assert_invalid(const cmap::Result& r, cmap::Status expected) {
    TEST_ASSERT_FALSE(r.valid);
    TEST_ASSERT_EQUAL(expected, r.status);
    TEST_ASSERT_TRUE(std::isnan(r.p2p_mv));
}

static void test_gap_in_response_window_is_invalid() {
    std::vector<float> v = record(2.0f);
    v[first_response() + 10] = kNan;
    assert_invalid(run(v), cmap::Status::MissingSample);
}

static void test_gap_at_first_response_sample_is_invalid() {
    // An artifact running past the blanking interval is not ignored.
    std::vector<float> v = record(2.0f);
    v[first_response()] = kNan;
    assert_invalid(run(v), cmap::Status::MissingSample);
}

static void test_gap_in_baseline_is_invalid() {
    std::vector<float> v = record(2.0f);
    v[kPulse - 5] = kNan;
    assert_invalid(run(v), cmap::Status::MissingSample);
}

static void test_infinite_sample_is_missing() {
    std::vector<float> v = record(2.0f);
    v[first_response() + 3] = std::numeric_limits<float>::infinity();
    assert_invalid(run(v), cmap::Status::MissingSample);
}

static void test_clipping_in_response_window_is_invalid() {
    std::vector<float> v = record(2.0f);
    v[first_response() + 4] = 2048.0f / kGain;  // full scale at the electrodes
    assert_invalid(run(v), cmap::Status::Clipped);
    v[first_response() + 4] = -2048.0f / kGain;
    assert_invalid(run(v), cmap::Status::Clipped);
}

static void test_clipping_in_baseline_is_invalid() {
    std::vector<float> v = record(2.0f);
    v[kPulse - 1] = 43.1f;
    assert_invalid(run(v), cmap::Status::Clipped);
}

static void test_too_few_samples_before_the_pulse() {
    const std::vector<float> v = record(2.0f);
    assert_invalid(cmap::measure(v.data(), v.size(), 38, kFs, kGain), cmap::Status::TooFewSamples);
}

static void test_too_few_samples_after_the_pulse() {
    const std::vector<float> v = record(2.0f);
    assert_invalid(cmap::measure(v.data(), kPulse + 39, kPulse, kFs, kGain),
                   cmap::Status::TooFewSamples);
    TEST_ASSERT_TRUE(cmap::measure(v.data(), kPulse + 40, kPulse, kFs, kGain).valid);
}

static void test_bad_arguments_are_invalid_input() {
    const std::vector<float> v = record(2.0f);
    assert_invalid(cmap::measure(nullptr, kN, kPulse, kFs, kGain), cmap::Status::InvalidInput);
    assert_invalid(cmap::measure(v.data(), kN, kPulse, 0.0f, kGain), cmap::Status::InvalidInput);
    assert_invalid(cmap::measure(v.data(), kN, kPulse, kNan, kGain), cmap::Status::InvalidInput);
    // Below the §5.1.2 minimum of 1000 Hz.
    assert_invalid(cmap::measure(v.data(), kN, kPulse, 999.0f, kGain), cmap::Status::InvalidInput);
    assert_invalid(cmap::measure(v.data(), kN, kPulse, kFs, 0.0f), cmap::Status::InvalidInput);
    assert_invalid(cmap::measure(v.data(), kN, kPulse, kFs, kNan), cmap::Status::InvalidInput);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_window_sizes_at_the_measured_rate);
    RUN_TEST(test_cmap_peak_to_peak_is_measured);
    RUN_TEST(test_baseline_is_mean_before_the_pulse_and_offset_does_not_change_p2p);
    RUN_TEST(test_flat_signal_is_a_valid_zero);
    RUN_TEST(test_artifact_inside_blanking_is_ignored);
    RUN_TEST(test_response_after_the_window_is_not_counted);
    RUN_TEST(test_noise_alone_stays_below_theta);
    RUN_TEST(test_noisy_cmap_is_close_to_its_amplitude);
    RUN_TEST(test_gap_in_response_window_is_invalid);
    RUN_TEST(test_gap_at_first_response_sample_is_invalid);
    RUN_TEST(test_gap_in_baseline_is_invalid);
    RUN_TEST(test_infinite_sample_is_missing);
    RUN_TEST(test_clipping_in_response_window_is_invalid);
    RUN_TEST(test_clipping_in_baseline_is_invalid);
    RUN_TEST(test_too_few_samples_before_the_pulse);
    RUN_TEST(test_too_few_samples_after_the_pulse);
    RUN_TEST(test_bad_arguments_are_invalid_input);
    return UNITY_END();
}

// Verification Plan Rev 3, Test 21: TOF algorithm against reference vectors.
//
// Acceptance: for every vector, |C++ ratio - Python ratio| <= 0.001 and an
// identical TOF count; at least 200 vectors. This test also requires the same
// ratio_valid flag and the same per-twitch detection, which the plan's
// criterion implies (a ratio cannot match if one side has none).
//
// The vectors come from tests/reference/tof_reference.py, an independent
// implementation of Design Specifications §5.7.11 Algorithm 1 as amended by
// ADR-0004. Regenerate with that script; never edit the CSV by hand.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "tof/tof_compute.hpp"
#include "unity.h"

#ifndef NMT_TOF_REFERENCE_CSV
#error "NMT_TOF_REFERENCE_CSV must name the reference vector file"
#endif

void setUp() {}
void tearDown() {}

namespace {

constexpr float kRatioTolerance = 0.001f;  // Table 2, Test 21
constexpr int kMinVectors = 200;           // Table 2, Test 21

struct Vector {
    int id;
    char category[32];
    float theta;
    float amps[tof::kTwitchCount];
    int count;
    bool ratio_valid;
    double ratio;
    char detected[tof::kTwitchCount + 1];
};

// Splits one CSV line (no quoting is ever needed in this file) into a Vector.
bool parse(char* line, Vector* v) {
    char* f[11];
    int n = 0;
    for (char* tok = std::strtok(line, ",\r\n"); tok != nullptr && n < 11;
         tok = std::strtok(nullptr, ",\r\n")) {
        f[n++] = tok;
    }
    if (n != 11) {
        return false;
    }
    v->id = std::atoi(f[0]);
    std::snprintf(v->category, sizeof v->category, "%s", f[1]);
    v->theta = std::strtof(f[2], nullptr);
    for (int i = 0; i < tof::kTwitchCount; ++i) {
        v->amps[i] = std::strtof(f[3 + i], nullptr);
    }
    v->count = std::atoi(f[7]);
    v->ratio_valid = std::atoi(f[8]) != 0;
    v->ratio = std::strtod(f[9], nullptr);
    std::snprintf(v->detected, sizeof v->detected, "%s", f[10]);
    return std::strlen(v->detected) == tof::kTwitchCount;
}

// Empty string when the result matches the reference, else what differs.
void compare(const Vector& v, const tof::Result& r, char* why, std::size_t len) {
    why[0] = '\0';
    if (r.count != v.count) {
        std::snprintf(why, len, "count %d, expected %d", r.count, v.count);
        return;
    }
    for (int i = 0; i < tof::kTwitchCount; ++i) {
        if (r.detected[i] != (v.detected[i] == '1')) {
            std::snprintf(why, len, "T%d detection differs", i + 1);
            return;
        }
    }
    if (r.ratio_valid != v.ratio_valid) {
        std::snprintf(why, len, "ratio_valid %d, expected %d", r.ratio_valid, v.ratio_valid);
        return;
    }
    if (!v.ratio_valid) {
        if (!std::isnan(r.ratio)) {
            std::snprintf(why, len, "invalid ratio is %g, expected NaN",
                          static_cast<double>(r.ratio));
        }
        return;
    }
    if (std::isinf(v.ratio)) {
        if (static_cast<double>(r.ratio) != v.ratio) {
            std::snprintf(why, len, "ratio %g, expected %g", static_cast<double>(r.ratio),
                          v.ratio);
        }
        return;
    }
    const double diff = std::fabs(static_cast<double>(r.ratio) - v.ratio);
    if (!(diff <= kRatioTolerance)) {
        std::snprintf(why, len, "ratio %.6f, expected %.6f (diff %.2e)",
                      static_cast<double>(r.ratio), v.ratio, diff);
    }
}

}  // namespace

void test_v21_every_reference_vector_matches(void) {
    std::FILE* fp = std::fopen(NMT_TOF_REFERENCE_CSV, "r");
    TEST_ASSERT_NOT_NULL_MESSAGE(fp, "cannot open " NMT_TOF_REFERENCE_CSV);

    char line[512];
    bool header_seen = false;
    int total = 0;
    int passed = 0;
    while (std::fgets(line, sizeof line, fp) != nullptr) {
        if (line[0] == '#' || line[0] == '\n') {
            continue;
        }
        if (!header_seen) {
            header_seen = true;  // column names
            continue;
        }
        Vector v{};
        if (!parse(line, &v)) {
            std::fclose(fp);
            TEST_FAIL_MESSAGE("malformed line in the reference vector file");
        }
        ++total;
        const tof::Result r = tof::compute(v.amps, v.theta);
        char why[96];
        compare(v, r, why, sizeof why);
        if (why[0] == '\0') {
            ++passed;
        } else {
            std::printf("  FAIL vector %d (%s): %s\n", v.id, v.category, why);
        }
    }
    std::fclose(fp);

    std::printf("Test 21: %d of %d reference vectors passed (tolerance %.3f)\n", passed, total,
                static_cast<double>(kRatioTolerance));
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(kMinVectors, total, "fewer than 200 vectors");
    TEST_ASSERT_EQUAL_INT(total, passed);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_v21_every_reference_vector_matches);
    return UNITY_END();
}

// Verification Plan Rev 3, Test 22: state machine, every state x every event.
//
// Acceptance (Table 2): every legal transition reaches the specified state;
// every illegal transition leaves the state unchanged; every fault reaches the
// fault state. Pass: 100%.
//
// The specification is kTransitions below: the expected next state for all
// 12 states x 12 events, written out in full so it can be reviewed against the
// design without reading the implementation. Design Specifications §5.7.3 is a
// flowchart, not a state table; the states and events are those of
// components/safety/include/safety/tof_state_machine.hpp, with the rules of
// ADR-0005 (faults latch until acknowledged) and ADR-0011 (output only in
// stimulating states). A cell equal to its row's state is an illegal event,
// except Stop in Idle, which is legal and already there.

#include <cstdio>

#include "safety/tof_state_machine.hpp"
#include "unity.h"

using safety::Event;
using safety::FaultCause;
using safety::State;
using safety::TofStateMachine;

void setUp() {}
void tearDown() {}

namespace {

constexpr int kStates = 12;
constexpr int kEvents = 12;

const State kAllStates[kStates] = {
    State::Idle,   State::CheckElectrodes, State::Calibrate,        State::Ready,
    State::StimT1, State::StimT2,          State::StimT3,           State::StimT4,
    State::WaitForResponses, State::Calculate, State::Display,     State::Fault,
};

const Event kAllEvents[kEvents] = {
    Event::Start,         Event::Stop,           Event::ElectrodesOk,   Event::ElectrodesBad,
    Event::CalibrationOk, Event::CalibrationFailed, Event::PulseComplete, Event::ResponsesReady,
    Event::ComputeDone,   Event::DisplayDone,    Event::FaultRaised,    Event::FaultAcknowledged,
};

const char* const kStateNames[kStates] = {
    "Idle",   "CheckElectrodes", "Calibrate", "Ready",     "StimT1",  "StimT2",
    "StimT3", "StimT4",          "WaitForResponses", "Calculate", "Display", "Fault",
};

const char* const kEventNames[kEvents] = {
    "Start",         "Stop",          "ElectrodesOk",   "ElectrodesBad",
    "CalibrationOk", "CalibrationFailed", "PulseComplete", "ResponsesReady",
    "ComputeDone",   "DisplayDone",   "FaultRaised",    "FaultAcknowledged",
};

// Short names so each row of the table fits on one line.
constexpr State Idl = State::Idle;
constexpr State Chk = State::CheckElectrodes;
constexpr State Cal = State::Calibrate;
constexpr State Rdy = State::Ready;
constexpr State T1 = State::StimT1;
constexpr State T2 = State::StimT2;
constexpr State T3 = State::StimT3;
constexpr State T4 = State::StimT4;
constexpr State Wai = State::WaitForResponses;
constexpr State Clc = State::Calculate;
constexpr State Dsp = State::Display;
constexpr State Flt = State::Fault;

// Expected next state. Rows: current state. Columns, in kAllEvents order:
//                       Start Stop ElOk ElBad CalOk CalFail Pulse Resp Comp Disp Fault Ack
const State kTransitions[kStates][kEvents] = {
    /* Idle            */ {Chk, Idl, Idl, Idl, Idl, Idl, Idl, Idl, Idl, Idl, Flt, Idl},
    /* CheckElectrodes */ {Chk, Idl, Cal, Flt, Chk, Chk, Chk, Chk, Chk, Chk, Flt, Chk},
    /* Calibrate       */ {Cal, Idl, Cal, Cal, Rdy, Flt, Cal, Cal, Cal, Cal, Flt, Cal},
    /* Ready           */ {T1,  Idl, Rdy, Rdy, Rdy, Rdy, Rdy, Rdy, Rdy, Rdy, Flt, Rdy},
    /* StimT1          */ {T1,  Idl, T1,  T1,  T1,  T1,  T2,  T1,  T1,  T1,  Flt, T1},
    /* StimT2          */ {T2,  Idl, T2,  T2,  T2,  T2,  T3,  T2,  T2,  T2,  Flt, T2},
    /* StimT3          */ {T3,  Idl, T3,  T3,  T3,  T3,  T4,  T3,  T3,  T3,  Flt, T3},
    /* StimT4          */ {T4,  Idl, T4,  T4,  T4,  T4,  Wai, T4,  T4,  T4,  Flt, T4},
    /* WaitForResponses*/ {Wai, Idl, Wai, Wai, Wai, Wai, Wai, Clc, Wai, Wai, Flt, Wai},
    /* Calculate       */ {Clc, Idl, Clc, Clc, Clc, Clc, Clc, Clc, Dsp, Clc, Flt, Clc},
    /* Display         */ {Dsp, Idl, Dsp, Dsp, Dsp, Dsp, Dsp, Dsp, Dsp, Rdy, Flt, Dsp},
    /* Fault (latched) */ {Flt, Flt, Flt, Flt, Flt, Flt, Flt, Flt, Flt, Flt, Flt, Idl},
};

// Where the stimulator output may be on (ADR-0011): calibration and the four
// stimuli, nowhere else.
bool expected_output(State s) {
    return s == Cal || s == T1 || s == T2 || s == T3 || s == T4;
}

// Fault causes the machine records when it enters Fault by an event other
// than FaultRaised.
FaultCause expected_cause(State from, Event e) {
    if (from == Chk && e == Event::ElectrodesBad) return FaultCause::Impedance;
    if (from == Cal && e == Event::CalibrationFailed) return FaultCause::CalibrationNoResponse;
    return FaultCause::Internal;  // FaultRaised with no cause given
}

int index_of(State s) {
    for (int i = 0; i < kStates; ++i) {
        if (kAllStates[i] == s) return i;
    }
    return -1;
}

bool legal(int row, int col) {
    return kTransitions[row][col] != kAllStates[row] ||
           (kAllStates[row] == Idl && kAllEvents[col] == Event::Stop) ||
           (kAllStates[row] == Flt && kAllEvents[col] == Event::FaultRaised);
}

// Drives a fresh machine into `target` along the legal path. Fault is reached
// by FaultRaised from Ready, with a cause the tests below never use, so a test
// can tell whether a later event changed the recorded cause.
TofStateMachine machine_in(State target) {
    static const Event kPath[] = {
        Event::Start,         Event::ElectrodesOk,  Event::CalibrationOk, Event::Start,
        Event::PulseComplete, Event::PulseComplete, Event::PulseComplete, Event::PulseComplete,
        Event::ResponsesReady, Event::ComputeDone,
    };
    TofStateMachine m;
    if (target == Flt) {
        m = machine_in(Rdy);
        m.handle(Event::FaultRaised, FaultCause::EmgHardware);
        return m;
    }
    for (Event e : kPath) {
        if (m.state() == target) break;
        m.handle(e);
    }
    return m;
}

}  // namespace

void test_v22_every_state_is_reachable(void) {
    for (State s : kAllStates) {
        TEST_ASSERT_EQUAL_INT_MESSAGE(static_cast<int>(s), static_cast<int>(machine_in(s).state()),
                                      kStateNames[index_of(s)]);
    }
}

void test_v22_every_state_event_pair_matches_the_table(void) {
    int legal_count = 0;
    int illegal_count = 0;
    int failures = 0;
    for (int r = 0; r < kStates; ++r) {
        for (int c = 0; c < kEvents; ++c) {
            TofStateMachine m = machine_in(kAllStates[r]);
            const int pulses_before = m.pulses_delivered();
            const FaultCause cause_before = m.fault().cause();

            const State got = m.handle(kAllEvents[c]);
            const State want = kTransitions[r][c];
            const bool is_legal = legal(r, c);
            is_legal ? ++legal_count : ++illegal_count;

            bool ok = got == want && m.state() == want;
            ok = ok && safety::output_allowed(got) == expected_output(want);
            ok = ok && m.fault().active() == (want == Flt);
            if (!is_legal) {
                // Illegal: nothing about the machine changes.
                ok = ok && m.pulses_delivered() == pulses_before &&
                     m.fault().cause() == cause_before;
            } else if (want == Flt && kAllStates[r] != Flt) {
                ok = ok && m.fault().cause() == expected_cause(kAllStates[r], kAllEvents[c]);
            }
            if (!ok) {
                ++failures;
                std::printf("  FAIL %s + %s -> %s, expected %s\n", kStateNames[r],
                            kEventNames[c], kStateNames[index_of(got)],
                            kStateNames[index_of(want)]);
            }
        }
    }
    std::printf("Test 22: %d state x event pairs (%d legal, %d illegal), %d failed\n",
                kStates * kEvents, legal_count, illegal_count, failures);
    TEST_ASSERT_EQUAL_INT(0, failures);
}

void test_v22_fault_from_every_state_with_every_cause(void) {
    const FaultCause kCauses[] = {
        FaultCause::Impedance,  FaultCause::Stimulator,  FaultCause::CalibrationNoResponse,
        FaultCause::CalibrationNoPlateau, FaultCause::EmgHardware, FaultCause::Internal,
    };
    int checked = 0;
    for (State s : kAllStates) {
        for (FaultCause cause : kCauses) {
            TofStateMachine m = machine_in(s);
            const bool already = m.fault().active();
            const FaultCause first = m.fault().cause();
            m.handle(Event::FaultRaised, cause);
            TEST_ASSERT_EQUAL_INT(static_cast<int>(Flt), static_cast<int>(m.state()));
            TEST_ASSERT_TRUE(m.fault().active());
            TEST_ASSERT_FALSE(safety::output_allowed(m.state()));
            TEST_ASSERT_FALSE(safety::stimulation_allowed(m.state()));
            // The first cause is kept (FaultLatch): a second fault does not
            // overwrite the root cause.
            TEST_ASSERT_EQUAL_INT(static_cast<int>(already ? first : cause),
                                  static_cast<int>(m.fault().cause()));
            ++checked;
        }
    }
    std::printf("Test 22: %d fault injections (12 states x 6 causes)\n", checked);
}

void test_v22_fault_needs_acknowledgement_then_a_new_start(void) {
    TofStateMachine m = machine_in(T2);
    m.handle(Event::FaultRaised, FaultCause::Stimulator);
    // No event except acknowledgement leaves Fault (row "Fault" above), and
    // acknowledgement lands in Idle, not back in the train: stimulation
    // restarts only after a new Start.
    m.handle(Event::FaultAcknowledged);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Idl), static_cast<int>(m.state()));
    TEST_ASSERT_FALSE(m.fault().active());
    TEST_ASSERT_EQUAL_INT(0, m.pulses_delivered());
    TEST_ASSERT_FALSE(safety::output_allowed(m.state()));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_v22_every_state_is_reachable);
    RUN_TEST(test_v22_every_state_event_pair_matches_the_table);
    RUN_TEST(test_v22_fault_from_every_state_with_every_cause);
    RUN_TEST(test_v22_fault_needs_acknowledgement_then_a_new_start);
    return UNITY_END();
}

# Prototype acquisition hardening

This change prepares the integrated acquisition driver for later verification.
It does not integrate EMG with the display or authorize hardware operation.
Both source projects remain unchanged. Gain remains **97.5**; ADC scaling,
selected EMG mux, 400 kHz streaming bus, and 400 us polling period are preserved.
The pure HAL method signatures are unchanged.

## Data validity and freshness

Full-scale positive/negative ADC results are stored as **NaN**, just like missed
conversion slots, while retaining their separate clipped counter. `read_window`
rejects any requested window containing either kind of invalid slot. Later good
samples do not erase an invalid slot from a window still containing it.
`copy_recent` preserves NaNs; callers must never coerce them to valid samples.
It returns no samples while stopped, faulted, or stale. Historical slot counts
and diagnostic statistics remain available; they are not proof of live data.

Freshness uses monotonic microseconds, independently of the wrapping 8-bit ADC
conversion counter. **20 ms without an accepted fresh conversion invalidates
acquisition**. Readers enforce this even if the worker is stalled; the worker
latches a fault when it next runs and cannot revive an old stream. A read that
finishes after the deadline is rejected before publishing its result. This is
40 nominal conversion periods and shorter than the 128 ms counter-alias period
at 2000 SPS. A responsive I2C bus with a frozen counter is still stale.

`running()` now means live, healthy acquisition. `error()` reports stale state
even before the worker resumes. Both `sample_rate_hz()` and the statistics rate
return **0** when unavailable. There is no nominal 2000 SPS fallback: startup
rate stays zero until the first measured one-second rate window. Later valid
rates remain measured values rather than an assumption about ADC timing.

## Startup

AVDD validation and full register write/readback remain prerequisites. After
configuring the selected EMG mux and issuing START, discard the first RDATA;
it may still contain the previous AVDD monitor result. Require DRDY and a
subsequent conversion-counter transition before publishing any sample. The
counter can wrap normally. Repeated old data, missing DRDY, register/data-read
errors, and the 20 ms freshness deadline fail startup and attempt cleanup.
The first confirmed result receives the same clipping treatment as worker data.

Startup waits one RTOS tick per readiness check. The default bench uses
`CONFIG_FREERTOS_HZ=1000` (1 ms ticks). A different tick rate, long scheduling
delays, or a slow transaction can cause conservative startup failure; no delay
or timeout proves hardware timing. The AVDD monitor's existing separate
single-shot timing is unchanged.

## Ownership and stop/restart

Start and stop are serialized by a control mutex. The worker never takes that
mutex. Ring data and freshness/rate snapshots use a separate data mutex.
Shutdown immediately invalidates live data, requests worker exit, stops and
disables the timer, and deletes the timer before releasing the worker handle.
Timer phase flags allow partial initialization and failed teardown to be retried.

The controller waits up to **100 ms** for worker acknowledgment. Acknowledgment
means no further access to the acquisition object or ADC. The worker suspends
without self-deleting, retaining a valid task handle after a join timeout. The
controller deletes the acknowledged worker before sending ADC POWERDOWN.
This avoids notifying a deleted task when stop is retried after a late exit.

Timer teardown errors, worker-exit timeout, and POWERDOWN errors return `false`,
latch an error, retain remaining ownership, and block restart. Retry `stop()`;
only complete cleanup releases ownership. Startup failures follow the same
cleanup rules. Successful restart resets ring length, statistics, freshness,
and measured rate and repeats fresh-conversion validation. A healthy repeated
`start()` is idempotent. A faulted stream must be stopped before restarting.

Destroying the object while cleanup still fails calls `std::terminate()` rather
than freeing memory still referenced by a worker/ISR. Prototype applications
should keep the object alive and handle/retry a failed stop; destruction is not
a recovery mechanism. Existing I2C transaction bounds are not a guarantee that
a worker always exits within 100 ms.

The bench reports stop failure, aborts ADC reconfiguration if its pause fails,
and requires successful cleanup before ADC reset. Other direct users of the
ADC must likewise obtain successful stop before reconfiguring it; the EMG class
cannot enforce ownership against arbitrary external ADC calls.

## Regression scope and remaining verification

`test_shield_emg` compiles the actual production driver with deterministic ADC,
clock, timer, semaphore, and scheduler substitutes. It covers both clipping
rails, worker clipping/missed slots, stale counters, a stalled worker and old
rates, startup discard/freshness/wrap, initialization failures, two consecutive
read failures, every timer setup/teardown phase, late worker exit, POWERDOWN
failure, cleanup retries, and restart reset. These tests do not model actual
FreeRTOS multicore scheduling, timer interrupt quiescence, I2C electrical
behavior, analog saturation below ADC full scale, or noise performance.

Live-display integration remains deferred. Later hardware verification must
exercise startup readiness semantics, the 20 ms threshold under load, timer/ISR
shutdown, blocked transactions and retry behavior. No hardware was accessed for
this change. Previous hardware logs describe the previous `d97043088...` binary
and must not be presented as validation of this new build.

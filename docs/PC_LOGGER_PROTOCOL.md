# PC logger protocol 1

This development protocol carries only supervision and existing Test 14 data.
No physical stimulation, pot, impedance or arbitrary console command exists.
The UART retains 115200 baud. SDK/components/configuration were not upgraded.

The host checks complete writes and explicitly flushes each frame before
committing its transmit sequence. HELLO's initial RX response clock starts
after that flush, excluding earlier serial-open time. Sending heartbeats does
not refresh RX freshness. See the [transport investigation and regression
evidence](../validation/link-transport-fix/RESULTS.md); the old deployed firmware
passed its identity exchange unchanged, while the updated host code has only
offline regression evidence so far.

## Identity-only check session (new firmware required)

`pc_logger.py --check-link` uses a separate `HELLO` payload **`CHECK1`**.
Mode and full ELF SHA are mandatory; no measurement configuration is sent.
`WELCOME` still returns the actual `MODE|ELF` identity. The host checks both
before sending three `CHECK` frames, each with a new 32-lowercase-hex challenge.
`CHECKACK` must echo `<challenge>|NOT_CONFIGURED` exactly. Independent sequence,
nonce, CRC and bounded-response checks apply as with recording. Default probes
are one second apart; a five-second device lease controls the connected label.
Idle real and DEMO builds support the check; active acquisition/export or an
active demo scenario rejects the initial handshake without stopping that work.

Only CHECK and CHECKEND dispatch is available in this session. CONFIG, READY,
RUN, EXPORT, SAVED, PING and other in-session commands are rejected and invalidate
connection status. Portable Link state also independently rejects configure/arm.
There is no path to a Test 14 request or dataset serialization. Starting a check
clears previous logger readiness, but retains device datasets and save state.

After a valid challenge, both tabs show **PC connected — test not configured**;
Run/Scenario is disabled. `CHECKEND` has an empty payload; the device replies
`CHECKCLOSED` with `NOT_CONFIGURED` and clears connected status. The host saves
evidence and closes its port. An unplug/lost close clears connected status on
the lease deadline; an expired probe cannot revive that lease. The check-only
latch continues to block Run after close/disconnect. A new normal handshake
(and full valid configuration/READY for real recording) or subsequent startup
is needed to leave that latch; this tool never resets the board.

The host sends only HELLO/CHECK/CHECKEND on every check path, including failure
cleanup. It sends no fabricated CONFIG, READY, RUN, EXPORT, FAIL or STOP.
Three acknowledged probes plus acknowledged close, saved evidence and successful
port close are needed for check success. Connection success is not recording
readiness or formal verification. Earlier `332f74c926...` / `4714a10f1...` images
do not implement CHECK1; timeout is failure, with no fallback to the arming
handshake. See [current build identities and command](../validation/link-check/RESULTS.md).

## Wire format

```text
@NMT1|TYPE|SESSION|SEQUENCE|PAYLOAD_HEX|CRC32\n
```

Session is exactly 32 lowercase hex digits, chosen fresh by the host. Sequence
is an unsigned decimal counter, independently starting at zero in each direction.
Payload is at most 480 bytes, hex encoded. CRC is eight lowercase hex digits,
IEEE/zlib CRC-32 over `NMT1|TYPE|SESSION|SEQUENCE|PAYLOAD_HEX`, excluding `@`, the
CRC delimiter/field and line ending. CRLF is accepted. Frame lines are bounded
to 1100 bytes. Data frames carry up to 192 raw CSV bytes. SDK log lines are
preserved outside framing; malformed matching protocol frames fail the logger.
Duplicates, gaps, wrong sequence and corrupted frames cannot silently become
valid data. CRC is an integrity check, not cryptographic authentication.

## Handshake and ownership

1. Host creates a new output directory and durably writes configuration/journal/
   raw-file preflight. No reusable dummy measurement values are supplied.
2. Host `HELLO`, sequence 0, payload `1`; device `WELCOME`, sequence 0,
   `REAL_NO_STIM|<full ELF SHA-256>` or `DEMO|<full ELF SHA-256>`. The logger
   rejects demo or a different ELF before configuration/arming.
3. Host `CONFIG` payload is
   `run_id|reference_mv_pp|uncertainty_mv_pp|1|equipment_ids`. Run ID is 1–48
   ASCII letters/digits/underscore/hyphen; IDs are 3–150 printable ASCII bytes.
   Reference must be finite/positive, uncertainty finite/nonnegative, and `1`
   is the required setup attestation. The host uses 17-digit numeric formatting.
4. Device `CONFIGURED` echoes the CRC-32 of the exact configuration payload.
   Host checks it and sends `READY` containing that proof. Device `READYACK`
   contains `disk_preflight_confirmed`. Only the real mode has a configuration,
   run, export or saved-data handler. Demo cannot arm Test 14.
5. Host `PING` every second; device lease is five seconds, with expiry requiring
   a new ready handshake. Device `STATUS` reports
   `state|completed_windows|raw_samples|cleanup_ok|busy|exporting|host_saved`.
   State numbers retain the recorder enum: 0 Setup, 1 Recording, 2 Complete,
   3 Failed, 4 Cancelled. STATUS can be skipped while another frame owns TX;
   skipped frames do not consume a transmit sequence. Heartbeat reception must
   continue independently of a potentially long CSV transfer.

`RUN` payload `14` requests the only implemented recording. It consumes the
session's run permission; `RUNNING` confirms acceptance. Local Run uses the same
gate. READY alone does not start acquisition. A fresh run must not replace an
unacknowledged dataset; a saved terminal run additionally requires a different
run ID and fresh session. Retained unsaved metadata must exactly match a
recovery CONFIG. `EXPORT` retransfers a terminal, clean, same-config dataset
without acquisition and also consumes run permission.

## Transfer, durable saving and failures

Device sends `CSVBEGIN` containing the run ID, then `DATA` frames containing
the unchanged existing serializer output, including its BEGIN/END markers.
The newlib `funopen` adapter performs framing without changing `Test14` or its
FILE-based export interface. Device sends `DONE` payload
`<CSV byte count>:<CRC32 of concatenated CSV bytes>`. There is no interleaving
of simulated data. A terminal dataset may be failed/cancelled; DONE says only
that its transfer finished, not that acquisition or verification passed.

Host checks complete transfer and existing CSV integrity, expected metadata and
configuration, then writes/syncs/closes the raw and extracted files. It commits
`HOST_SAVED.json` with file hashes before sending `SAVED` with the DONE proof.
Device accepts only the matching completed-transfer proof and replies
`SAVEDACK`. Lost acknowledgements may be retried with a new sequence and the
same proof; this is idempotent. Actual host saving is not inferred from UART
flush, READY, device completion, BEGIN/END alone, or a partial file.

`STOP` requests acquisition cancellation or transfer abort and retains RAM;
when idle it retries cleanup. `STOPPED` acknowledges the request, not physical
latency. `FAIL` drops logger readiness and requests stop/transfer abort.
`ERROR` rejects an unsafe/mismatched operation or reports export failure.
Unrecognized in-session commands and bad RX framing drop readiness. No errors
select simulation or clear an unsaved dataset. New HELLO is accepted only when
not acquiring/exporting, with TX sequence reset atomically. stdout error state
is cleared only for that new idle handshake, allowing an explicit recovery try.

Host also rejects stalled CSV data even if STATUS heartbeats continue, a
recording longer than 45 seconds, a requested run that never starts, and a
terminal state with no transferable dataset. Ten-second host receive/progress
deadlines and the five-second device lease require later hardware characterization.
Worker cleanup failure blocks restart/export; UI STOP can retry cleanup first.
Failed/partial host evidence stays in place; recovery requires a fresh output
directory. No automatic sample substitution, trial replacement or formal PASS.

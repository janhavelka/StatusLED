# Fix NeoPixelBus initialization and shutdown in one pass

Implement, test, independently review and ship both confirmed corrections from
[the functional audit](../functional-audit-2026-12-25.md) on the current branch.
Work through completion in one session. The deliverable is a working change
with regression tests and verified CI. Start with the actual checkout. The
review baseline was `7f3d2b5`. Recheck any subsequent changes before editing.

## Scope and evidence

1. **Finding 2, medium.** In [the NeoPixelBus backend](../../src/StatusLedBackendNeoPixelBus.cpp),
   the wrapper calls a void `Begin()` and reports success if it returns.
   [NeoPixelBus 2.7.6](https://github.com/Makuna/NeoPixelBus/blob/0ce9acd6f71312deff36a06f33319a9f8762bbc8/src/internal/methods/NeoEsp32RmtMethod.h#L521-L585)
   checks configuration, installation and translator setup with
   [`ESP_ERROR_CHECK`](https://github.com/espressif/esp-idf/blob/v4.4.7/components/esp_common/include/esp_err.h#L102-L122).
   Host fault injection reached the fatal handler with checks enabled and
   returned false success with `NDEBUG`. Fix both paths. Even a free channel
   can encounter [driver allocation failure](https://github.com/espressif/esp-idf/blob/v4.4.7/components/driver/rmt.c#L1016-L1047).
2. **Finding 1, low.** The [public contract](../../include/StatusLed/StatusLed.h)
   makes blanking best effort. A busy shutdown can skip black. The actual
   mismatch is that the [README](../../README.md) promises driven-low GPIO,
   while the pinned destructor requests input on both idle and busy shutdown.
   Resolve that mismatch while taking ownership of cleanup. A fake can verify
   submissions and GPIO calls only. Do not promise that a strip always goes dark.

Leave the eight historical findings closed. Preserve the supported backends,
public signatures, CLI parity, package pins and version. Keep this prompt and
the historical audit intact. Add no further prompts, logs or audit reports.

## Coordinate the work

Read [AGENTS.md](../../AGENTS.md), any applicable nested instructions,
[CI](../../.github/workflows/ci.yml), [platformio.ini](../../platformio.ini)
and the relevant source and tests first. Fetch, inspect branch, upstream and
local changes, then fast-forward only when safe. Keep one branch and worktree.
Preserve unrelated changes. Only the lead may stage, commit, push or dispatch CI.

Spawn subagents with separate responsibilities. Give each the two findings,
the current revision, its allowed files and the repository rules.

- **Driver reviewer, read-only.** Trace the pinned NeoPixelBus method, its
  translator and IDF 4.4.7 configuration, install, wait, write and uninstall
  paths. Report ownership at each failure, hidden waits and required cleanup.
  Use this evidence before choosing the implementation.
- **Test author.** Agree on the driver boundary with the lead. Own the isolated
  host harness, fakes and its runner. Demonstrate that a false success is caught.
  Coordinate test registration with the lead. Do not edit production sources.
- **Independent reviewer, read-only.** After integration, give a fresh agent the
  full change against the starting commit and the acceptance cases below.
  Request defects with file/line evidence, an observable consequence and a
  reproducer. Have it check the actual code and tests independently.

The lead owns backend changes, CI integration, documentation, verification and
the final self-audit. Serialize builds sharing a PlatformIO package store.

## Implement the checked lifecycle

1. Trace [engine initialization and teardown](../../src/StatusLed.cpp),
   [the internal interface](../../src/StatusLedBackend.h) and the resource
   checks in [the direct legacy backend](../../src/StatusLedBackendIdf.cpp).
   Keep platform APIs inside the selected backend. Preserve the Arduino 2.x
   guard, opt-in NeoPixelBus selection and IDF5-only component build.
2. Prefer a small backend-owned legacy RMT lifecycle using the pinned
   `NeoGrbFeature` and `NeoEsp32RmtSpeedWs2812x::Translate`. Verify the
   [translator implementation](https://github.com/Makuna/NeoPixelBus/blob/0ce9acd6f71312deff36a06f33319a9f8762bbc8/src/internal/methods/NeoEsp32RmtMethod.cpp)
   links on S2 and S3. An equivalent checked adapter is acceptable. Keep the
   real NeoPixelBus encoder. Avoid its aborting setup and destructor paths.
   Do not patch installed dependencies, redefine SDK macros, suppress checks,
   switch backend identities or rely on preflight alone.
3. Before touching the GPIO or channel, validate pin range and output capability,
   count and TX channel 0..3. Guard any pin-mask shift against invalid input.
   Inspect installed channels and their allocated block ranges, including
   overlaps from a different start channel. Preserve the requirement that
   applications serialize legacy RMT setup and release. A query is no lock.
4. Check every fallible setup step, including `rmt_config`, `rmt_driver_install`
   and `rmt_translator_init`. Use [Status](../../include/StatusLed/Status.h) with
   static messages. Map invalid local values to `INVALID_CONFIG`, conflicting
   ownership to `RESOURCE_BUSY`, explicit `ESP_ERR_NO_MEM` to `OUT_OF_MEMORY`
   and other driver failures to `HARDWARE_FAULT`. Preserve the raw driver code
   in `detail` when one exists. Return success only when fully operational.
5. Track acquired resources per instance. On failure, unwind only this attempt,
   including a routed pin and any proven partial installation. Distinguish an
   existing owner's `ESP_ERR_INVALID_STATE` from a failure after the driver
   allocated a channel object for this attempt.
   Never blank, stop, detach or uninstall another owner's resources. Preserve
   the original failure. The engine destroys a failed backend directly.
   Make rollback, repeated `end()` and destruction safe and allow a later retry.
6. Preserve one RMT block, clock divider 2, the pinned interrupt policy,
   400/850 ns zero, 800/450 ns one and 300 µs reset. Preserve RGB and GRB,
   channel choice and the existing handling of `rmtFullFrameBuffer`. Use fixed,
   instance-owned storage valid until TX completes. Check readiness with zero
   timeout before modifying it. Treat `ESP_ERR_TIMEOUT` from
   `rmt_wait_tx_done(channel, 0)` as busy and coalesce updates. Ensure other
   poll failures reach `show()` and the engine's diagnostics even when
   `canShow()` returns only a boolean. Use `rmt_write_sample(..., false)` or
   equivalent asynchronous submission. Verify the driver's internal semaphore
   assumptions under exclusive ownership. Keep `tick()` bounded and allocation-free.
7. Prefer explicit matrix detachment and output-low on successful release, as
   in the direct RMT backend. Attempt black only when safe. Bound any drain
   waits, including the blank frame, using the existing cleanup budget as a
   reference. Never overwrite in-flight bytes or free storage still being read.
   Handle timeout and failed submission without hanging or aborting. If the
   chosen adapter retains input-mode release, document that exact exception
   in both README locations and verify it. No unconditional second frame is
   required when the bus stays busy.

## Prove the behavior

Keep the existing `native` and `native_max` Unity suites and their registrations
intact. They select the null backend. Add a separate, deterministic host check
that compiles the real engine and NeoPixelBus backend with only
`STATUSLED_BACKEND_NEOPIXELBUS=1`. Fake the RMT and GPIO calls below production
error handling. Record calls, owners, pending buffer contents and timeout
arguments. Isolate fake headers and the test entry point from firmware and other
suites. Register the check in existing CI and document the exact local command.
Run with and without `NDEBUG`. Use checks that remain active in both builds.

| Case | Required observations |
| --- | --- |
| Invalid pin, invalid TX channel, occupied channel, overlapping block | Correct error, no GPIO routing or destructive calls against the owner. A disjoint channel still works. |
| Status query, block query or configuration failure | Non-OK status, original detail, no later setup stages, safe cleanup. |
| Install returns `ESP_ERR_INVALID_STATE` or `ESP_ERR_NO_MEM`, or fails after partial acquisition | Correct mapping in both builds, no abort, no leaked owned resources and no foreign uninstall. |
| Translator setup fails after install | Roll back the acquired driver and pin once. Never submit to an uninitialized translator. |
| Failed first start and subsequent retry | `isInitialized()` stays false after backend failure, last status agrees, repeated cleanup is safe, retry succeeds. Preserve an active instance on common validation rejection. |
| Successful output | Check distinct R/G/B bytes in both orders, first and last pixel, static suppression, busy coalescing and unchanged pending bytes. |
| Poll and send errors | Inject a single non-timeout poll error, then separately a failed submission. Verify `lastOutputStatus()`, raw detail, `outputErrorCount()` and the 100 ms retry. A busy poll alone must leave the count unchanged. |
| Idle shutdown | Use `Ready`, `tick(0)`, complete green, then call `end()`. With a healthy driver require one all-zero submission, a bounded drain and GPIO release in that order. Repeated teardown and destruction must be harmless. |
| Busy or failing shutdown | Call `end()` with green in flight. Script busy then ready, persistent timeout and a failed blank submission. Verify finite waits, safe buffer lifetime and the documented final GPIO request. Permit skipped blanking on timeout. |

Show that the tests fail on the original erroneous path or on a temporary
controlled mutation that returns success after an install error. Remove the
mutation and rerun. Use scripted driver completions, no hardware or real sleeps.

## Verify and finish

Update README **Hardware notes** and **Known limitations**, the backend
description, affected Doxygen and the unreleased CHANGELOG. Describe actual
behavior, ownership, errors and cleanup bounds. Keep the library silent and
framework-neutral outside backend code. No new public controls are needed.

On Windows use the VS Code-managed wrapper exclusively for PlatformIO.
Follow AGENTS.md if it is unavailable. Never install a second Core. Run the
new host check in both modes and the following checks from the repository root.

```powershell
python scripts/generate_version.py check
python scripts/check_text_integrity.py
.\scripts\pio.cmd test -e native -e native_max
.\scripts\pio.cmd run -e cli_esp32s2_neopixelbus -e cli_esp32s3_neopixelbus
git diff --check
```

If shared legacy code changes, also build `cli_esp32s2_idf` and
`cli_esp32s3_idf`. Follow the README on separate package stores. Hardware
smoke tests are optional. Report exactly what was measured.

Audit your own final diff against each row above, including the fake's fidelity
to the pinned driver, negative-test sensitivity, ownership after every early
return, hidden blocking calls, buffer lifetime and GPIO state. Reconcile the
independent review against evidence. Fix confirmed defects and rerun affected
checks. Inspect staged changes and run `git diff --cached --check`.

Commit and push verified work per AGENTS.md. Treat the backend integration as
a major change. Check the push-triggered CI for the exact final commit with
`gh run list --commit <sha>` and `gh run view <run-id>`. Dispatch only if
needed. Follow all jobs to completion, fix failures at their cause, and verify
the final SHA and upstream synchronization. Keep existing checks and triggers.
Do not tag a release.

Report both findings separately with the fix, evidence, residual limits and
any unverified paths. Include test counts, the negative control, target builds,
review outcomes, commits, CI link and final Git status. Identify blocked checks
explicitly and distinguish host observations from electrical measurements.

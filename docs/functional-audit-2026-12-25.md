# StatusLED functional bug audit

2026-12-25 · [`main` at `ca7aaa29ec6a`](https://github.com/janhavelka/StatusLED/commit/ca7aaa29ec6a4259e6b97a222d5341184ed3113d)

**2 open findings** · 1 medium, 1 low

Rechecked 2026-12-26 against `7c3ac6b`. Both cases concern the optional Arduino 2.x NeoPixelBus backend. The shutdown observation used a fake. The cached RMT header matched the [pinned NeoPixelBus source](https://github.com/Makuna/NeoPixelBus/blob/0ce9acd6f71312deff36a06f33319a9f8762bbc8/src/internal/methods/NeoEsp32RmtMethod.h#L521-L585) line for line. Neither result was measured on a board.

## Original review and evidence

Public lifecycle, configuration and animation contracts, engine scheduling and temporary overlays, output retry/coalescing, all three hardware backend implementations, CLI input and state, and host regression coverage.

Reviewed deadline, wraparound, overlay snapshot, error retry, capacity and wire serialization logic and traced RMT submission and teardown. The local package reports NeoPixelBus 2.7.6. Its NeoEsp32RmtMethod.h lines 521-563 wait for the in-flight transfer in the destructor, uninstall the driver, set the pin to input, and wrap RMT initialization calls in `ESP_ERROR_CHECK`. Lines 565-585 submit asynchronously using separate editing and sending buffers. A focused host probe compiled the repository's actual engine and NeoPixelBus wrapper using a minimal fake implementing those asynchronous buffer operations. Ready, tick(0), end() produced one transmission, busy cleared and retained latched RGB (0,255,0). The initialization finding is static source evidence. No hardware exercise or live services.

The native Unity test binary passed all 60 tests with none ignored. It was built directly from the driver and test sources with MinGW GCC 15.1 on Windows.

[`include/StatusLed/StatusLed.h:240-282`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/include/StatusLed/StatusLed.h#L240-L282) · [`include/StatusLed/StatusLed.h:350-366`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/include/StatusLed/StatusLed.h#L350-L366) · [`src/StatusLed.cpp:284-348`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLed.cpp#L284-L348) · [`src/StatusLed.cpp:660-723`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLed.cpp#L660-L723) · [`src/StatusLed.cpp:755-960`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLed.cpp#L755-L960) · [`src/StatusLedBackendIdf.cpp:30-181`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLedBackendIdf.cpp#L30-L181) · [`src/StatusLedBackendIdf5.cpp:188-372`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLedBackendIdf5.cpp#L188-L372) · [`src/StatusLedBackendNeoPixelBus.cpp:37-127`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLedBackendNeoPixelBus.cpp#L37-L127) · [`examples/common/CliParse.h:15-48`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/examples/common/CliParse.h#L15-L48) · [`examples/espidf_basic/main/main.cpp:393-596`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/examples/espidf_basic/main/main.cpp#L393-L596) · [`examples/01_status_led_cli/main.cpp:381-419`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/examples/01_status_led_cli/main.cpp#L381-L419) · [`test/test_status_engine.cpp:1322-1405`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/test/test_status_engine.cpp#L1322-L1405) · [`platformio.ini:195-204`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/platformio.ini#L195-L204)

## 1. Busy NeoPixelBus shutdown can skip blanking and release the data pin as input

**Low** · Blanking is best effort. A busy backend may skip a visible update on shutdown, and the dependency releases the pin as input despite the documented idle state.

[`src/StatusLedBackendNeoPixelBus.cpp:42-46`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLedBackendNeoPixelBus.cpp#L42-L46) · [`src/StatusLedBackendNeoPixelBus.cpp:90-99`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLedBackendNeoPixelBus.cpp#L90-L99) · [`src/StatusLed.cpp:340-348`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLed.cpp#L340-L348) · [`include/StatusLed/StatusLed.h:257-267`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/include/StatusLed/StatusLed.h#L257-L267) · [`README.md:284-285`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/README.md#L284-L285)

**Reproduction** Use the NeoPixelBus backend, set Ready, tick once to submit the green frame, and call end() while that normal asynchronous frame is still in flight.

**Observed behavior** end() clears only the editing buffer and skips Show() because CanShow() is false. The fake retained the green frame with no second submission. In the cached dependency, the destructor waits for the submitted transfer, uninstalls the driver and switches the pin to input. The wrapper does not subsequently drive the pin low.

**Recommended fix** Wait within a finite cleanup budget for the prior submission, send the blank frame, drain it and detach the data pin into low output. Use a backend whose wait and release operations provide bounded, observable behavior.

**Regression test** Drive a fake NeoPixelBus with separate sending and editing buffers and a busy transfer. Call end() immediately after the first non-black tick. Require a second all-zero submission after the first completes and verify the data pin's final output-low state.

## 2. NeoPixelBus initialization can abort when RMT setup fails

**Medium** · On builds where `ESP_ERROR_CHECK` aborts, an RMT setup failure can terminate the application. This requires an error in the optional legacy backend.

[`src/StatusLedBackendNeoPixelBus.cpp:40-46`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLedBackendNeoPixelBus.cpp#L40-L46) · [`src/StatusLedBackendNeoPixelBus.cpp:54-88`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLedBackendNeoPixelBus.cpp#L54-L88) · [`src/StatusLed.cpp:284-337`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLed.cpp#L284-L337) · [`include/StatusLed/StatusLed.h:240-254`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/include/StatusLed/StatusLed.h#L240-L254) · [`platformio.ini:195-204`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/platformio.ini#L195-L204)

**Proposed reproduction** On an Arduino 2.x build with aborting error checks, inject a failing `rmt_driver_install` call while initializing an otherwise valid NeoPixelBus instance.

**Source evidence** The wrapper calls the dependency's void `Begin()`. In the cached `NeoEsp32RmtMethod.h` at lines 560–562, `Initialize()` wraps `rmt_config`, `rmt_driver_install` and `rmt_translator_init` in `ESP_ERROR_CHECK`. An abort there prevents `begin()` from returning a backend error. The [Arduino 2.0.17 S3 SDK](https://github.com/espressif/arduino-esp32/blob/2.0.17/tools/sdk/esp32s3/include/esp_common/include/esp_idf_version.h#L22-L26) uses ESP-IDF 4.4.7. Its [RMT install path](https://github.com/espressif/esp-idf/blob/v4.4.7/components/driver/rmt.c#L1016-L1025) returns `ESP_ERR_INVALID_STATE` when a driver already owns that channel. The [error macro](https://github.com/espressif/esp-idf/blob/v4.4.7/components/esp_common/include/esp_err.h#L102-L122) aborts on this failure when `NDEBUG` is absent. The [S3 SDK defaults](https://github.com/espressif/arduino-esp32/blob/2.0.17/tools/sdk/esp32s3/sdkconfig#L359) enable assertions. The [library documentation](../README.md#L295-L300) tells callers to coordinate channel use.

**Recommended fix** Adapt the dependency's initialization path to propagate install and configuration failures as Status and release only resources acquired by this instance.

**Regression test** Use a backend driver fake with an injected install failure. Assert begin() returns the mapped hardware error without invoking an abort. Check that rollback releases only resources acquired during initialization.

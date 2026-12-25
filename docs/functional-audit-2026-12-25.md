# StatusLED functional bug audit

2026-12-25 · [`main` at `ca7aaa29ec6a`](https://github.com/janhavelka/StatusLED/commit/ca7aaa29ec6a4259e6b97a222d5341184ed3113d)

**2 confirmed functional bugs.**

## Scope and evidence

Public lifecycle, configuration and animation contracts, engine scheduling and temporary overlays, output retry/coalescing, all three hardware backend implementations, CLI input and state, and host regression coverage.

Reviewed deadline, wraparound, overlay snapshot, error retry, capacity and wire serialization logic and traced RMT submission and teardown. Verified the locally retained NeoPixelBus dependency is the exact platformio.ini pin 0ce9acd6f71312deff36a06f33319a9f8762bbc8 (2.7.6). Its NeoEsp32RmtMethod.h lines 521-563 wait for the in-flight transfer in the destructor, uninstall the driver, set the pin to input, and abort on initialization errors. Lines 565-585 submit asynchronously using separate editing and sending buffers. A focused host probe compiled the repository's actual engine and NeoPixelBus wrapper using a minimal fake implementing those asynchronous buffer operations. Ready, tick(0), end() produced one transmission, busy cleared and retained latched RGB (0,255,0). The initialization finding is static source evidence. No hardware exercise or live services.

The native Unity test binary passed all 60 tests with none ignored. It was built directly from the driver and test sources with MinGW GCC 15.1 on Windows.

[`include/StatusLed/StatusLed.h:240-282`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/include/StatusLed/StatusLed.h#L240-L282) · [`include/StatusLed/StatusLed.h:350-366`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/include/StatusLed/StatusLed.h#L350-L366) · [`src/StatusLed.cpp:284-348`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLed.cpp#L284-L348) · [`src/StatusLed.cpp:660-723`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLed.cpp#L660-L723) · [`src/StatusLed.cpp:755-960`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLed.cpp#L755-L960) · [`src/StatusLedBackendIdf.cpp:30-181`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLedBackendIdf.cpp#L30-L181) · [`src/StatusLedBackendIdf5.cpp:188-372`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLedBackendIdf5.cpp#L188-L372) · [`src/StatusLedBackendNeoPixelBus.cpp:37-127`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLedBackendNeoPixelBus.cpp#L37-L127) · [`examples/common/CliParse.h:15-48`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/examples/common/CliParse.h#L15-L48) · [`examples/espidf_basic/main/main.cpp:393-596`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/examples/espidf_basic/main/main.cpp#L393-L596) · [`examples/01_status_led_cli/main.cpp:381-419`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/examples/01_status_led_cli/main.cpp#L381-L419) · [`test/test_status_engine.cpp:1322-1405`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/test/test_status_engine.cpp#L1322-L1405) · [`platformio.ini:195-204`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/platformio.ini#L195-L204)

## 1. NeoPixelBus shutdown leaves a lit strip when a frame is still transmitting

[`src/StatusLedBackendNeoPixelBus.cpp:42-46`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLedBackendNeoPixelBus.cpp#L42-L46) · [`src/StatusLedBackendNeoPixelBus.cpp:90-99`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLedBackendNeoPixelBus.cpp#L90-L99) · [`src/StatusLed.cpp:340-348`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLed.cpp#L340-L348) · [`include/StatusLed/StatusLed.h:257-267`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/include/StatusLed/StatusLed.h#L257-L267) · [`README.md:281-283`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/README.md#L281-L283)

**Reproduction** Use the NeoPixelBus backend, set Ready, tick once to submit the green frame, and call end() while that normal asynchronous frame is still in flight.

**Observed behavior** end() clears only the editing buffer and skips Show() because CanShow() is false. The pinned NeoPixelBus destructor waits for the already submitted green frame and releases the driver. The LED remains green after clean shutdown, and the dependency leaves the data pin as an input despite the documented driven-low idle state.

**Recommended fix** Wait within a finite cleanup budget for the prior submission, send the blank frame, drain it and detach the data pin into low output. Use a backend whose wait and release operations provide bounded, observable behavior.

**Regression test** Drive a fake NeoPixelBus with separate sending and editing buffers and a busy transfer. Call end() immediately after the first non-black tick. Require a second all-zero submission after the first completes and verify the data pin's final output-low state.

## 2. NeoPixelBus initialization aborts on an occupied RMT channel

[`src/StatusLedBackendNeoPixelBus.cpp:40-46`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLedBackendNeoPixelBus.cpp#L40-L46) · [`src/StatusLedBackendNeoPixelBus.cpp:54-88`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLedBackendNeoPixelBus.cpp#L54-L88) · [`src/StatusLed.cpp:284-337`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/src/StatusLed.cpp#L284-L337) · [`include/StatusLed/StatusLed.h:240-254`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/include/StatusLed/StatusLed.h#L240-L254) · [`platformio.ini:195-204`](https://github.com/janhavelka/StatusLED/blob/ca7aaa29ec6a4259e6b97a222d5341184ed3113d/platformio.ini#L195-L204)

**Reproduction** On the supported Arduino core 2.x NeoPixelBus backend, initialize one RMT consumer on channel 0, then begin a StatusLed instance configured with channel 0, a valid output pin and one LED.

**Observed behavior** The wrapper validates the channel number but does not check ownership. It calls the pinned dependency's void Begin(), whose Initialize() invokes ESP_ERROR_CHECK(rmt_driver_install(...)). An already installed legacy RMT channel returns ESP_ERR_INVALID_STATE. This aborts the application through ESP_ERROR_CHECK instead of returning a resource/backend error to the caller. The same initialization path aborts for other driver setup failures.

**Recommended fix** Preflight channel ownership and pin validity before touching the RMT registers. Replace or adapt the dependency's aborting initialization path to propagate install and configuration failures as Status and release only resources acquired by this instance.

**Regression test** Use a backend driver fake with an installed channel and an injected install failure. Assert begin() returns RESOURCE_BUSY or the mapped hardware error without invoking an abort, and verify that the existing RMT owner is preserved.

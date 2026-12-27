"""Exercise the actual NeoPixelBus backend against scripted host driver calls."""

import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
TEST = ROOT / "scripts" / "neopixelbus_test"


def main() -> None:
    with tempfile.TemporaryDirectory(prefix="statusled-neo-") as work:
        binary = Path(work) / ("test.exe" if os.name == "nt" else "test")
        for mode, flags in (("checks enabled", ["-UNDEBUG"]), ("NDEBUG", ["-DNDEBUG"])):
            print(f"NeoPixelBus host tests ({mode})", flush=True)
            subprocess.run(
                [
                    "g++", "-std=gnu++11", "-Wall", "-Wextra", *flags,
                    "-DSTATUSLED_BACKEND_NEOPIXELBUS=1",
                    "-Iinclude", "-I", str(TEST),
                    "src/StatusLed.cpp", "src/StatusLedBackendNeoPixelBus.cpp",
                    str(TEST / "main.cpp"), "-o", str(binary),
                ],
                cwd=ROOT, check=True,
            )
            subprocess.run([str(binary)], check=True, timeout=15)


if __name__ == "__main__":
    main()

"""The FM-1 build is freestanding: no libc but firmware/src/libc.c. The host tests link a full libc, so a call to a
routine libc.c lacks (memmove: CI 34470b7; strlen: CI 2dfa206) passed every local test and failed only CI's link.
This compiles composer.c (the unity build: every source) to LLVM IR for a 32-bit freestanding target and asserts
every function it calls is defined: in the sources, in the start-up assembly (isr_*), or an LLVM intrinsic whose
libc routine libc.c has."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

APP = Path(__file__).resolve().parents[2]
ASM = {"isr_alnk0", "isr_timer5"}                               # (firmware/hal/fm1_isr.S)
LIBC = {"memcpy", "memmove", "memset"}                          # (what llvm.mem* become; libc.c defines each)


def test_freestanding_firmware_calls_nothing_libc_c_lacks(tmp_path):
    clang = shutil.which("clang")
    if not clang:
        pytest.skip("needs clang")
    ll = tmp_path / "c.ll"
    r = subprocess.run([clang, "--target=thumbv7em-none-eabi", "-Os", "-ffunction-sections", "-fno-builtin", "-w",
                        "-ffreestanding", "-Ifirmware/hal", "-Ifirmware/src", "-Ifirmware/gen", "-Iengines",
                        '-DFELUCCA_ID="x"', '-DAPP_VER="0.0"', "-S", "-emit-llvm", "firmware/src/composer.c", "-o", str(ll)],
                       cwd=APP, capture_output=True, text=True)
    assert r.returncode == 0, r.stderr[-1500:]
    ext = set(re.findall(r"^declare [^@]*@([A-Za-z_][A-Za-z_.0-9]*)", ll.read_text(), re.M))
    libc = (APP / "firmware/src/libc.c").read_text()
    for name in LIBC:
        assert re.search(rf"\b{name}\(", libc), f"libc.c lost {name}"
    missing = sorted(n for n in ext if not n.startswith("llvm.") and n not in ASM)
    assert not missing, f"called but not in libc.c (add it there): {missing}"
    odd = sorted(n for n in ext if n.startswith("llvm.mem") and n.split(".")[1] not in LIBC)
    assert not odd, odd

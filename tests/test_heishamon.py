#!/usr/bin/env python3
"""Compile and test the actual shared HeishaMon model, without firmware or a broker."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="aquarea-heishamon-") as temporary:
    binary = Path(temporary) / "test_heishamon"
    subprocess.run([
        *shlex.split(os.environ.get("HOST_CC", "cc")),
        "-std=c11", "-Wall", "-Wextra", "-Werror", "-pthread",
        "-I", str(root / "main"), str(root / "main/panel_heishamon.c"),
        str(root / "tests/test_heishamon.c"), "-lm", "-o", str(binary),
    ], check=True)
    subprocess.run([str(binary)], check=True, timeout=10)

    subprocess.run([
        *shlex.split(os.environ.get("HOST_CC", "cc")),
        "-std=c11", "-Wall", "-Wextra", "-Werror", "-pthread",
        "-I", str(root / "main"), str(root / "main/panel_heishamon.c"),
        str(root / "main/panel_switchbot.c"), str(root / "tests/test_switchbot.c"),
        "-lm", "-o", str(binary),
    ], check=True)
    subprocess.run([str(binary)], check=True, timeout=10)

    # Model a sleeping tablet without requiring an Android device. The regular
    # monotonic clock stands still while the boot clock advances ten minutes.
    source = Path(temporary) / "suspend.c"
    source.write_text(r'''
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <time.h>
#include "panel_heishamon.h"
#ifndef CLOCK_BOOTTIME
#define CLOCK_BOOTTIME 999
#endif
static int asleep;
static int test_clock(clockid_t id, struct timespec *value) {
    value->tv_sec = 10 + (id == CLOCK_BOOTTIME ? asleep : 0);
    value->tv_nsec = 0;
    return 0;
}
#define clock_gettime test_clock
#define __ANDROID__ 1
#include "panel_time.h"
int main(void) {
    panel_hm_snapshot_t view;
    assert(panel_heishamon_configure("pump", PANEL_HEISHAMON_DEFAULT_STALE_MS));
    uint64_t before = panel_now_ms();
    assert(panel_heishamon_receive("pump/main/Main_Outlet_Temp", "32", 2, before));
    panel_heishamon_snapshot(before, &view);
    assert(view.fields[PANEL_HM_FLOW_TEMP].known);
    asleep = 600;
    assert(panel_now_ms() == before + 600000);
    panel_heishamon_snapshot(panel_now_ms(), &view);
    assert(!view.fields[PANEL_HM_FLOW_TEMP].known);
    return 0;
}
''')
    subprocess.run([
        *shlex.split(os.environ.get("HOST_CC", "cc")),
        "-std=c11", "-Wall", "-Wextra", "-Werror", "-pthread",
        "-I", str(root / "main"), str(root / "main/panel_heishamon.c"),
        str(source), "-lm", "-o", str(binary),
    ], check=True)
    subprocess.run([str(binary)], check=True, timeout=10)
    print("Android suspend and reading expiry passed.")

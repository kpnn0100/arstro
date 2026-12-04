#!/usr/bin/env python3
"""The instruments' integration checks: for each instrument named, its <name>/tests/integration_checks.py (a CHECKS list
of (name, fn(binpath))), measured from what `instrument_render` writes — the math of its dsp/README.md, worked out in
Python. Usage: integration.py <instrument_render> <name>…"""
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "core", "DigitalSignalProcessing", "tests"))
sys.path.insert(0, HERE)
from helpers import Failure  # noqa: E402


def main():
    binpath, names = sys.argv[1], sys.argv[2:]
    run = failed = 0
    for name in names:
        path = os.path.join(HERE, "..", name, "tests", "integration_checks.py")
        if not os.path.exists(path):
            continue
        spec = importlib.util.spec_from_file_location(f"{name}_integration", path)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        for title, fn in mod.CHECKS:
            run += 1
            try:
                print(f"[PASS] {name}: {title} ({fn(binpath)})")
            except Failure as e:
                failed += 1
                print(f"[FAIL] {name}: {title}: {e}")
            except Exception as e:  # noqa
                failed += 1
                print(f"[FAIL] {name}: {title}: unexpected {type(e).__name__}: {e}")
    print(f"\n{run} checks, {failed} failed")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())

"""Minimal pytest-free runner:  python -m hil.tests.run_local   (from the repo root)."""
import importlib
import pkgutil
import sys
import traceback


def main():
    import hil.tests as pkg
    total = failed = 0
    for m in sorted(pkgutil.iter_modules(pkg.__path__), key=lambda x: x.name):
        if not m.name.startswith("test_"):
            continue
        mod = importlib.import_module(f"hil.tests.{m.name}")
        for name in sorted(dir(mod)):
            fn = getattr(mod, name)
            if name.startswith("test_") and callable(fn):
                total += 1
                try:
                    fn()
                except Exception:
                    failed += 1
                    print(f"FAIL {m.name}.{name}")
                    traceback.print_exc()
    print(f"{total} tests, {failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

"""Replay every operation boundary with fresh RAM and fresh FlashDB caches."""
from pathlib import Path
from subprocess import check_output, run
from sys import argv
from tempfile import TemporaryDirectory

cases = ("first-kv", "first-ts", "first-settings", "edit", "schema", "rebuild-kv",
         "rebuild-ts", "add", "remove", "sensor", "append", "rollover", "gc",
         "clear-kv", "clear-ts")
total = 0
failures = []
with TemporaryDirectory() as folder:
    image = Path(folder) / "flash.bin"
    for exe in argv[1:]:
        for case in cases:
            args = [Path(exe).resolve(), case, image]
            count = int(check_output(args, text=True).splitlines()[-1])
            for index in range(count):
                if run([*args, str(index)]).returncode:
                    failures.append((exe, case, index))
                    break
                total += 1
if failures:
    raise SystemExit(str(failures))
print(f"Power loss tests passed, {total} cold starts")

#!/bin/sh
# The gate prove reruns per mutant (PROVE_MUTANT_GATE='sh tests/mutant_gate.sh {tests}'): only the story's own tests,
# C (tests/*_test.c), pytest (tools/tests/*.py) and the engine's Rust tests (*_tests.rs). The full gate (check.sh) still
# runs once per close; a story listing none of these falls back to it.
set -eu
cd "$(dirname "$0")/.."
PY=${PY:-}
if [ -z "$PY" ]; then
    if [ -x ../.venv/bin/python ]; then PY=../.venv/bin/python; else PY=python3; fi
fi
[ -d "$HOME/.cargo/bin" ] && PATH="$HOME/.cargo/bin:$PATH" && export PATH
py=""; ran=0
for f in "$@"; do
    case "$f" in
        tests/*_test.c)
            [ -f "$f" ] || continue
            n=$(basename "$f" .c); mkdir -p build/unit
            cc -O1 -g -Wall -Werror -Wno-unused-function $(sh tests/sanflags.sh) -Ifirmware/src -Ifirmware/gen -Ifirmware/hal -Iengines -o "build/unit/$n" "$f" -lm
            "build/unit/$n" > "build/unit/$n.log" 2>&1 || { tail -n 20 "build/unit/$n.log"; exit 1; }
            ran=1 ;;
        tools/tests/*.py) [ -f "$f" ] && py="$py $f" ;;
        studio/engine/*_tests.rs)
            cargo test -q --release -p studio --manifest-path studio/engine/Cargo.toml --lib > build/mutant-cargo.log 2>&1 || { tail -n 30 build/mutant-cargo.log; exit 1; }
            ran=1 ;;
    esac
done
if [ -n "$py" ]; then
    # shellcheck disable=SC2086
    "$PY" -m pytest -q -x -p no:cacheprovider $py > build/mutant-pytest.log 2>&1 || { tail -n 30 build/mutant-pytest.log; exit 1; }
    ran=1
fi
[ "$ran" = 1 ] || exec sh check.sh

#!/usr/bin/env bash
# Trust gates: cheap honesty checks that keep docs and tests from lying.
#   1. No NET_PROTO equality assert in a test suite: it can never pass
#      after the next protocol bump. Assert the handshake, or a >= floor.
#   2. Every "protocol **NN**" in README.md must equal NET_PROTO in
#      src/net.h, and the current number must appear at least once.
# Run from the repo root:  bash tools/trust-gates.sh
# CI: add a job that runs this script (see PR description; the Muse
# GitHub App cannot write .github/workflows, so that step is manual).
set -u
cd "$(dirname "$0")/.." || exit 1
fail=0
if grep -rnE 'NET_PROTO[[:space:]]*==' src --include='*_test.cpp'; then
    echo 'ERROR: NET_PROTO equality assert in a test file; assert the handshake or a >= floor instead'
    fail=1
fi
proto=$(grep -oE 'NET_PROTO = [0-9]+' src/net.h | grep -oE '[0-9]+' | head -1)
echo "src/net.h NET_PROTO=$proto"
for n in $(grep -oE 'protocol \*\*[0-9]+\*\*' README.md | grep -oE '[0-9]+' | sort -u); do
    if [ "$n" != "$proto" ]; then echo "ERROR: README says protocol $n, net.h says $proto"; fail=1; fi
done
grep -q "protocol \*\*$proto\*\*" README.md || { echo "ERROR: README never states the current protocol $proto"; fail=1; }
[ "$fail" -eq 0 ] && echo 'trust gates: OK'
exit "$fail"

#!/usr/bin/env bash
# E2E tests for mwaeckerlin/pico-httpd: start the servers, run the Python
# client in the same network, clean up. A failed build, a failed start or a
# failed client stops the run with its exit status; the stack starts only from
# the images this run has built. The stack belongs to the checkout (tests/stack.sh).
# Usage: bash tests/run-e2e.sh
set -euo pipefail

cd "$(dirname "$0")/.."
source tests/stack.sh
stack_use pico-httpd-e2e
BASE=(docker compose -f tests/docker-compose.yml)
COMPOSE=("${BASE[@]}" --profile tester)

stack_down || exit 1
# the stack is removed at the end, also when the run failed; a removal that
# fails fails a successful run
trap stack_exit EXIT
"${BASE[@]}" build --quiet
"${COMPOSE[@]}" build --quiet tester
"${BASE[@]}" up -d --no-build --pull never pico-httpd pico-prefix pico-noenv pico-limits pico-large-limit pico-variables
EXIT=0
"${COMPOSE[@]}" run --rm tester || EXIT=$?
if [[ ${EXIT} -ne 0 ]]; then
    echo "==> server logs:"
    "${BASE[@]}" logs 2>&1 | tail -80
fi
exit ${EXIT}

#!/usr/bin/env bash
# E2E tests for mwaeckerlin/pico-httpd: start the servers, run the Python
# client in the same network, clean up.
# Usage: bash tests/run-e2e.sh
set -uo pipefail

cd "$(dirname "$0")/.."
COMPOSE="tests/docker-compose.yml"

cleanup() {
    docker compose -f "$COMPOSE" --profile tester down -v --remove-orphans > /dev/null 2>&1 || true
}
trap cleanup EXIT

cleanup
docker compose -f "$COMPOSE" build --quiet
docker compose -f "$COMPOSE" --profile tester build --quiet tester
docker compose -f "$COMPOSE" up -d pico-httpd pico-prefix pico-noenv pico-limits pico-variables > /dev/null 2>&1
EXIT=0
docker compose -f "$COMPOSE" run --rm tester || EXIT=$?
if [[ ${EXIT} -ne 0 ]]; then
    echo "==> server logs:"
    docker compose -f "$COMPOSE" logs 2>&1 | tail -80
fi
exit ${EXIT}

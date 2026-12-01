#!/usr/bin/env bash
# Runner contract: tests/run-e2e.sh stops on a failed build, a failed start
# and a failed client, and gives the exit status of the failing step. A fake
# docker first in the PATH records the calls, so no image is built and no
# container started.
#
# Usage: tests/runner-contract.sh [runner]

set -uo pipefail
cd "$(dirname "$0")/.."

RUNNER="${1:-tests/run-e2e.sh}"
PASS=0
FAIL=0
declare -a FAILED_NAMES

_pass() { PASS=$((PASS + 1)); echo "  PASS  $1"; }
_fail() { FAIL=$((FAIL + 1)); FAILED_NAMES+=("$1"); echo "  FAIL  $1: $2"; }

WORK=$(mktemp -d)
trap 'rm -rf "${WORK}"' EXIT
mkdir "${WORK}/bin"
cat > "${WORK}/bin/docker" <<'EOF'
#!/bin/sh
echo "$*" >> "${FAKE_LOG}"
step=
for argument in "$@"; do
    case "${argument}" in
        build|up|run) step="${argument}" ;;
    esac
done
if [ -n "${step}" ] && [ "${step}" = "${FAIL_STEP:-}" ]; then
    exit "${FAIL_CODE:-1}"
fi
exit 0
EOF
chmod +x "${WORK}/bin/docker"

# runs the runner with the fake docker; sets STATUS and LOG
_run() {
    : > "${WORK}/log"
    env PATH="${WORK}/bin:${PATH}" FAKE_LOG="${WORK}/log" FAIL_STEP="${1:-}" FAIL_CODE="${2:-1}" \
        bash "${RUNNER}" > /dev/null 2>&1
    STATUS=$?
    LOG=$(< "${WORK}/log")
}

echo "==> Runner contract: ${RUNNER}"

_run build
if [[ "${STATUS}" -ne 0 && "${LOG}" != *" up "* && "${LOG}" != *" run "* ]]; then
    _pass "failed_build_stops_the_run"
else
    _fail "failed_build_stops_the_run" "exit ${STATUS}, calls: ${LOG//$'\n'/ | }"
fi

_run up
if [[ "${STATUS}" -ne 0 && "${LOG}" != *" run "* ]]; then
    _pass "failed_start_stops_the_run"
else
    _fail "failed_start_stops_the_run" "exit ${STATUS}, calls: ${LOG//$'\n'/ | }"
fi

_run run 7
if [[ "${STATUS}" -eq 7 ]]; then
    _pass "failed_client_gives_its_exit_status"
else
    _fail "failed_client_gives_its_exit_status" "exit ${STATUS}, expected 7"
fi

_run
if [[ "${STATUS}" -eq 0 && "${LOG}" == *" run --rm tester"* ]]; then
    _pass "successful_steps_run_the_client"
else
    _fail "successful_steps_run_the_client" "exit ${STATUS}, calls: ${LOG//$'\n'/ | }"
fi

echo ""
echo "==> Runner contract results: ${PASS} passed, ${FAIL} failed"
if [[ ${FAIL} -gt 0 ]]; then
    echo "==> Failed contracts: ${FAILED_NAMES[*]}"
    exit 1
fi

#!/usr/bin/env bash
# Options contract: the command line options of the server, measured on the
# built image. `--pull=never` keeps docker from silently pulling a stale image
# when the local build is missing.
#
# Usage: tests/options-contract.sh IMAGE

set -uo pipefail

IMAGE="${1:?usage: tests/options-contract.sh IMAGE}"

PASS=0
FAIL=0
declare -a FAILED_NAMES

_pass() { PASS=$((PASS + 1)); echo "  PASS  $1"; }
_fail() { FAIL=$((FAIL + 1)); FAILED_NAMES+=("$1"); echo "  FAIL  $1: $2"; }

echo "==> Options contract: command line of pico-httpd"

if ! docker image inspect "${IMAGE}" > /dev/null 2>&1; then
    _fail "${IMAGE}_image_exists" "image not built — run 'npm run build' first"
else
    HELP=$(docker run --rm --pull=never "${IMAGE}" --help 2>&1)
    if [[ $? -eq 0 && "${HELP}" == *"Usage:"* && "${HELP}" == *"--prefix"* && "${HELP}" == *"--timeout"* ]]; then
        _pass "help_lists_the_options"
    else
        _fail "help_lists_the_options" "${HELP}"
    fi

    CURRENT=$(docker run --rm --pull=never -e APP_URL=x "${IMAGE}" --port 9000 -p /settings -e APP_URL -l 4096 -t 30 -c 2>&1)
    if [[ "${CURRENT}" == *"port:   9000"* && "${CURRENT}" == *"root:   /app"* && "${CURRENT}" == *"prefix: /settings"* \
          && "${CURRENT}" == *"env:    APP_URL"* && "${CURRENT}" == *"limit:  4096"* && "${CURRENT}" == *"timeout: 30"* ]]; then
        _pass "current_prints_the_configuration"
    else
        _fail "current_prints_the_configuration" "${CURRENT}"
    fi

    # without -e no variable is listed, also when the container has one
    DEFAULTS=$(docker run --rm --pull=never -e APP_SECRET=x "${IMAGE}" -c 2>&1)
    if [[ "${DEFAULTS}" == *"port:   8080"* && "${DEFAULTS}" == *"prefix: /env"* && "${DEFAULTS}" == *$'env:    \nlimit:  0'* \
          && "${DEFAULTS}" == *"timeout: 0"* && "${DEFAULTS}" != *"APP_SECRET"* ]]; then
        _pass "current_prints_the_defaults"
    else
        _fail "current_prints_the_defaults" "${DEFAULTS}"
    fi

    UNKNOWN=$(docker run --rm --pull=never "${IMAGE}" --bogus 2>&1)
    CODE=$?
    if [[ ${CODE} -eq 1 && "${UNKNOWN}" == *"Unknown option: --bogus"* ]]; then
        _pass "unknown_option_stops_the_server"
    else
        _fail "unknown_option_stops_the_server" "exit ${CODE}: ${UNKNOWN}"
    fi

    MISSING=$(docker run --rm --pull=never "${IMAGE}" --port 2>&1)
    CODE=$?
    if [[ ${CODE} -eq 1 && "${MISSING}" == *"Missing value for option: --port"* ]]; then
        _pass "missing_value_stops_the_server"
    else
        _fail "missing_value_stops_the_server" "exit ${CODE}: ${MISSING}"
    fi

    for VALUE in abc 0 65536 -1; do
        INVALID=$(docker run --rm --pull=never "${IMAGE}" --port "${VALUE}" -c 2>&1)
        CODE=$?
        if [[ ${CODE} -eq 1 && "${INVALID}" == *"Invalid value for option --port: ${VALUE}"* ]]; then
            _pass "invalid_port_${VALUE}_stops_the_server"
        else
            _fail "invalid_port_${VALUE}_stops_the_server" "exit ${CODE}: ${INVALID}"
        fi
    done

    INVALID=$(docker run --rm --pull=never "${IMAGE}" -t 2s -c 2>&1)
    CODE=$?
    if [[ ${CODE} -eq 1 && "${INVALID}" == *"Invalid value for option -t: 2s"* ]]; then
        _pass "invalid_timeout_stops_the_server"
    else
        _fail "invalid_timeout_stops_the_server" "exit ${CODE}: ${INVALID}"
    fi
fi

echo ""
echo "==> Options contract results: ${PASS} passed, ${FAIL} failed"
if [[ ${FAIL} -gt 0 ]]; then
    echo "==> Failed contracts: ${FAILED_NAMES[*]}"
    exit 1
fi

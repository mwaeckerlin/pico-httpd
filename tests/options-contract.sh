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

    # the lines of -e and -l as pico-httpd.cxx prints them, each a whole line
    ENV_LINE='    -e, --env <env1,env2,...> allowed variables (default ENV_LIST; first -e replaces it; later -e keeps common names) [ENV_LIST]'
    LIMIT_LINE='    -l, --limit <bytes>       max header bytes (0 uses the 1MB default; positive values set the header limit) [HEADER_LIMIT]'
    if [[ "${HELP}" == *$'\n'"${ENV_LINE}"$'\n'* && "${HELP}" == *$'\n'"${LIMIT_LINE}"$'\n'* ]]; then
        _pass "help_explains_the_env_and_limit_options"
    else
        _fail "help_explains_the_env_and_limit_options" "${HELP}"
    fi

    # a second -e keeps the names that both lists name and drops the others
    NARROWED=$(docker run --rm --pull=never -e APP_A=a -e APP_B=b -e APP_C=c "${IMAGE}" -e APP_A,APP_B -e APP_B,APP_C -c 2>&1)
    CODE=$?
    if [[ ${CODE} -eq 0 && "${NARROWED}" == *$'env:    APP_B\nlimit:'* ]]; then
        _pass "second_env_option_keeps_a_name_of_both_lists"
    else
        _fail "second_env_option_keeps_a_name_of_both_lists" "exit ${CODE}: ${NARROWED}"
    fi
    if [[ ${CODE} -eq 0 && "${NARROWED}" == *"env:"* && "${NARROWED}" != *"APP_A"* ]]; then
        _pass "second_env_option_drops_a_name_of_the_first_list_only"
    else
        _fail "second_env_option_drops_a_name_of_the_first_list_only" "exit ${CODE}: ${NARROWED}"
    fi

    # a positive header limit above the 1MB fallback is taken as given
    LARGE=$(docker run --rm --pull=never "${IMAGE}" -l 2097152 -c 2>&1)
    CODE=$?
    if [[ ${CODE} -eq 0 && "${LARGE}" == *$'limit:  2097152\n'* ]]; then
        _pass "limit_above_1_mb_is_accepted"
    else
        _fail "limit_above_1_mb_is_accepted" "exit ${CODE}: ${LARGE}"
    fi

    CURRENT=$(docker run --rm --pull=never -e APP_URL=x "${IMAGE}" --port 9000 -p /settings -e APP_URL -l 4096 -t 30 -c 2>&1)
    CODE=$?
    if [[ ${CODE} -eq 0 && "${CURRENT}" == *"port:   9000"* && "${CURRENT}" == *"root:   /app"* && "${CURRENT}" == *"prefix: /settings"* \
          && "${CURRENT}" == *"env:    APP_URL"* && "${CURRENT}" == *"limit:  4096"* && "${CURRENT}" == *"timeout: 30"* ]]; then
        _pass "current_prints_the_configuration"
    else
        _fail "current_prints_the_configuration" "exit ${CODE}: ${CURRENT}"
    fi

    # without -e no variable is listed, also when the container has one
    DEFAULTS=$(docker run --rm --pull=never -e APP_SECRET=x "${IMAGE}" -c 2>&1)
    CODE=$?
    if [[ ${CODE} -eq 0 && "${DEFAULTS}" == *"port:   8080"* && "${DEFAULTS}" == *"prefix: /env"* && "${DEFAULTS}" == *$'env:    \nlimit:  0'* \
          && "${DEFAULTS}" == *"timeout: 0"* && "${DEFAULTS}" != *"APP_SECRET"* ]]; then
        _pass "current_prints_the_defaults"
    else
        _fail "current_prints_the_defaults" "exit ${CODE}: ${DEFAULTS}"
    fi

    # every option takes its default from an environment variable
    VARIABLES=(-e PORT=9001 -e ROOT=/srv -e ENV_PREFIX=/cfg -e ENV_LIST=APP_URL -e APP_URL=x -e OTHER=y
               -e HEADER_LIMIT=2048 -e TIMEOUT=5)
    # and an option wins over its variable, -e replaces the list of ENV_LIST
    FROM_ENV=$(docker run --rm --pull=never "${VARIABLES[@]}" "${IMAGE}" -c 2>&1)
    CODE=$?
    OVERRIDE=$(docker run --rm --pull=never "${VARIABLES[@]}" "${IMAGE}" --port 9002 -r /www -p /p -e OTHER -l 100 -t 7 -c 2>&1)
    CODE_OVERRIDE=$?
    if [[ ${CODE} -eq 0 && ${CODE_OVERRIDE} -eq 0 && "${FROM_ENV}" == *"port:   9001"* && "${FROM_ENV}" == *"root:   /srv"* && "${FROM_ENV}" == *"prefix: /cfg"* \
          && "${FROM_ENV}" == *$'env:    APP_URL\nlimit:  2048'* && "${FROM_ENV}" == *"timeout: 5"* \
          && "${OVERRIDE}" == *"port:   9002"* && "${OVERRIDE}" == *"root:   /www"* && "${OVERRIDE}" == *"prefix: /p"* \
          && "${OVERRIDE}" == *$'env:    OTHER\nlimit:  100'* && "${OVERRIDE}" == *"timeout: 7"* ]]; then
        _pass "variables_set_the_defaults_options_win"
    else
        _fail "variables_set_the_defaults_options_win" "exit ${CODE} / ${CODE_OVERRIDE}: ${FROM_ENV} / ${OVERRIDE}"
    fi

    # an empty ENV_PREFIX switches /env off like -p '', an empty PORT takes the default
    EMPTY=$(docker run --rm --pull=never -e ENV_PREFIX= -e PORT= "${IMAGE}" -c 2>&1)
    CODE=$?
    if [[ ${CODE} -eq 0 && "${EMPTY}" == *$'prefix: \nenv:'* && "${EMPTY}" == *"port:   8080"* ]]; then
        _pass "empty_variables"
    else
        _fail "empty_variables" "exit ${CODE}: ${EMPTY}"
    fi

    for SETTING in PORT=abc HEADER_LIMIT=-1 TIMEOUT=abc; do
        INVALID=$(docker run --rm --pull=never -e "${SETTING}" "${IMAGE}" -c 2>&1)
        CODE=$?
        if [[ ${CODE} -eq 1 && "${INVALID}" == *"Invalid value for variable ${SETTING%%=*}: ${SETTING#*=}"* ]]; then
            _pass "invalid_${SETTING%%=*}_stops_the_server"
        else
            _fail "invalid_${SETTING%%=*}_stops_the_server" "exit ${CODE}: ${INVALID}"
        fi
    done

    # an option replaces an invalid variable, the other variables stay in effect,
    # and -r replaces the ROOT of the image
    WINS=$(docker run --rm --pull=never -e PORT=abc -e HEADER_LIMIT=4096 "${IMAGE}" --port 9003 -r /www -c 2>&1)
    CODE=$?
    if [[ ${CODE} -eq 0 && "${WINS}" == *"port:   9003"* && "${WINS}" == *"root:   /www"* && "${WINS}" == *"limit:  4096"* ]]; then
        _pass "option_replaces_invalid_variable"
    else
        _fail "option_replaces_invalid_variable" "exit ${CODE}: ${WINS}"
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

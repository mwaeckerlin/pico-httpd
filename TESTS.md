# Tests

Register of all tests, sorted by the [FEATURES.md](FEATURES.md) number each test covers. `npm test` runs everything. The guard `tests/docs-contract.sh` checks unique feature numbers and feature references, and scans Python files under `tests/e2e` for skip and xfail markers.

## E2E (`tests/e2e/test_http.py` in `tests/docker-compose.yml`)

The stack serves the files of `tests/e2e/app` and a generated file `big.bin` of 8MB from a volume. Its six servers use the defaults with three listed variables and no `-l`, another prefix, an empty prefix, a header limit with a timeout and without `-e`, a larger header limit of `2097152` bytes, and configuration through environment variables alone.

- **F1** serves_index_html, serves_style_css, serves_app_js, serves_data_json, serves_icon_svg, serves_notes_txt — each file arrives with the content type of its extension, `image/svg+xml` for `.svg`, `text/plain` for `.txt`.
- **F1** root_serves_index_html, directory_serves_its_index_html — `/` and `/sub/` deliver the `index.html` of their directory.
- **F1** directory_without_slash_redirects — `/sub` answers 301 with `Location: /sub/` (regression: the directory itself was read and answered 200 with an empty body).
- **F1** redirect_stays_on_the_host — `//evil.example/..%2f.` answers 301 with a `Location` that starts with a single `/`, so the browser stays on the host.
- **F1** query_string_is_ignored, percent_encoded_path_is_decoded — `/index.html?v=1` and `/%69ndex.html` deliver `index.html` (regression: both answered 404).
- **F1** large_file_arrives_complete — `big.bin` arrives with all 8MB.
- **F1** slow_request_waits_for_its_end — on a server without `-t`, a request sent in two parts half a second apart is answered 200 (regression: the server waited one millisecond and answered the first part, here 404 for `/index`).
- **F1** parallel_clients_served — three requests are answered while another client holds a connection.
- **F1** leaving_clients_keep_the_server_running — five clients that close their connection while `big.bin` is sent leave the server answering 200; the server `pico-httpd` runs with `init: true`, below PID 1, as in a deployment with an init process (regression: the write to the closed connection raised SIGPIPE and ended the server; as PID 1 the kernel spares it).
- **F2** env_answers_json, env_carries_the_listed_variables — `/env` answers JSON with exactly the variables of `-e`, a value with quotes and a backslash and a value with a line break and a tab intact (regression: the line break made the answer invalid JSON).
- **F2** prefix_moves_the_environment, prefix_frees_the_default_path, empty_prefix_serves_no_environment — `-p /settings` answers there and `/env` is a missing file; `-p ''` answers `/env` with 404.
- **F2** env_without_list_answers_empty_object — `pico-limits`, started without an `ENV_LIST` or `-e` allowlist and with `APP_SECRET`, returns 200 `application/json` with `{}` and excludes the secret. The environment-only service verifies `ENV_LIST` separately under F10.
- **F3** post_answers_501 — a `POST` answers 501.
- **F3** malformed_request_answers_400 — the request line `GARBAGE` answers 400 (regression: 501).
- **F3** post_with_body_receives_its_501 — a `POST` with a body of 256kB receives its 501 (regression: the server closed with the body unread, and the reset of the kernel destroyed the answer).
- **F4** missing_file_answers_404, path_outside_root_answers_403 — a missing file answers 404, `/../../etc/passwd` answers 403 without the content of the file.
- **F4** encoded_path_outside_root_answers_403 — `/%2e%2e/%2e%2e/etc/passwd` answers 403 without the content of the file.
- **F4** error_answer_carries_no_request_text — the 404 for `/<script>alert(1)</script>.html` contains no `<script>` (regression: the status line and the HTML body repeated the path).
- **F5** header_limit_answers_431 — a request of more than 200 bytes answers 431 on a server with `-l 200`.
- **F5** body_received_with_header_is_not_counted_against_header_limit — a `POST` with a header of less than 200 bytes and a body of 300 bytes in the same packet answers 501 on a server with `-l 200` (regression: header and body together exceeded the limit and answered 431).
- **F5** unlimited_request_is_capped_at_1_mb — on `pico-httpd` with the default `-l 0`, a header of 1MB less 1kB receives 200 and one of 1MB plus 1kB receives 431. This verifies the zero-value fallback, not a ceiling on positive configured limits.
- **F5** header_between_1_mb_and_a_larger_limit_is_served, header_above_a_limit_larger_than_1_mb_answers_431 — on `pico-large-limit` with `-l 2097152`, a header of 1MB plus 1kB receives 200 and one of 2MB plus 1kB receives 431.
- **F5** incomplete_request_answers_408 — a request without its end answers 408 after the two seconds of `-t 2`.
- **F5** complete_request_answered_before_the_timeout — a complete request on the same server answers 200 in less than 1.5 seconds (regression: the server read until the timeout and answered every request 408).
- **F10** variables_set_port_and_root, variables_set_prefix_and_list, variables_set_the_header_limit — the server `pico-variables`, started without options and with `PORT=8081`, `ROOT=/app/sub`, `ENV_PREFIX=/settings`, `ENV_LIST=APP_URL` and `HEADER_LIMIT=200`, answers on port 8081 with the `index.html` of `/app/sub`, answers `/settings` with exactly `APP_URL` and not `OTHER`, and answers a request of more than 200 bytes with 431.

## Options contract (`tests/options-contract.sh`)

- **F2** second_env_option_keeps_a_name_of_both_lists, second_env_option_drops_a_name_of_the_first_list_only — with `-e APP_A,APP_B -e APP_B,APP_C`, `-c` lists `APP_B` alone; `APP_A`, named only by the first `-e`, is dropped.
- **F5** limit_above_1_mb_is_accepted — `-l 2097152 -c` exits 0 and prints limit 2097152.
- **F6** help_lists_the_options, current_prints_the_configuration, current_prints_the_defaults, unknown_option_stops_the_server — `--help` lists the options, `-c` prints the given values and the defaults (port 8080, prefix `/env`, no variable listed although the container has `APP_SECRET`, no limit, no timeout), `--bogus` exits 1 with `Unknown option: --bogus`.
- **F6** help_explains_the_env_and_limit_options — `--help` prints the whole lines of `-e` and `-l` as `pico-httpd.cxx` writes them.
- **F6** missing_value_stops_the_server — `--port` without a value exits 1 with `Missing value for option: --port` (regression: `Unknown option: --port`).
- **F6** invalid_port_abc_stops_the_server, invalid_port_0_stops_the_server, invalid_port_65536_stops_the_server, invalid_port_-1_stops_the_server, invalid_timeout_stops_the_server — `--port abc`, `0`, `65536`, `-1` and `-t 2s` exit 1 with `Invalid value for option` (regression: the server took 0 or a wrapped number and ran).
- **F10** variables_set_the_defaults_options_win — `-c` prints the values of `PORT`, `ROOT`, `ENV_PREFIX`, `ENV_LIST`, `HEADER_LIMIT` and `TIMEOUT`, and with every option given beside the same variables it prints the values of the options, `-e OTHER` in place of `ENV_LIST=APP_URL`.
- **F10** empty_variables — `ENV_PREFIX=` prints an empty prefix, `PORT=` the default port 8080.
- **F10** invalid_PORT_stops_the_server, invalid_HEADER_LIMIT_stops_the_server, invalid_TIMEOUT_stops_the_server — `PORT=abc`, `HEADER_LIMIT=-1` and `TIMEOUT=abc` exit 1 with `Invalid value for variable <name>: <value>`.
- **F10** option_replaces_invalid_variable — with `PORT=abc` and `HEADER_LIMIT=4096`, `--port 9003 -r /www -c` exits 0 and prints port 9003, root `/www` in place of the `ROOT` of the image, and limit 4096 (regression: the invalid variable stopped the server although its option replaced it).

## Compose contract (`tests/compose-contract.sh`)

- **F9** docker-compose_ports_bind_address, selftest_fixed_address_detected — every port published in `docker-compose.yml` starts with `${BIND_ADDRESS:+${BIND_ADDRESS:-}:}`, and an entry without it or with a fixed default address is detected.
- **F9** docker-compose_rendered_every_address, docker-compose_renders_without_warning, docker-compose_rendered_bind_address — `docker compose config` renders without a warning, and it renders every port of `docker-compose.yml` without a host address when `BIND_ADDRESS` is unset or empty, which Docker publishes on every IPv4 and IPv6 address, and with exactly the address that `BIND_ADDRESS` names when it is set.

## Runner contracts

Covers the runner `tests/run-e2e.sh`, no feature of the server. A fake `docker` first in the PATH records the calls.

- failed_build_stops_the_run, failed_start_stops_the_run — a failing `build` or `up` ends the run with a non-zero status before `up` or `run` (regression: both were ignored and the tests ran on an older image).
- failed_client_gives_its_exit_status, successful_steps_run_the_client — a failing client ends the run with its own status, and without a failure the client runs.

These contracts check the test tools with synthetic Docker results; they do not replace the real image and E2E checks. Run `tests/runner-contract.sh` with `npm run test:runner` and `tests/stack-ownership.sh` with `npm run test:ownership`.

- `tests/stack-ownership.sh` checks the actual runner and cleanup helpers with a fake Docker command. Failed container, volume or network listings, foreign owners, missing owner labels and mixed ownership leave the stack untouched. The volume/network cases include stacks with no containers and a successful cleanup control for owned resources. A held lock prevents a second invocation from changing the stack.
- `tests/stack-ownership.sh` checks that failed initial cleanup stops startup, successful cleanup preserves a successful result, failed final cleanup makes a successful run fail, and an existing failure keeps its exit status. Image lookup failure is distinct from a successful empty listing. The cleanup helper selects this checkout's test image tag for removal: `images_run_removes_exactly_the_tag_of_this_checkout`, `images_run_with_a_failed_contract_removes_exactly_the_tag_of_this_checkout`, `images_run_neither_looks_up_nor_removes_a_foreign_tag_of_the_family`.
- `tests/images.sh` builds private test tags derived from the checkout path, passes those tags to image and options contracts, and removes them after success or failure. The ownership suite checks the exact contract image arguments, failed lookup/removal, contract exit status and refusal of another invocation while the operation holds the lock.
- `images_run_interrupted_during_the_build_…` and `…_during_the_contract_…` exercise the actual wrapper under TERM. The companion failing-removal and failing-lookup cases require the diagnostic while retaining status 143. `images_run_leaves_no_image_after_a_green_run` and `…_after_a_red_run` check cleanup with their original statuses; `negative_copy_without_the_traps_leaves_the_images_after_an_interrupt` checks that the cleanup trap causes removal. `images_run_interrupted_by_INT_during_the_build_…` and `…_during_the_contract_…` end with 130 after the lookup and removal of this checkout's tag. `images_run_interrupted_holds_the_lock_while_the_image_is_removed` and `images_run_interrupted_frees_the_lock_after_it_ends_with_143` try the checkout lock with `flock -n` from a second process during and after the cleanup.
- The ownership contract checks that the Python HTTP client image ends with an unprivileged user. The existing `tests/runner-contract.sh` checks for failed builds, startup and client execution remain in `npm test`.
- **F7** `tests/stack-ownership.sh` exercises Docker statuses `127`, `126`, `125` and `0` through the interpreter probes of `tests/image-contract.sh`. Only `127` proves absence; a runnable program or a failed probe fails the headless check.

Run the full regression with `npm test`; individual groups have their own package.json scripts.

## Image contract

- **F7** `tests/image-contract.sh` › no sh, no bash, no busybox, no perl — the image is headless.

## Workflow contract

- **F8** `tests/pipeline-contract.sh` › test_reads_built_image — no npm script named `test` or `test:*`, no pre or post script and no script they call with `npm run` builds an image, so the test step of the pipeline tests the image of its build step (regression: `npm run build` inside `test:image` built the image a second time and resolved its parent images again).
- **F8** `tests/workflow-contract.sh` of `mwaeckerlin/scratch` — the reusable workflow selects exactly the images a repository publishes; this repository calls it from `.github/workflows/docker.yml`.

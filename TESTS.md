# Tests

Register of all tests, sorted by the [FEATURES.md](FEATURES.md) number each test covers. `npm test` runs everything; the guard `tests/docs-contract.sh` fails when a feature has no test entry here or a test carries a skip marker.

## E2E (`tests/e2e/test_http.py` in `tests/docker-compose.yml`)

The stack serves the files of `tests/e2e/app` and a generated file `big.bin` of 8 MiB from a volume, with four servers: the defaults with three listed variables, another prefix, an empty prefix, and a header limit with a timeout and without `-e`.

- **F1** serves_index_html, serves_style_css, serves_app_js, serves_data_json, serves_icon_svg, serves_notes_txt — each file arrives with the content type of its extension, `image/svg+xml` for `.svg`, `text/plain` for `.txt`.
- **F1** root_serves_index_html, directory_serves_its_index_html — `/` and `/sub/` deliver the `index.html` of their directory.
- **F1** directory_without_slash_redirects — `/sub` answers 301 with `Location: /sub/` (regression: the directory itself was read and answered 200 with an empty body).
- **F1** redirect_stays_on_the_host — `//evil.example/..%2f.` answers 301 with a `Location` that starts with a single `/`, so the browser stays on the host.
- **F1** query_string_is_ignored, percent_encoded_path_is_decoded — `/index.html?v=1` and `/%69ndex.html` deliver `index.html` (regression: both answered 404).
- **F1** large_file_arrives_complete — `big.bin` arrives with all 8 MiB.
- **F1** slow_request_waits_for_its_end — on a server without `-t`, a request sent in two parts half a second apart is answered 200 (regression: the server waited one millisecond and answered the first part, here 404 for `/index`).
- **F1** parallel_clients_served — three requests are answered while another client holds a connection.
- **F1** leaving_clients_keep_the_server_running — five clients that close their connection while `big.bin` is sent leave the server answering 200; the server `pico-httpd` runs with `init: true`, below PID 1, as in a deployment with an init process (regression: the write to the closed connection raised SIGPIPE and ended the server; as PID 1 the kernel spares it).
- **F2** env_answers_json, env_carries_the_listed_variables — `/env` answers JSON with exactly the variables of `-e`, a value with quotes and a backslash and a value with a line break and a tab intact (regression: the line break made the answer invalid JSON).
- **F2** prefix_moves_the_environment, prefix_frees_the_default_path, empty_prefix_serves_no_environment — `-p /settings` answers there and `/env` is a missing file; `-p ''` answers `/env` with 404.
- **F2** env_without_list_answers_empty_object — on the server `pico-limits`, started without `-e` and with the variable `APP_SECRET`, `/env` answers 200 `application/json` with `{}` and without the value of `APP_SECRET` (regression: without `-e`, `/env` delivered every variable of the container).
- **F3** post_answers_501 — a `POST` answers 501.
- **F3** malformed_request_answers_400 — the request line `GARBAGE` answers 400 (regression: 501).
- **F3** post_with_body_receives_its_501 — a `POST` with a body of 256 KiB receives its 501 (regression: the server closed with the body unread, and the reset of the kernel destroyed the answer).
- **F4** missing_file_answers_404, path_outside_root_answers_403 — a missing file answers 404, `/../../etc/passwd` answers 403 without the content of the file.
- **F4** encoded_path_outside_root_answers_403 — `/%2e%2e/%2e%2e/etc/passwd` answers 403 without the content of the file.
- **F4** error_answer_carries_no_request_text — the 404 for `/<script>alert(1)</script>.html` contains no `<script>` (regression: the status line and the HTML body repeated the path).
- **F5** header_limit_answers_431 — a request of more than 200 bytes answers 431 on a server with `-l 200`.
- **F5** incomplete_request_answers_408 — a request without its end answers 408 after the two seconds of `-t 2`.
- **F5** complete_request_answered_before_the_timeout — a complete request on the same server answers 200 in less than 1.5 seconds (regression: the server read until the timeout and answered every request 408).

## Options contract (`tests/options-contract.sh`)

- **F6** help_lists_the_options, current_prints_the_configuration, current_prints_the_defaults, unknown_option_stops_the_server — `--help` lists the options, `-c` prints the given values and the defaults (port 8080, prefix `/env`, no variable listed although the container has `APP_SECRET`, no limit, no timeout), `--bogus` exits 1 with `Unknown option: --bogus`.
- **F6** missing_value_stops_the_server — `--port` without a value exits 1 with `Missing value for option: --port` (regression: `Unknown option: --port`).
- **F6** invalid_port_abc_stops_the_server, invalid_port_0_stops_the_server, invalid_port_65536_stops_the_server, invalid_port_-1_stops_the_server, invalid_timeout_stops_the_server — `--port abc`, `0`, `65536`, `-1` and `-t 2s` exit 1 with `Invalid value for option` (regression: the server took 0 or a wrapped number and ran).

## Compose contract (`tests/compose-contract.sh`)

- **F9** docker-compose_ports_bind_address, selftest_fixed_address_detected — every port published in `docker-compose.yml` starts with `${BIND_ADDRESS:+${BIND_ADDRESS:-}:}`, and an entry without it or with a fixed default address is detected.
- **F9** docker-compose_rendered_every_address, docker-compose_renders_without_warning, docker-compose_rendered_bind_address — `docker compose config` renders without a warning, and it renders every port of `docker-compose.yml` without a host address when `BIND_ADDRESS` is unset or empty, which Docker publishes on every IPv4 and IPv6 address, and with exactly the address that `BIND_ADDRESS` names when it is set.

## Image contract

- **F7** `tests/image-contract.sh` › no sh, no bash, no busybox, no perl — the image is headless.

## Workflow contract

- **F8** `tests/workflow-contract.sh` of `mwaeckerlin/scratch` — the reusable workflow selects exactly the images a repository publishes; this repository calls it from `.github/workflows/docker.yml`.

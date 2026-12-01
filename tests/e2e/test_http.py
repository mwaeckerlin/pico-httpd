"""E2E tests for mwaeckerlin/pico-httpd, run inside the compose network.

Every test talks HTTP to the servers of tests/docker-compose.yml, which serve
the files of tests/e2e/app from the volume /app.
"""
import http.client
import json
import socket
import sys
import time

PORT = 8080
SERVERS = (("pico-httpd", PORT), ("pico-prefix", PORT), ("pico-noenv", PORT), ("pico-limits", PORT),
           ("pico-large-limit", PORT), ("pico-variables", 8081))
results = []


def check(name, condition, detail=""):
    results.append(condition)
    print(f"  {'PASS' if condition else 'FAIL'}  {name}" + ("" if condition else f": {detail}"))


def wait_for(host, port):
    # the servers start beside this client and no event says when one
    # listens; each is asked once a second, at most a minute on a loaded machine
    for _ in range(60):
        try:
            socket.create_connection((host, port), timeout=2).close()
            return
        except OSError:
            time.sleep(1)
    raise SystemExit(f"{host} does not listen on port {port}")


def request(host, path, method="GET", headers=None, port=PORT):
    connection = http.client.HTTPConnection(host, port, timeout=10)
    connection.request(method, path, headers=headers or {})
    response = connection.getresponse()
    body = response.read()
    connection.close()
    return response.status, response.getheader("Content-Type"), body


def parse(body):
    """The JSON of an answer, or None, so a broken answer is a FAIL and no crash."""
    try:
        return json.loads(body)
    except ValueError:
        return None


def raw(host, data, timeout=10, port=PORT):
    """Send raw bytes, return what the server answers until it closes."""
    with socket.create_connection((host, port), timeout=timeout) as s:
        s.sendall(data)
        answer = b""
        while True:
            chunk = s.recv(4096)
            if not chunk:
                return answer.decode(errors="replace")
            answer += chunk


for server, port in SERVERS:
    wait_for(server, port)
print("==> E2E: pico HTTP daemon")

# F1: files below /app, with the content type of their extension
for path, file_type, marker in (("/index.html", "text/html", b"pico-httpd-e2e-index"),
                                ("/style.css", "text/css", b"pico-httpd-e2e-style"),
                                ("/app.js", "application/javascript", b"pico-httpd-e2e-script"),
                                ("/data.json", "application/json", b"pico-httpd-e2e-data"),
                                ("/icon.svg", "image/svg+xml", b"pico-httpd-e2e-icon"),
                                ("/notes.txt", "text/plain", b"pico-httpd-e2e-notes")):
    status, content_type, body = request("pico-httpd", path)
    name = path.lstrip("/").replace(".", "_")
    check(f"serves_{name}", status == 200 and content_type == file_type and marker in body,
          (status, content_type, body[:80]))

# F1: a path that ends in / delivers the index.html of that directory
status, content_type, body = request("pico-httpd", "/")
check("root_serves_index_html", status == 200 and b"pico-httpd-e2e-index" in body, (status, body[:80]))
status, content_type, body = request("pico-httpd", "/sub/")
check("directory_serves_its_index_html", status == 200 and b"pico-httpd-e2e-sub" in body, (status, body[:80]))

# F1: a directory without the final / is redirected to the path with it
answer = raw("pico-httpd", b"GET /sub HTTP/1.0\r\n\r\n")
check("directory_without_slash_redirects", answer.startswith("HTTP/1.1 301 ") and "\r\nLocation: /sub/\r\n" in answer,
      answer[:200])

# F1: the redirect never names another host, also when the path starts with //
answer = raw("pico-httpd", b"GET //evil.example/..%2f. HTTP/1.0\r\n\r\n")
location = next((line[len("Location: "):] for line in answer.split("\r\n") if line.startswith("Location: ")), None)
check("redirect_stays_on_the_host", answer.startswith("HTTP/1.1 301 ") and location is not None
      and location.startswith("/") and not location.startswith("//"), answer[:200])

# F1: the query string is not part of the file name, and %XX is decoded
status, _, body = request("pico-httpd", "/index.html?v=1")
check("query_string_is_ignored", status == 200 and b"pico-httpd-e2e-index" in body, (status, body[:80]))
status, _, body = request("pico-httpd", "/%69ndex.html")
check("percent_encoded_path_is_decoded", status == 200 and b"pico-httpd-e2e-index" in body, (status, body[:80]))

# F1: a file larger than the socket buffers arrives complete
status, _, body = request("pico-httpd", "/big.bin")
check("large_file_arrives_complete", status == 200 and len(body) == 8 * 1048576, (status, len(body)))

# F1: without a timeout, a request that arrives in two parts is answered once it is complete
with socket.create_connection(("pico-httpd", PORT), timeout=10) as s:
    s.sendall(b"GET /index")
    time.sleep(0.5)   # the pause between the parts is what this test is about
    s.sendall(b".html HTTP/1.1\r\nHost: pico-httpd\r\n\r\n")
    answer = b""
    while chunk := s.recv(4096):
        answer += chunk
answer = answer.decode(errors="replace")
check("slow_request_waits_for_its_end", answer.startswith("HTTP/1.1 200 ") and "pico-httpd-e2e-index" in answer,
      answer[:200])

# F2: /env answers the listed variables as JSON, quotes, backslashes and control characters escaped
status, content_type, body = request("pico-httpd", "/env")
environment = parse(body)
check("env_answers_json", status == 200 and content_type == "application/json" and isinstance(environment, dict),
      (status, content_type, body[:200]))
check("env_carries_the_listed_variables",
      environment == {"APP_URL": "https://api.example.com", "APP_QUOTED": 'say "hi" \\ bye',
                      "APP_MULTILINE": "first\nsecond\ttab"}, environment)

# F2: the prefix moves the environment to another path, an empty prefix serves it nowhere
status, content_type, body = request("pico-prefix", "/settings")
check("prefix_moves_the_environment", status == 200 and parse(body) == {"APP_URL": "https://api.example.com"},
      (status, body[:200]))
status, _, body = request("pico-prefix", "/env")
check("prefix_frees_the_default_path", status == 404, (status, body[:200]))
status, _, body = request("pico-noenv", "/env")
check("empty_prefix_serves_no_environment", status == 404 and b"api.example.com" not in body, (status, body[:200]))

# F2: without -e, /env answers an empty object, so no variable of the container reaches the browser
status, content_type, body = request("pico-limits", "/env")
check("env_without_list_answers_empty_object",
      status == 200 and content_type == "application/json" and parse(body) == {}
      and b"pico-httpd-e2e-secret" not in body, (status, content_type, body[:200]))

# F10: a server configured by environment variables alone listens on PORT, serves ROOT,
# answers ENV_LIST on ENV_PREFIX and refuses a request above HEADER_LIMIT
status, _, body = request("pico-variables", "/", port=8081)
check("variables_set_port_and_root", status == 200 and b"pico-httpd-e2e-sub" in body, (status, body[:80]))
status, content_type, body = request("pico-variables", "/settings", port=8081)
check("variables_set_prefix_and_list", status == 200 and parse(body) == {"APP_URL": "https://api.example.com"},
      (status, body[:200]))
answer = raw("pico-variables", b"GET / HTTP/1.1\r\nHost: pico-variables\r\nX-Fill: " + b"x" * 300 + b"\r\n\r\n",
             port=8081)
check("variables_set_the_header_limit", answer.startswith("HTTP/1.1 431 "), answer[:200])

# F3: only GET is answered, a request line without method, path and version answers 400
status, _, body = request("pico-httpd", "/index.html", method="POST")
check("post_answers_501", status == 501, (status, body[:80]))
answer = raw("pico-httpd", b"GARBAGE\r\n\r\n")
check("malformed_request_answers_400", answer.startswith("HTTP/1.1 400 "), answer[:200])

# F3: the answer to a request with a body the server does not read reaches the client
body = b"x" * 262144
try:
    answer = raw("pico-httpd", b"POST /index.html HTTP/1.1\r\nHost: pico-httpd\r\nContent-Length: "
                 + str(len(body)).encode() + b"\r\n\r\n" + body)
except OSError as error:
    answer = repr(error)
check("post_with_body_receives_its_501", answer.startswith("HTTP/1.1 501 "), answer[:200])

# F4: a missing file answers 404, a path outside /app answers 403, also when it is %XX encoded
status, _, body = request("pico-httpd", "/missing.html")
check("missing_file_answers_404", status == 404, (status, body[:80]))
answer = raw("pico-httpd", b"GET /../../etc/passwd HTTP/1.0\r\n\r\n")
check("path_outside_root_answers_403", answer.startswith("HTTP/1.1 403 ") and "root:" not in answer, answer[:200])
answer = raw("pico-httpd", b"GET /%2e%2e/%2e%2e/etc/passwd HTTP/1.0\r\n\r\n")
check("encoded_path_outside_root_answers_403", answer.startswith("HTTP/1.1 403 ") and "root:" not in answer,
      answer[:200])

# F4: an error answer repeats nothing of the request, so no markup of a link reaches the browser
answer = raw("pico-httpd", b"GET /<script>alert(1)</script>.html HTTP/1.0\r\n\r\n")
check("error_answer_carries_no_request_text", answer.startswith("HTTP/1.1 404 ") and "<script>" not in answer,
      answer[:200])

# F5: a request with more header bytes than the limit answers 431
answer = raw("pico-limits", b"GET / HTTP/1.1\r\nHost: pico-limits\r\nX-Fill: " + b"x" * 300 + b"\r\n\r\n")
check("header_limit_answers_431", answer.startswith("HTTP/1.1 431 "), answer[:200])

# F5: only the header counts against the limit, a body received with it does not
try:
    answer = raw("pico-limits", b"POST /index.html HTTP/1.1\r\nHost: pico-limits\r\nContent-Length: 300\r\n\r\n"
                 + b"x" * 300)
except OSError as error:
    answer = repr(error)
check("body_received_with_header_is_not_counted_against_header_limit", answer.startswith("HTTP/1.1 501 "), answer[:200])

# F5: without -l, a request of up to 1MB is answered, a larger one answers 431,
# so one client cannot fill the memory of the container
def fill(size, host="pico-httpd"):
    head = b"GET /index.html HTTP/1.1\r\nHost: " + host.encode() + b"\r\nX-Fill: "
    end = b"\r\n\r\n"
    try:
        return raw(host, head + b"x" * (size - len(head) - len(end)) + end)
    except OSError as error:
        return repr(error)
below, above = fill(1024 * 1024 - 1024), fill(1024 * 1024 + 1024)
check("unlimited_request_is_capped_at_1_mb",
      below.startswith("HTTP/1.1 200 ") and above.startswith("HTTP/1.1 431 "), (below[:100], above[:100]))

# F5: a positive limit above 1MB replaces the fallback: with -l 2097152 a header
# between 1MB and 2MB is served, and one above 2MB answers 431
between, beyond = fill(1024 * 1024 + 1024, "pico-large-limit"), fill(2 * 1024 * 1024 + 1024, "pico-large-limit")
check("header_between_1_mb_and_a_larger_limit_is_served", between.startswith("HTTP/1.1 200 "), between[:100])
check("header_above_a_limit_larger_than_1_mb_answers_431", beyond.startswith("HTTP/1.1 431 "), beyond[:100])

# F5: an incomplete request answers 408 once the timeout of two seconds is over
start = time.monotonic()
answer = raw("pico-limits", b"GET / HTTP/1.1\r\nHost: pico-limits\r\n")
elapsed = time.monotonic() - start
check("incomplete_request_answers_408", answer.startswith("HTTP/1.1 408 ") and elapsed >= 1.5, (answer[:200], elapsed))

# F5: a complete request is answered at once, also with a timeout set
# (regression: the server read until the timeout and answered every request 408)
start = time.monotonic()
status, _, body = request("pico-limits", "/index.html")
elapsed = time.monotonic() - start
check("complete_request_answered_before_the_timeout", status == 200 and elapsed < 1.5, (status, elapsed))

# F1: several clients at the same time are all served
answers = []
idle = socket.create_connection(("pico-httpd", PORT), timeout=10)   # a client that holds a connection
for _ in range(3):
    answers.append(request("pico-httpd", "/index.html")[0])
idle.close()
check("parallel_clients_served", answers == [200, 200, 200], answers)

# F1: clients that leave while their answer is being sent do not stop the server;
# this test stands last, because the server it breaks is gone for the rest of the run
for _ in range(5):
    with socket.create_connection(("pico-httpd", PORT), timeout=10) as s:
        s.sendall(b"GET /big.bin HTTP/1.1\r\nHost: pico-httpd\r\n\r\n")
# no event tells when the server has written to the closed connections; 8MB
# take some milliseconds in the compose network, one second leaves room for a
# loaded machine
time.sleep(1)
try:
    status = request("pico-httpd", "/index.html")[0]
except OSError as error:
    status = error
check("leaving_clients_keep_the_server_running", status == 200, status)

print(f"\n==> E2E results: {results.count(True)} passed, {results.count(False)} failed")
sys.exit(0 if all(results) else 1)

- 2026-12-01 **1.1.6**
    - `npm test` no longer builds the product image before its checks, which build their own private test image; the extra build resolved the parent images again and could build the whole image a second time in the pipeline

- 2026-12-01 **1.1.5**
    - Added option checks for the complete `-e` and `-l` help lines, repeated `-e` options and a positive header limit above 1MB.
    - Added HTTP cases on a sixth test server with `-l 2097152`: a header above 1MB is served, and one above 2MB receives 431. The existing zero-limit fallback checks remain.
    - Ownership checks verify the exact private image tag removed after successful and failed contracts, preserve a foreign tag, and check INT/130 and the lock held during interrupted cleanup.

- 2026-12-01 **1.1.4**
    - Interrupted image and option checks retain their interruption status and clean up their private image before releasing the checkout lock.
    - Test cleanup also verifies ownership of idle volumes and networks. Resources without matching ownership are retained and make the test run fail.
    - Publication diagrams show the run-specific architecture tags and explain that these staging tags remain in the registry. Runtime tags keep their existing names.
    - Test runners use private image tags and ownership-checked stacks, preserve foreign resources and report cleanup failures. The HTTP test client runs without root; existing runner failure checks remain active.
    - Interpreter absence is accepted only on Docker exit `127`; failed probes no longer pass the headless contract.
    - Command help explains that zero uses the 1MB default and positive values select the request-header limit.
    - Command help explains `ENV_LIST` as the default allowlist, the first `-e` override and the intersection of further `-e` options.
    - The guide explains static frontend deployment, public environment settings and HTTP error responses in separate sections.

- 2026-12-01 **1.1.3**
    - Only the request header counts against the header limit: a body received together with a short header is no longer answered `431` and gets the `501` of its method
    - The end-to-end runner stops on a failed build or start and starts the servers only from the images it built; `npm test` proves this with `tests/runner-contract.sh`

- 2026-11-27 **1.1.2**
    - With `-l 0`, the default, a request header of more than 1MB answers 431, so one connection that sends a header line without end no longer fills the memory of the container
    - Every option takes its default from an environment variable: `PORT`, `ROOT`, `ENV_PREFIX`, `ENV_LIST`, `HEADER_LIMIT` and `TIMEOUT`; an option on the command line wins
    - The image sets `ROOT=/app` instead of passing `-r /app` in its entrypoint, so `ROOT` can move the root directory; an image that passes `-r` keeps working

- 2026-11-21 **1.1.1**
    - The server is written anew in the same form: one C++ file, one thread per connection, the same options
    - Without `-e`, `/env` answers the empty object `{}`; version 1.1.0 delivered every variable of the container, the ones an operator passes as secrets included, so an image that relies on that lists its variables with `-e`
    - A client that closes its connection while its answer is sent no longer ends the server when it runs below an init process (`docker run --init`, compose `init: true`) or outside a container
    - Without `-t`, a request that arrives in parts is answered once it is complete, instead of after one millisecond with its first part
    - A file is sent from the disk with `sendfile`, so a large file no longer has to fit into memory
    - `/sub` answers 301 to `/sub/` on the same host, the query string is ignored and `%XX` is decoded; an encoded `..` outside `/app` answers 403
    - The answer to a request with an unread body, such as a `POST`, reaches the client before the connection closes
    - `.svg`, images, fonts, `.wasm`, `.map` and further types get their content type; `.svg` was `text/plain` and was not shown as an image
    - A line break or another control character in a variable of `/env` is escaped, so the answer stays valid JSON
    - Error answers no longer repeat the requested path, which could carry markup into the browser
    - A request line without method, path and version answers 400; an option without its value or with an invalid number stops the server with exit code 1
- 2026-10-30 **1.1.0**
    - Serves the static files of `/app` on port 8080, and the environment variables listed with `-e` as JSON on `/env`, for a single page application that reads its settings at run time
    - A path outside `/app` answers 403, `-l` limits the size of a request and `-t` its duration
    - The image is headless and published for amd64 and arm64
    - `BIND_ADDRESS` limits the port that the compose file of this repository publishes to one address of the host, `127.0.0.1` for the local machine alone; without it the port stays on every address, IPv4 and IPv6, as before

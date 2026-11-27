# Changelog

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

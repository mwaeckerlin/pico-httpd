# Pico HTTP daemon

**Serve a static frontend and configure it when the container starts.**

`pico-httpd` serves files from `/app` and exposes selected environment variables as JSON at `/env`. It lets a React application use the same image in several environments, with the API URL and other public settings supplied at deployment.

The server supports `GET`, serves one directory and includes no TLS termination. A reverse proxy can provide HTTPS. List public variables with `-e` or `ENV_LIST`; without an allowlist, `/env` returns `{}`. A variable included there is available to every client that can reach the endpoint.

## Deployment

Copy the built frontend into `/app` in a derived image. The server listens on port `8080` unless `PORT` or `--port` sets another port.

To disable the environment endpoint, set `ENV_PREFIX` to an empty string or pass an empty prefix:

```sh
./pico-httpd -p ''
```

### Image size

The recorded Alpine build sizes are:

```text
Web-Server size:   802kB
Docker Image size: 803kB
```

### Options

```text
Usage: ./pico-httpd [OPTIONS]

  OPTIONS:

    -h, --help                print this help message
    --port <port>             port to listen on [PORT]
    -r, --root <directory>    root directory to serve [ROOT]
    -p, --prefix <prefix>     path prefix to download environment [ENV_PREFIX]
    -e, --env <env1,env2,...> allowed variables (default ENV_LIST; first -e replaces it; later -e keeps common names) [ENV_LIST]
    -l, --limit <bytes>       max header bytes (0 uses the 1MB default; positive values set the header limit) [HEADER_LIMIT]
    -t, --timeout <seconds>   request timeout (0 = unlimited) [TIMEOUT]
    -c, --current             print current configuration

  The environment variable in brackets sets the default of its option;
  the option wins.
```

### Environment variables

Every option takes its default from the environment variable in brackets, so the server is configured in a compose file without a command line; an option on the command line wins over its variable, and the first `-e` replaces the list of `ENV_LIST`. An unset or empty variable leaves the built-in default, except `ENV_PREFIX`, which empty switches `/env` off like `-p ''`. The image sets `ROOT=/app`. A value of `PORT`, `HEADER_LIMIT` or `TIMEOUT` that is no whole number in its range stops the server with exit code 1, unless its option replaces it. These variables reach the browser only when they are listed, like every other.

```yaml
services:
  frontend:
    image: my/react-app   # built FROM mwaeckerlin/pico-httpd
    environment:
      ENV_LIST: REACT_APP_API_URL
      REACT_APP_API_URL: https://api.example.com
      TIMEOUT: "30"
```

### HTTP responses

| Condition | Response |
| --- | --- |
| Request header exceeds the effective limit | `431`; `--limit 0` uses 1MB, or 1048576 bytes; a positive `--limit` replaces that fallback and can be larger; a request body does not count |
| Request remains incomplete after `--timeout` seconds | `408` |
| Path leaves the root directory | `403` |
| File is missing | `404` |
| Directory path has no final `/` | `301` to the path with `/` |
| Request line omits the method, path or HTTP version | `400` |
| Method is other than `GET` | `501` |

The server removes the query string and decodes `%XX` in the path before looking up a file. An option without its value, or a number outside its allowed range, stops the server with exit code 1. `--port` accepts whole numbers from 1 to 65535.

`HEADER_LIMIT` and `--limit` accept non-negative byte counts within the platform's `size_t` range. Zero selects the 1MB fallback. A positive value is the configured limit, including values above 1MB; `--limit` overrides `HEADER_LIMIT`.

The content type follows the extension of the file: `.html`, `.css`, `.js`, `.mjs`, `.json`, `.map`, `.webmanifest`, `.xml`, `.txt`, `.svg`, `.png`, `.jpg`, `.jpeg`, `.gif`, `.webp`, `.avif`, `.ico`, `.woff`, `.woff2`, `.ttf`, `.otf`, `.wasm`, `.pdf`, `.mp4`, `.webm` and `.mp3`; every other file is sent as `text/plain`.

### Published ports

The server listens on port `8080` inside the container. The compose file of this repository publishes it on every address of the host, IPv4 and IPv6, as long as `BIND_ADDRESS` is unset or empty. `BIND_ADDRESS` limits it to one address of the host: `127.0.0.1` serves the local machine alone, an IPv6 address stands in brackets, such as `[::1]`. `0.0.0.0` publishes on every IPv4 address and on no IPv6 address.

## Development

### React integration

Serve a local React Application and provide a configurable server API URL:

#### Dockerfile

```Dockerfile
FROM mwaeckerlin/nodejs-build AS build
COPY --chown=${BUILD_USER} . .
RUN npm install
RUN npm run build

FROM mwaeckerlin/pico-httpd
COPY --from=build /app/build /app
CMD ["-e", "REACT_APP_API_URL"]
```

#### API configuration

Get variable `REACT_APP_API_URL` from the environment, if it is defined in the environment (typically when testing locally and using a `.env` file), or load it from `pico-httpd` if it is undefined in the environment (typically when running in a docker container):

```typescript
import axios from 'axios'

// if available, use env, otherwise load from pico-httpd server in /env
export const REACT_APP_API_URL =
    process.env.REACT_APP_API_URL
    ?? axios.get('/env')
      .then(res => res.data.REACT_APP_API_URL)
      .catch(console.error)
```

### Tests

```bash
npm run build
npm test
```

`npm test` checks the feature register ([FEATURES.md](FEATURES.md), [TESTS.md](TESTS.md)), that no npm script of the tests builds an image, that every published port lies on every address of the host unless `BIND_ADDRESS` names one, the headless image contract, the command line options, and an end-to-end run in which a Python client asks five servers for files, the environment, the limits and the refusals (`tests/e2e/`). The image is built and published for `linux/amd64` and `linux/arm64` by the reusable workflow of [mwaeckerlin/scratch](https://github.com/mwaeckerlin/scratch#publishing-on-docker-hub).

[ARCHITECTURE.md](ARCHITECTURE.md) describes the server, request processing and deployment.

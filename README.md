# Smallest Webserver: Pico HTTP Daemon

Minimalistic Webserver that is Configurable by Environment Variables, e.g. for React Frontends.

Extremely small webserver to serve static web pages. Intended to be used in a docker container, i.e. to serve React applications.

Allows to specify environment variables to deliver on `/env` using `-e`. Without `-e`, `/env` answers the empty object `{}`, so no variable of the container reaches the browser unless it is listed. This is intended for use with React, to configure ReactJS client side application at runtime by reading environment variables from the server.

Serves `/app`, so just put your static pages there.

Only supports `GET` requests, no SSL/TLS, only serves one directory and environment variables.

Disable serving environment variables by setting environment path prefix to empty string:

```sh
./pico-httpd -p ''
```

## Size

This is the smallest webserver available, specifically designed for small React application images. On Alpine Linux, we get:

```text
Web-Server size:   802kB
Docker Image size: 803kB
```

## Options

```text
Usage: ./pico-httpd [OPTIONS]

  OPTIONS:

    -h, --help                print this help message
    --port <port>             port to listen on [PORT]
    -r, --root <directory>    root directory to serve [ROOT]
    -p, --prefix <prefix>     path prefix to download environment [ENV_PREFIX]
    -e, --env <env1,env2,...> list of allowed environment variables (none without -e) [ENV_LIST]
    -l, --limit <bytes>       max header bytes (0 = unlimited, at most 1MB) [HEADER_LIMIT]
    -t, --timeout <seconds>   request timeout (0 = unlimited) [TIMEOUT]
    -c, --current             print current configuration

  The environment variable in brackets sets the default of its option;
  the option wins.
```

## Environment Variables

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

A request larger than `--limit` answers `431`; with `--limit 0`, the default, that holds above 1MB (1048576 bytes), so one connection cannot fill the memory of the server. A request that is still incomplete after `--timeout` seconds answers `408`, a path outside the root directory answers `403`, a missing file `404`, a directory without the final `/` answers `301` to the path with it, a request line without method, path and HTTP version answers `400`, and every method other than `GET` answers `501`. The query string is not part of the file name, and `%XX` in the path is decoded before the file is looked up. An option without its value, or a number that is not a whole number in its range (`--port` 1 to 65535), stops the server with exit code 1.

The content type follows the extension of the file: `.html`, `.css`, `.js`, `.mjs`, `.json`, `.map`, `.webmanifest`, `.xml`, `.txt`, `.svg`, `.png`, `.jpg`, `.jpeg`, `.gif`, `.webp`, `.avif`, `.ico`, `.woff`, `.woff2`, `.ttf`, `.otf`, `.wasm`, `.pdf`, `.mp4`, `.webm` and `.mp3`; every other file is sent as `text/plain`.

## Ports

The server listens on port `8080` inside the container. The compose file of this repository publishes it on every address of the host, IPv4 and IPv6, as long as `BIND_ADDRESS` is unset or empty. `BIND_ADDRESS` limits it to one address of the host: `127.0.0.1` serves the local machine alone, an IPv6 address stands in brackets, such as `[::1]`. `0.0.0.0` publishes on every IPv4 address and on no IPv6 address.

## Example

Serve a local React Application and provide a configurable server API URL:

### Dockerfile

```Dockerfile
FROM mwaeckerlin/nodejs-build AS build
COPY --chown=${BUILD_USER} . .
RUN npm install
RUN npm run build

FROM mwaeckerlin/pico-httpd
COPY --from=build /app/build /app
CMD ["-e", "REACT_APP_API_URL"]
```

### API Configuration in React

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

## Development

```bash
npm run build
npm test
```

`npm test` checks the feature register ([FEATURES.md](FEATURES.md), [TESTS.md](TESTS.md)), that every published port lies on every address of the host unless `BIND_ADDRESS` names one, the headless image contract, the command line options, and an end-to-end run in which a Python client asks five servers for files, the environment, the limits and the refusals (`tests/e2e/`). The image is built and published for `linux/amd64` and `linux/arm64` by the reusable workflow of [mwaeckerlin/scratch](https://github.com/mwaeckerlin/scratch#publishing-on-docker-hub).

The building blocks, the runs and the deployment are described in [ARCHITECTURE.md](ARCHITECTURE.md).

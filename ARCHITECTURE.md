# mwaeckerlin/pico-httpd architecture

| Entry | Value |
| --- | --- |
| Subject | Image `mwaeckerlin/pico-httpd` and its build |
| Reader | Administrator, developer |
| Basis | Source, [FEATURES.md](FEATURES.md) and [TESTS.md](TESTS.md) of this repository |
| Date | 2026-11-24 |

## 1. Introduction and Goals

The image is a minimal web server for the static files of a single page application, which hands the application its settings from the environment of the container.

### 1.1 Requirements overview

`GET` delivers files below `/app` with the content type of their extension (F1). `/env` returns variables allowed by `-e` or `ENV_LIST` as JSON (F2). Other methods receive 501 (F3), paths outside `/app` receive 403 (F4), and `-l` and `-t` limit request headers and duration (F5). The command line provides help and a configuration printout (F6); options take their defaults from environment variables (F10). The image is [headless](#headless) (F7), published for amd64 and arm64 (F8), and publishes its port on every host address unless `BIND_ADDRESS` selects one (F9).

### 1.2 Quality goals

| Priority | Goal | Meaning here |
| --- | --- | --- |
| 1 | Small surface | One static program, no shell, an image of less than a megabyte |
| 2 | Confinement | No path leads outside the root directory |
| 3 | Run-time settings | One image of an application serves every environment |

### 1.3 Stakeholders

| Role | Expectation |
| --- | --- |
| Developer of an application image | Copies the built application into `/app` and lists the variables with `-e` |
| Browser | Loads the files and `/env` |
| Administrator | Sets the listed variables at start |

## 2. Architecture Constraints

The constraints come from the image family.

### 2.1 Technical constraints

The delivered image starts from the [runtime base](#runtime-base) and has no shell, so the server is the static program `pico-httpd`, compiled from `pico-httpd.cxx` in a [build stage](#build-stage) with the `g++` of the [package distribution](#package-distribution). It runs unprivileged and listens on 8080.

### 2.2 Organisational constraints

The rules of the image family apply to every image of this repository: `master` is the only branch, a version number is never written into a Dockerfile, a setting of the operator is an environment variable with a default, and every image is built and published by the reusable workflow `docker-image.yml` of `mwaeckerlin/scratch`. The source lies in the repository `mwaeckerlin/pico-httpd` of the [source hosting](#source-hosting).

## 3. Context and Scope

The image is the base of application images and runs as their web server.

### 3.1 Business context

![Business context](architecture-context.svg)

<details>
<summary>PlantUML source</summary>

```plantuml
@startuml architecture-context
left to right direction
actor "Browser" as browser
actor "Administrator" as admin
package "mwaeckerlin" {
  component "mwaeckerlin/pico-httpd" as base
  component "Application image\nFROM mwaeckerlin/pico-httpd" as app
}
package "Container registry" {
  artifact "[[#container-registry mwaeckerlin/pico-httpd]]" as image
}
base --> app : FROM, files in /app
browser --> app : GET files, GET /env
admin --> app : variables listed with -e
image --> base : docker pull
@enduml
```

</details>

### 3.2 Technical context

| Interface | Protocol or form | Direction | Features |
| --- | --- | --- | --- |
| Port 8080 | HTTP/1.1, `GET` | in | F1 to F5 |
| `/app` | files of the application | in | F1, F4 |
| `/env` or the path of `-p` | JSON of the listed variables | out | F2 |
| Command line | options of F6 | in | F2, F5, F6 |
| Environment | `PORT`, `ROOT`, `ENV_PREFIX`, `ENV_LIST`, `HEADER_LIMIT`, `TIMEOUT` as defaults of the options | in | F10 |

## 4. Solution Strategy

- One thread per connection reads the request headers within the effective `-l` limit and the `-t` deadline, then answers the request. Without `-t`, it waits until the headers are complete.
- The requested path loses its query string, is decoded, resolved below the root directory and refused unless it stays inside.
- A file is sent with `sendfile` straight from the disk; a client that closes early ends only its own thread, because the server ignores `SIGPIPE`.
- The environment is read at startup and filtered through `ENV_LIST` or `-e`. Without a configured list, the JSON response contains no variables.

## 5. Building Block View

The building blocks are the stage of the Dockerfile and what it leaves in the delivered image.

### 5.1 Whitebox of the image

![Building blocks](architecture-building-blocks.svg)

<details>
<summary>PlantUML source</summary>

```plantuml
@startuml architecture-building-blocks
package "mwaeckerlin" {
  package "Build stage" {
    component "g++ pico-httpd.cxx" as build
  }
  package "Delivered image" {
    component "SocketServer" as socket
    component "HandleHTTP" as http
    artifact "/app" as app
  }
}
build --> socket
socket --> http : one thread per connection
http --> app : files below the root
@enduml
```

</details>

| Block | Responsibility | Source |
| --- | --- | --- |
| `SocketServer` | Listens on the port and starts a thread per connection | `pico-httpd.cxx` |
| `ClientRequest` | Reads a request with its limit and timeout | `pico-httpd.cxx` |
| `HandleHTTP` | Answers files, `/env` and the errors | `pico-httpd.cxx` |

## 6. Runtime View

The runs below are the ones the e2e tests walk.

### 6.1 Start

`main` reads the environment, takes the defaults of the options from its variables, reads the options, which win over the variables, refuses an unknown option or an invalid value with exit code 1, and starts the server on the root directory, `/app` in the image through `ROOT`.

### 6.2 Request

1. The thread reads until the end of the request header; more than `-l` bytes answer 431, with `-l 0` more than 1MB; an incomplete request after `-t` seconds answers 408.
2. A request line without method, path and version answers 400, another method than `GET` 501.
3. `GET` on the path of `-p` answers the listed variables as JSON.
4. Every other `GET` answers the file below the root directory, a path ending in `/` its `index.html`, a directory without `/` 301, a path outside 403 and a missing file 404.

## 7. Deployment View

The workflow file is the same as in every image of the family.

### 7.1 Build and publication

A push to `master`, a manual start and the hourly check start `.github/workflows/docker.yml`, which calls the reusable workflow `docker-image.yml` of `mwaeckerlin/scratch`. The workflow builds every image of the compose file on one runner of the [source hosting and CI](#source-hosting) per architecture, amd64 and arm64, runs `npm test` there, pushes the tested image under an architecture tag to the [container registry](#container-registry) and then joins the architectures under the tags `latest`, `YYYYMMDD`, `<version>` and `<version>-YYYYMMDD`, the version read from `package.json`. The hourly check builds only when a parent image or a download changed, or when the published image is a week old.

Architecture tags include the GitHub run ID: `latest-run<run-id>-amd64` and `latest-run<run-id>-arm64`. Other image variants use the same pattern. These staging tags remain in the registry after publication; the published runtime tags keep their existing names.

![Build and publication](architecture-deployment.svg)

<details>
<summary>PlantUML source</summary>

```plantuml
@startuml architecture-deployment
left to right direction
package "mwaeckerlin" {
  artifact "Dockerfile\ndocker-compose.yml" as src
  component "docker-image.yml\nof mwaeckerlin/scratch" as wf
}
package "Source hosting and CI" {
  node "[[#source-hosting runner amd64]]" as amd64
  node "[[#source-hosting runner arm64]]" as arm64
}
package "Container registry" {
  artifact "[[#container-registry mwaeckerlin/pico-httpd]]\nlatest, <version>, YYYYMMDD" as img
}
src --> wf : push to master,\nhourly check
wf --> amd64 : build, npm test
amd64 --> img : latest-run<run-id>-amd64
wf --> arm64 : build, npm test
arm64 --> img : latest-run<run-id>-arm64
@enduml
```

</details>

### 7.2 Operation

| Element | Value |
| --- | --- |
| Port | 8080, published by the compose file on every address of the host, or on `BIND_ADDRESS` where it names one |
| Volume | none; the application image carries `/app` |
| User | `somebody` of the [runtime base](#runtime-base) |
| Network | the network of the browser or of a reverse proxy in front |
| Public environment values | only variables allowed by `ENV_LIST` or `-e`; without a list, `/env` returns `{}` |

## 8. Cross-cutting Concepts

The concepts below apply to every building block.

### 8.1 Security

A path is resolved and compared with the root directory before a file is read (F4). A header exceeding the effective limit receives 431 (F5). With `-l 0`, the default, that limit is 1MB; a positive `-l` or `HEADER_LIMIT` supplies its own limit and can exceed 1MB. Only variables allowed by `ENV_LIST` or `-e` reach the browser through `/env`; without a list, the endpoint returns `{}` (F2).

### 8.2 Tests

`npm test` runs the docs contract, the compose contract, the image contract, the options contract and the e2e suite of `tests/run-e2e.sh`, in which a Python client asks five servers for files, the environment, the limits and the refusals. [TESTS.md](TESTS.md) lists every test with its feature.

## 9. Architecture Decisions

The decisions below shape the program.

### 9.1 Run-time browser settings

A single page application is built once; `/env` lets the same image read the address of its API from the container it runs in.

## 10. Quality Requirements

The scenarios below are measured by the tests named.

### 10.1 Quality scenarios

| Scenario | Expected result | Test |
| --- | --- | --- |
| `GET /../../etc/passwd` | 403, no content of the file | `test_http.py` › path_outside_root_answers_403 |
| A complete request with `-t 2` | 200 in less than 1.5 seconds | `test_http.py` › complete_request_answered_before_the_timeout |
| `--bogus` | exit code 1 | `tests/options-contract.sh` › unknown_option_stops_the_server |

## 11. Risks and Technical Debt

The item below follows from a design decision and stays.

### 11.1 Generic variable names

`PORT`, `ROOT` and `TIMEOUT` are short names that another program in the same container can also use; an image that sets one of them for another purpose changes the server, so such an image passes the option instead, which wins.

## 12. Glossary

The terms of this document and the providers of its external dependencies.

### 12.1 Terms

| Term | Meaning |
| --- | --- |
| <a id="headless"></a>Headless | The delivered image carries no shell, no interpreter and no package manager, only the program it runs and its libraries |
| <a id="build-stage"></a>Build stage | A `FROM` stage of the Dockerfile that compiles or collects files and is not part of the delivered image |
| <a id="runtime-base"></a>Runtime base | `mwaeckerlin/scratch`, the empty image with the users of the family that every delivered image of the family starts from |

### 12.2 Logical designations

The external dependencies stand under their function in this document; the table names who provides them.

| Logical designation | Description | Company in the UK | Company in Switzerland |
| --- | --- | --- | --- |
| <a id="source-hosting"></a>Source hosting and CI | Holds the git repository and runs the workflow on its runners for amd64 and arm64 | GitHub, Inc. | GitHub, Inc. |
| <a id="container-registry"></a>Container registry | Serves the published images and the parent images a build pulls | Docker, Inc. | Docker, Inc. |
| <a id="package-distribution"></a>Package distribution | Delivers the packages that `$PKG_INSTALL` installs in the build stages on `mwaeckerlin/very-base` | Alpine Linux project, no company | Alpine Linux project, no company |

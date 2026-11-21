# Open Tasks

One line per task, newest on top: date, status, who asked. An entry is removed when the task is implemented, entered in [FEATURES.md](FEATURES.md), tested green and entered in [TESTS.md](TESTS.md).

## Maintainer orders

- 2026-11-17, implemented, test run open (session mwaeckerlin): the server written anew in the same form and on the same principle, the local directory linked to the repository `mwaeckerlin/pico-httpd` on GitHub
- 2026-10-31, implemented, test run open (session mwaeckerlin): the published port lies on every address of the host unless `BIND_ADDRESS` names one (F9)
- 2026-11-21, open, decision of Marc (review of session mwaeckerlin): with the default `-l 0`, one client that sends a header line without end fills the memory of the container; a cap of 64 KiB for `-l 0`, answered with 431, changes the documented effect «0 = unlimited»
- 2026-10-30, open, decision of Marc: the options are command line arguments; the family sets operator choices as environment variables with a default
- 2026-10-30, implemented, test run open (session mwaeckerlin): standard files, e2e suite, files below `/app` served again, a complete request answered before the timeout

# Libtrace
The library implementing os_log and friends.

## Seeing os_log output under Darling

Darling has no logd, and the ASL store only receives messages when syslogd runs, so by default a client's
os_log text is not visible anywhere. Two environment variables (read once per process) change that:

- `DARLING_OSLOG_STDERR=1` writes one line per message to stderr:
  `<date time.ms> <program>[<pid>:<tid>] <Default|Info|Debug|Error|Fault> [<subsystem>:<category>] <text>`.
  Private values (dynamic strings, objects, `%{private}`) print as `<private>`, as on macOS. Every level is
  printed.
- `DARLING_OSLOG_PRIVATE=1`, together with the first, also prints private values. This is for local learning
  only; never attach such logs to a report.

A guest test lives in `tests/guest/os-log-sink.c` (run it as a plain arm64 guest program by absolute path).

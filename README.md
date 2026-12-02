# Libtrace
The library implementing os_log and friends.

## Seeing os_log output under Darling

os_log messages go to ASL (`asl_log`), which stores them only when syslogd runs. To read a client's own os_log
text without a log store, two environment variables (read once per process) add a stderr sink:

- `DARLING_OSLOG_STDERR=1` writes one line per message to stderr:
  `<date time.ms> <program>[<pid>:<tid>] <Default|Info|Debug|Error|Fault> [<subsystem>:<category>] <text>`.
  Private values (dynamic strings, objects, `%{private}`) print as `<private>`, as on macOS. Every level is
  printed; without this variable debug and info messages are dropped before any formatting
  (`os_log_type_enabled` is false for them), as they are not persisted on macOS by default. The subsystem, category and text are escaped (`\\`, `\n`, `\r`, `\t`, other control characters and
  bytes of 0x80 and above as `\xNN`), so a value cannot add a line or forge one.
- `DARLING_OSLOG_PRIVATE=1`, together with the first, also prints private values. This is for local learning
  only, for example to read a message that is redacted by default; never attach such logs to a report.
- Setuid and setgid processes ignore both variables.
- The sink does not change what ASL receives: ASL gets the text decoded exactly as without the variables.

Caveats: the line is written with one `write(2, ...)`, a single call that stays whole against other threads on a
file or terminal, and on a pipe only up to `PIPE_BUF`. A short write or `EPIPE` is ignored, and a closed pipe on
fd 2 raises `SIGPIPE` as for any other write to stderr. A program that reuses fd 2 gets the lines. The timestamp
uses `localtime_r`, which can take the time zone lock, so the sink is not async-signal-safe: a client that logs from a signal handler or
a forked child before exec can deadlock (the ASL path already allocates and is not async-signal-safe).

Provenance: the privacy defaults follow Apple's public documentation of the unified logging API ("Generating log
messages from your code" and the `os_log` format specifier and privacy section: dynamic strings and objects are
private unless marked `{public}`, scalars are public unless marked `{private}`). Apple publishes no libtrace
source; the line format is our own. This is general diagnostic logging for every client under Darling, not tied
to any one application.

Tests: `tests/host/privacy.c` (host, both `OS_LOG_PRIVACY` defaults) and `tests/guest/os-log-sink.c` (run it as a
plain arm64 guest program by absolute path).

## Known gaps

- The decoder has no `%%` case, so `os_log("50%% done")` prints `<missing formatter for %%>`, and
  `libtrace_assert` is a no-op, so such mistakes are silent (existing behaviour).
- Messages that do not go through `_os_log_impl` are still dropped: the stubs `_os_log_internal`,
  `os_log_pack_send`, `os_log_with_args`, `_os_signpost_*` and `os_log_pack_send_and_compose`.

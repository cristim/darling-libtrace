## What

`DARLING_OS_LOG_STDERR=1` in a guest process prints every `os_log` message to that process's stderr, just before it is handed to `asl_log`:

```
os_log[com.example.app/net] type=16: request failed with code 42
```

`type` is the numeric `os_log_type_t` (0 default, 1 info, 2 debug, 16 error, 17 fault). An empty subsystem or category prints as `(default)`. Only the exact value `1` enables it. The variable is read once per process (first message, a relaxed atomic; racing first calls read the same environment, so a repeated store is harmless). Unset, empty or any other value changes nothing: no extra output, same `asl_log` call.

The switch is documented in a new "Debug switches" section in `README.md`, the only place this repo documents anything. The docs say the output is printed unredacted, can contain user data, and must be redacted before it is pasted into an issue, PR or chat. There is deliberately no redaction logic in the library: it prints what the app logged, as a terminal would.

## Why

Darling's syslogd is disabled in its plist, so `os_log` output is dropped. A macOS app that aborted silently after logging the reason could not be diagnosed. The naming follows the other Darling-only diagnostics (`DARLING_CRASH_REPORT` in darling-xnu #109, `DARLING_DYLD_POLICY_LOG` in darling-dyld #50): a `DARLING_` prefix, off by default, set on the guest command and not on the launcher.

## How it was proven

- New host test `tests/host/os-log-stderr.c` (`run-stderr.sh`, registered in CTest as `libtrace_host_os_log_stderr`). It compiles the real `libsystem_trace/os_log.c` and `unpack_buffer.m` against stub headers and calls `_os_log_impl` in a child process per case, with stdout and stderr redirected to files that the parent reads to EOF. Cases: unset, empty, `0`, `yes` (no stderr output, `asl_log` still receives the text); `1` (exact line, twice); error type (`type=16`); empty subsystem and category (`(default)/(default)`); disabled log (nothing); eight racing threads with the switch set (eight complete lines) and unset (none); an argument containing `%s%n%x`, which must appear literally on stderr and in the asl text (a mutant that passes the text to fprintf as the format crashes on it).
- It fails on master (`FAIL set`, `FAIL error type`, `FAIL default names`, `FAIL threads set`: stderr empty) and passes on this branch. A scratch mutation that tests presence instead of the value `1` fails `empty`, `zero` and `other word`.
- `tests/host/run.sh` (decoder test): PASS, unchanged.
- Plain arm64 guest, see the table below.

Guest (plain arm64, no cache): `libsystem_trace` built from master and from this branch with the repo's own compile and link flags (the built `libsystem_trace.dylib` stands in for the installed one through `DYLD_LIBRARY_PATH` on my own test program; nothing was installed). The program (`os_log_create`, `os_log`, `os_log_error`, `os_log_info`, the default log, a `%d` and a `%{public}s` argument) ran under the installed library, the master library and the branch library, each with the switch unset, `0` and `1`. The variable was set on the program inside the guest, never on the launcher. Two separate boots, all 18 runs repeated: byte-identical results.

| library | switch | exit | stdout | stderr |
|---|---|---|---|---|
| installed, master | unset, 0, 1 | 0 | `done` | empty |
| branch | unset, 0 | 0 | `done` | empty |
| branch | 1 | 0 | `done` | four lines, below |

stdout is identical in all nine combinations; stderr with the switch unset or `0` is identical (empty) for installed, master and branch, so behaviour with the switch off is unchanged. With `1` the branch prints:

```
os_log[com.example.oslogtest/net] type=0: connecting to example.invalid port 8443
os_log[com.example.oslogtest/net] type=16: request failed with code 42
os_log[(default)/(default)] type=0: default log message
os_log[com.example.oslogtest/net] type=1: plain text without arguments
```

Master prints nothing with `1`, so the guest case fails on master and passes on the branch. Not covered: an app that actually aborts after logging (the motivating case), and the x86_64 and arm64e builds of the library.

## Known gaps

- The host test replaces libasl, libxpc and libdispatch with stubs, so it proves the logic of `_os_log_impl` and not the Darling-built dylib; the guest run covers the dylib.
- `os_log_pack`-based paths (`_os_log_pack_fill`, see #3) and anything that never reaches `_os_log_impl` are not echoed.
- Output is not rate limited and not ordered against the app's own stderr beyond a single `fprintf` per message.
- Overlap with open PRs: none in `os_log.c` with #3, #4 or #5 (all three merge cleanly into this branch there). #4 and #5 also append a line at the end of `CMakeLists.txt`, so whichever lands second needs a one-line textual conflict resolved (keep both `add_test` lines). #5 adds `tests/host/inc-create/os/*.h` stubs that resemble the `tests/host/inc-stderr/os/*.h` ones here; they are separate directories and do not collide.

🤖 Generated with [Claude Code](https://claude.com/claude-code)

Closes VibeDarling/darling#<issue>

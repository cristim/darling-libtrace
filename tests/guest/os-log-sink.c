// Guest test for the opt-in os_log stderr sink (DARLING_OSLOG_STDERR, DARLING_OSLOG_PRIVATE).
// Run as a plain arm64 guest program with its absolute path; it re-runs itself as "child" with different
// environments, captures the child's stderr and stdout, and checks the contract:
//   off by default; one line per message with level and [subsystem:category]; private values redacted;
//   shown only with the second variable; the second variable alone, or a value other than 1, does nothing.
#include <fcntl.h>
#include <dlfcn.h>
#include <os/log.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int failures;

#define CHECK(cond, what) do { if (cond) printf("PASS %s\n", what); else { printf("FAIL %s\n", what); failures++; } } while (0)

static void *thread_main(void *arg) {
	os_log((os_log_t)arg, "SINK-thread");
	return NULL;
}

static int child(void) {
	os_log_t log = os_log_create("com.example.sinktest", "cat");
	os_log(log, "SINK-public n=%d pub=%{public}s", 42, "visible-word");
	os_log(log, "SINK-private dyn=%s", "secret-value");
	os_log(log, "SINK-private-int n=%{private}d", 31337);
	os_log_error(log, "SINK-error");
	os_log_fault(log, "SINK-fault");
	os_log_info(OS_LOG_DEFAULT, "SINK-default-log");
	os_log_debug(log, "SINK-debug");
	// any class object is an object for %@; libobjc is loaded in every guest process, so look the class up at run time
	void *(*get_class)(const char *) = (void *(*)(const char *))dlsym(RTLD_DEFAULT, "objc_getClass");
	void *cls = get_class("NSObject");
	os_log(log, "SINK-obj private=%@ public=%{public}@", cls, cls);
	os_log(log, "SINK-null=%{public}s", (const char *)NULL);
	os_log(log, "SINK-nl=%{public}s", "a\nb Fault [x:y] forged\tz\\");
	pthread_t t;
	pthread_create(&t, NULL, thread_main, log);
	pthread_join(t, NULL);
	os_log(log, "SINK-high=%{public}s", "\xc3\xa9");
	return 0;
}

// Runs this program as the child with the given variables (NULL = unset); returns malloc'd stderr text.
static char *run(const char *self, const char *sink, const char *priv, char **out_stdout) {
	char errpath[] = "/tmp/os-log-sink-err.XXXXXX", outpath[] = "/tmp/os-log-sink-out.XXXXXX";
	int ef = mkstemp(errpath), of = mkstemp(outpath);
	pid_t pid = fork();
	if (pid == 0) {
		dup2(ef, 2);
		dup2(of, 1);
		if (sink) setenv("DARLING_OSLOG_STDERR", sink, 1); else unsetenv("DARLING_OSLOG_STDERR");
		if (priv) setenv("DARLING_OSLOG_PRIVATE", priv, 1); else unsetenv("DARLING_OSLOG_PRIVATE");
		execl(self, self, "child", (char *)NULL);
		_exit(127);
	}
	int st;
	waitpid(pid, &st, 0);
	char *res[2];
	int fds[2] = {ef, of};
	for (int i = 0; i < 2; i++) {
		lseek(fds[i], 0, SEEK_SET);
		res[i] = calloc(1, 65536);
		ssize_t n = read(fds[i], res[i], 65535);
		(void)n;
		close(fds[i]);
	}
	unlink(errpath);
	unlink(outpath);
	*out_stdout = res[1];
	return res[0];
}

int main(int argc, char **argv) {
	if (argc > 1 && strcmp(argv[1], "child") == 0) return child();
	char *o;
	char *e = run(argv[0], NULL, NULL, &o);
	CHECK(strstr(e, "SINK-") == NULL, "off by default: nothing on stderr");
	CHECK(strstr(o, "SINK-") == NULL, "off by default: nothing on stdout");
	e = run(argv[0], NULL, "1", &o);
	CHECK(strstr(e, "SINK-") == NULL, "DARLING_OSLOG_PRIVATE alone does not enable the sink");
	e = run(argv[0], "0", NULL, &o);
	CHECK(strstr(e, "SINK-") == NULL, "DARLING_OSLOG_STDERR=0 stays off");

	e = run(argv[0], "1", NULL, &o);
	CHECK(strstr(o, "SINK-") == NULL, "sink writes to stderr, not stdout");
	CHECK(strstr(e, " Default [com.example.sinktest:cat] SINK-public n=42 pub=visible-word\n") != NULL, "public message line: level, subsystem:category, formatted text");
	CHECK(strstr(e, " Error [com.example.sinktest:cat] SINK-error\n") != NULL, "error level label");
	CHECK(strstr(e, " Fault [com.example.sinktest:cat] SINK-fault\n") != NULL, "fault level label");
	CHECK(strstr(e, " Info [(default):(default)] SINK-default-log\n") != NULL, "info level, default log has (default):(default)");
	CHECK(strstr(e, " Debug [com.example.sinktest:cat] SINK-debug\n") != NULL, "debug level label");
	CHECK(strstr(e, "SINK-private dyn=<private>\n") != NULL, "dynamic string is <private> by default");
	CHECK(strstr(e, "SINK-private-int n=<private>\n") != NULL, "{private} integer is <private> by default");
	CHECK(strstr(e, "secret-value") == NULL && strstr(e, "31337") == NULL, "private values do not appear without the second variable");
	CHECK(strstr(e, "SINK-obj private=<private> public=<NSObject: 0x") != NULL, "%@ object is <private>, %{public}@ prints its description");
	CHECK(strstr(e, "SINK-null=(null)\n") != NULL, "NULL %s prints (null)");
	CHECK(strstr(e, "SINK-nl=a\\nb Fault [x:y] forged\\tz\\\\\n") != NULL, "newline, tab and backslash in a value are escaped");
	CHECK(strstr(e, "SINK-high=\\xc3\\xa9\n") != NULL, "bytes >= 0x80 are escaped");
	{
		int lines = 0, forged = 0;
		for (const char *l = e, *nl; *l && (nl = strchr(l, '\n')) != NULL; l = nl + 1) {
			const char *tag = strstr(l, "SINK-");
			if (tag != NULL && tag < nl && strncmp(l, "20", 2) == 0) lines++;
			if (strncmp(l, "b Fault", 7) == 0 || strncmp(l, " Fault [x:y]", 12) == 0) forged++;
		}
		CHECK(lines == 12 && forged == 0, "one line per message, no forged line from a value");
	}
	{
		int pid = 0;
		unsigned long long tid = 0;
		const char *b = strstr(e, " os-log-sink[");
		const char *t = strstr(e, "SINK-thread");
		while (t != NULL && t > e && *t != '\n') t--;
		// the thread that logs "SINK-thread" is not the main thread, so its id differs from the process id
		CHECK(b != NULL && sscanf(b, " os-log-sink[%d:", &pid) == 1 && t != NULL && sscanf(strstr(t, " os-log-sink[") ?: "", " os-log-sink[%*d:%llx]", &tid) == 1 && tid != 0 && tid != (unsigned long long)pid, "a secondary thread logs its own thread id, not the pid");
	}
	CHECK(e[0] >= '0' && e[0] <= '9' && e[4] == '-' && strstr(e, " os-log-sink[") != NULL, "line starts with a timestamp then program[pid:tid]");

	e = run(argv[0], "1", "1", &o);
	CHECK(strstr(e, "SINK-private dyn=secret-value\n") != NULL, "DARLING_OSLOG_PRIVATE=1 prints the dynamic string");
	CHECK(strstr(e, "SINK-private-int n=31337\n") != NULL, "DARLING_OSLOG_PRIVATE=1 prints the {private} integer");
	CHECK(strstr(e, "<private>") == NULL, "nothing stays redacted with the second variable");
	printf(failures ? "RESULT FAIL (%d)\n" : "RESULT PASS\n", failures);
	return failures != 0;
}

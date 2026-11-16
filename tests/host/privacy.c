#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Privacy of os_log_decode_buffer(): items carry the privacy bits 0 unset, 1 private, 2 public in the item header
// byte ((type << 4) | privacy). Unset means private for strings and public for integers. The wrapper follows the
// compile-time OS_LOG_PRIVACY default (WRAPPER_SHOWS is 1 when the unpack_buffer.m under test was built with 0).

char *os_log_decode_buffer(const char *formatString, uint8_t *buffer, uint32_t bufferSize);
char *os_log_decode_buffer_privacy(const char *formatString, uint8_t *buffer, uint32_t bufferSize, bool showPrivate);

static int failures;
static uint8_t buf[64];
static int n;

static void begin(void) { n = 0; buf[n++] = 0; buf[n++] = 1; }
static void putString(int privacy, const char *s)
{
	uint64_t p = (uint64_t)(uintptr_t)s;
	buf[n++] = (uint8_t)(2 << 4 | privacy);
	buf[n++] = sizeof p;
	memcpy(&buf[n], &p, sizeof p);
	n += sizeof p;
}
static void putInt(int privacy, int32_t v)
{
	buf[n++] = (uint8_t)(0 << 4 | privacy);
	buf[n++] = sizeof v;
	memcpy(&buf[n], &v, sizeof v);
	n += sizeof v;
}

static void expect(const char *name, char *got, const char *want)
{
	if (strcmp(got, want) != 0) {
		fprintf(stderr, "FAIL %s: got [%s], want [%s]\n", name, got, want);
		failures++;
	}
	free(got);
}

static void all(const char *name, const char *fmt, const char *redacted, const char *shown)
{
	expect(name, os_log_decode_buffer_privacy(fmt, buf, (uint32_t)n, false), redacted);
	expect(name, os_log_decode_buffer_privacy(fmt, buf, (uint32_t)n, true), shown);
	expect(name, os_log_decode_buffer(fmt, buf, (uint32_t)n), WRAPPER_SHOWS ? shown : redacted);
}

int main(void)
{
	begin(); putString(0, "secret"); all("%s unset", "%s", "<private>", "secret");
	begin(); putString(1, "secret"); all("%s private", "%{private}s", "<private>", "secret");
	begin(); putString(2, "secret"); all("%s public", "%{public}s", "secret", "secret");
	begin(); putInt(0, 42);          all("%d unset", "%d", "42", "42");
	begin(); putInt(1, 42);          all("%d private", "%{private}d", "<private>", "42");
	begin(); putInt(2, 42);          all("%d public", "%{public}d", "42", "42");
	if (failures)
		return 1;
	printf("PASS privacy (wrapper shows private: %d)\n", WRAPPER_SHOWS);
	return 0;
}

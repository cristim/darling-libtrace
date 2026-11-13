#include <mach/mach_time.h>
#include <os/log_private.h>
#include <time.h>

// Callers (CoreFoundation's os_log helpers, for one) size a buffer with _os_log_pack_size, hand it to
// _os_log_pack_fill and write their encoded arguments through the returned pointer, so the pointer
// must lead into that buffer.

size_t
_os_log_pack_size(size_t os_log_format_buffer_size)
{
	return sizeof(struct os_log_pack_s) + os_log_format_buffer_size;
}

// saved_errno is not stored: the pack has no field for it. This build has no log backend to read it back.
uint8_t *
_os_log_pack_fill(os_log_pack_t pack, size_t size, int saved_errno, const void *dso, const char *format)
{
	(void)size;
	(void)saved_errno;
	pack->olp_continuous_time = mach_continuous_time();
	clock_gettime(CLOCK_REALTIME, &pack->olp_wall_time);
	pack->olp_mh = dso;
	pack->olp_pc = __builtin_return_address(0);
	pack->olp_format = format;
	return pack->olp_data;
}

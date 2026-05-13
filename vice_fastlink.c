#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <netdb.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/time.h>
#include <unistd.h>

#include "vice_fastlink.h"

#define DEFAULT_HOST "127.0.0.1"
#define DEFAULT_PORT "6510"
#define READ_BUFFER_SIZE 65536
#define MONITOR_WRITE_CHUNK 32

static char vice_host[128] = DEFAULT_HOST;
static char vice_port[16] = DEFAULT_PORT;
static int backend_ready = 0;
static int monitor_fd = -1;
static int batch_mode = 0;
static int trace_monitor = 0;
static FILE *trace_file = NULL;

static int read_response(int fd, char *buf, size_t buflen);

static int
wait_for_readable(int fd, long usec)
{
	fd_set readfds;
	struct timeval tv;

	FD_ZERO(&readfds);
	FD_SET(fd, &readfds);
	tv.tv_sec = usec / 1000000;
	tv.tv_usec = usec % 1000000;
	return select(fd + 1, &readfds, NULL, NULL, &tv);
}

static void
backend_error(const char *fmt, ...)
{
	va_list ap;

	fprintf(stderr, "fredvice: ");
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fprintf(stderr, "\n");
}

static void
configure_endpoint(void)
{
	const char *env;
	char *colon;
	size_t len;

	env = getenv("FREDVICE_HOST");
	if (env != NULL && *env != '\0') {
		strncpy(vice_host, env, sizeof(vice_host) - 1);
		vice_host[sizeof(vice_host) - 1] = '\0';
	}
	env = getenv("FREDVICE_PORT");
	if (env != NULL && *env != '\0') {
		strncpy(vice_port, env, sizeof(vice_port) - 1);
		vice_port[sizeof(vice_port) - 1] = '\0';
	}
	env = getenv("FREDVICE_MONITOR");
	if (env != NULL && *env != '\0') {
		colon = strrchr(env, ':');
		if (colon != NULL && colon[1] != '\0') {
			len = colon - env;
			if (len >= sizeof(vice_host))
				len = sizeof(vice_host) - 1;
			memcpy(vice_host, env, len);
			vice_host[len] = '\0';
			strncpy(vice_port, colon + 1, sizeof(vice_port) - 1);
			vice_port[sizeof(vice_port) - 1] = '\0';
		}
	}
	env = getenv("FREDVICE_TRACE");
	trace_monitor = env != NULL && *env != '\0' && strcmp(env, "0") != 0;
	if (trace_monitor) {
		const char *path = getenv("FREDVICE_TRACE_FILE");
		if (path == NULL) path = "/tmp/fredvice-trace.log";
		trace_file = fopen(path, "w");
		if (trace_file == NULL) trace_file = stderr;
	}
}

static int
connect_monitor(void)
{
	struct addrinfo hints;
	struct addrinfo *result;
	struct addrinfo *rp;
	int fd;
	int rc;

	if (monitor_fd >= 0)
		return monitor_fd;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	rc = getaddrinfo(vice_host, vice_port, &hints, &result);
	if (rc != 0) {
		backend_error("cannot resolve VICE monitor %s:%s: %s",
		    vice_host, vice_port, gai_strerror(rc));
		return -1;
	}
	fd = -1;
	for (rp = result; rp != NULL; rp = rp->ai_next) {
		fd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
		if (fd < 0)
			continue;
		if (connect(fd, rp->ai_addr, rp->ai_addrlen) == 0)
			break;
		close(fd);
		fd = -1;
	}
	freeaddrinfo(result);
	if (fd < 0) {
		backend_error("cannot connect to VICE monitor at %s:%s", vice_host,
		    vice_port);
		return -1;
	}
	monitor_fd = fd;
	/* Eat VICE's initial register-dump / prompt so the first real
	   command's response isn't mixed with the greeting. */
	{
		struct timeval short_tv;
		char drain[4096];

		short_tv.tv_sec = 0;
		short_tv.tv_usec = 300000;
		setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &short_tv, sizeof(short_tv));
		while (recv(fd, drain, sizeof(drain), 0) > 0)
			;
		/* Restore normal 2-second read timeout for command responses. */
		short_tv.tv_sec = 2;
		short_tv.tv_usec = 0;
		setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &short_tv, sizeof(short_tv));
	}
	return fd;
}

static int
write_all(int fd, const char *buf, size_t len)
{
	ssize_t wrote;

	while (len > 0) {
		/* MSG_NOSIGNAL: return EPIPE instead of raising SIGPIPE */
		wrote = send(fd, buf, len, MSG_NOSIGNAL);
		if (wrote <= 0)
			return -1;
		buf += wrote;
		len -= wrote;
	}
	return 0;
}

static int
read_response(int fd, char *buf, size_t buflen)
{
	size_t used;
	ssize_t got;

	used = 0;
	while (used + 1 < buflen) {
		got = recv(fd, buf + used, buflen - used - 1, 0);
		if (got < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
			break;
		if (got <= 0)
			break;
		used += got;
		buf[used] = '\0';
		/* "-- Next?" is VICE's per-command end-of-response marker.
		   Commands that exit the monitor (g, x) don't emit it;
		   for those we rely on the timeout above. */
		if (strstr(buf, "Next?") != NULL)
			break;
	}
	buf[used] = '\0';
	if (trace_monitor && used > 0)
		fprintf(trace_file, "fredvice monitor recv:\n%s\n", buf);
	return (int)used;
}

static int
read_discard_response(int fd)
{
	char buf[READ_BUFFER_SIZE];
	size_t used;
	ssize_t got;
	int saw_prompt;

	used = 0;
	saw_prompt = 0;
	while (used + 1 < sizeof(buf)) {
		if (wait_for_readable(fd, saw_prompt ? 25000 : 2000000) <= 0)
			break;
		got = recv(fd, buf + used, sizeof(buf) - used - 1, 0);
		if (got <= 0)
			break;
		used += got;
		buf[used] = '\0';
		if (strstr(buf, "(C:$") != NULL || strstr(buf, "Next?") != NULL)
			saw_prompt = 1;
	}
	buf[used] = '\0';
	if (trace_monitor && used > 0)
		fprintf(trace_file, "fredvice monitor recv:\n%s\n", buf);
	return (int)used;
}

static int
monitor_command(const char *command, char *response, size_t response_size)
{
	int fd;
	int rc;

	fd = connect_monitor();
	if (fd < 0)
		return 0;
	if (trace_monitor)
		fprintf(trace_file, "fredvice monitor send: %s", command);
	rc = write_all(fd, command, strlen(command));
	if (rc == 0) {
		if (response != NULL && response_size > 0)
			read_response(fd, response, response_size);
		else
			read_discard_response(fd);
	}
	if (rc != 0) {
		if (monitor_fd >= 0) {
			close(monitor_fd);
			monitor_fd = -1;
		} else {
			close(fd);
		}
	}
	return rc == 0;
}

static void
monitor_disconnect(void)
{
	if (monitor_fd >= 0) {
		if (!batch_mode) {
			char response[1024];

			write_all(monitor_fd, "x\n", 2);
			read_response(monitor_fd, response, sizeof(response));
		}
		close(monitor_fd);
		monitor_fd = -1;
	}
}

void
vice_begin_batch(void)
{
	batch_mode = 1;
}

void
vice_end_batch(void)
{
	batch_mode = 0;
}

void
vice_close_monitor(void)
{
	if (monitor_fd >= 0) {
		close(monitor_fd);
		monitor_fd = -1;
	}
}

static int
send_memory_chunk(word addr, const byte *buf, int len)
{
	char command[1024];
	char *p;
	int i;

	p = command;
	p += sprintf(p, "> %04x", addr);
	for (i = 0; i < len; ++i)
		p += sprintf(p, " %02x", buf[i]);
	sprintf(p, "\n");
	return monitor_command(command, NULL, 0);
}

static int
hex_value(int c)
{
	if ('0' <= c && c <= '9')
		return c - '0';
	if ('a' <= c && c <= 'f')
		return c - 'a' + 10;
	if ('A' <= c && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

static int
parse_memory_response(const char *response, byte *buf, int len)
{
	const char *p;
	int count;
	int hi;
	int lo;

	count = 0;
	p = response;
	while (*p != '\0' && count < len) {
		if (*p == '>' || *p == '.') {
			while (*p != '\0' && *p != '\n' && *p != ':')
				++p;
			if (*p == ':') {
				++p;
				while (isxdigit((unsigned char)*p))
					++p;
			}
		}
		while (*p != '\0' && *p != '\n' && count < len) {
			while (*p != '\0' && *p != '\n' && !isxdigit((unsigned char)*p))
				++p;
			if (!isxdigit((unsigned char)p[0]) ||
			    !isxdigit((unsigned char)p[1]))
				break;
			hi = hex_value(p[0]);
			lo = hex_value(p[1]);
			if (hi < 0 || lo < 0)
				break;
			buf[count++] = (byte)((hi << 4) | lo);
			p += 2;
		}
		while (*p != '\0' && *p != '\n')
			++p;
		if (*p == '\n')
			++p;
	}
	return count == len;
}

int
Init(int card, int port)
{
	(void)card;
	(void)port;
	configure_endpoint();
	backend_ready = 1;
	return backend_ready;
}

void
Finish(void)
{
	vice_end_batch();
	if (monitor_fd >= 0) {
		close(monitor_fd);
		monitor_fd = -1;
	}
	backend_ready = 0;
}

void
down(byte *buf, word len, word addr)
{
	word offset;
	int chunk;

	if (!backend_ready)
		return;
	for (offset = 0; offset < len; offset += chunk) {
		chunk = len - offset;
		if (chunk > MONITOR_WRITE_CHUNK)
			chunk = MONITOR_WRITE_CHUNK;
		if (!send_memory_chunk((word)(addr + offset), buf + offset, chunk)) {
			backend_error("failed writing C64 memory at $%04x",
			    (unsigned)(addr + offset));
			backend_ready = 0;
			return;
		}
	}
}

void
up(byte *buf, word len, word addr)
{
	char command[128];
	char response[READ_BUFFER_SIZE];

	if (!backend_ready)
		return;
	snprintf(command, sizeof(command), "m %04x %04x\n", addr,
	    (word)(addr + len - 1));
	if (!monitor_command(command, response, sizeof(response)) ||
	    !parse_memory_response(response, buf, len)) {
		backend_error("failed reading C64 memory at $%04x", (unsigned)addr);
		backend_ready = 0;
	}
}

void
Cont(void)
{
	char response[1024];

	if (!backend_ready)
		return;
	monitor_command("x\n", response, sizeof(response));
}

int
vice_goto(word addr)
{
	char command[64];
	char response[1024];
	int result;

	if (!backend_ready)
		return 0;
	snprintf(command, sizeof(command), "g $%04x\n", addr);
	result = monitor_command(command, response, sizeof(response));
	/* VICE exits monitor mode after g; close our side so the next
	   down()/up()/Cont() call reconnects cleanly. */
	vice_close_monitor();
	return result;
}

int
vice_load_prg(const char *path)
{
	char command[1024];
	char response[4096];
	char escaped[768];
	size_t i;
	size_t j;
	FILE *f;
	int lo, hi;
	word base;

	/* read the 2-byte PRG load address from the file header */
	f = fopen(path, "rb");
	if (f == NULL) {
		backend_error("cannot open %s", path);
		return 0;
	}
	lo = fgetc(f);
	hi = fgetc(f);
	fclose(f);
	if (lo < 0 || hi < 0) {
		backend_error("cannot read PRG header from %s", path);
		return 0;
	}
	base = (word)(lo | (hi << 8));

	j = 0;
	for (i = 0; path[i] != '\0' && j + 2 < sizeof(escaped); ++i) {
		if (path[i] == '"' || path[i] == '\\')
			escaped[j++] = '\\';
		escaped[j++] = path[i];
	}
	escaped[j] = '\0';
	/* VICE's bload with an explicit address loads the raw file bytes
	   including the 2-byte PRG load-address header at that address.
	   Back up by 2 so the header lands at $07fe/$07ff (harmless) and
	   Reno's code arrives at the correct base address. */
	snprintf(command, sizeof(command), "bload \"%s\" 0 $%04x\n",
	    escaped, (word)(base - 2));
	if (!monitor_command(command, response, sizeof(response)))
		return 0;
	if (strstr(response, "Loading") == NULL) {
		backend_error("bload failed: %s", response);
		return 0;
	}
	return 1;
}

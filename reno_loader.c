#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "vice_fastlink.h"

static int
read_word(const byte *buf, long size, long *offset, word *out)
{
	if (*offset + 2 > size)
		return 0;
	*out = (word)(buf[*offset] | (buf[*offset + 1] << 8));
	*offset += 2;
	return 1;
}

static byte *
read_file(const char *path, long *size_out)
{
	FILE *f;
	long size;
	byte *buf;

	f = fopen(path, "rb");
	if (f == NULL)
		return NULL;
	if (fseek(f, 0, SEEK_END) != 0) {
		fclose(f);
		return NULL;
	}
	size = ftell(f);
	if (size < 0) {
		fclose(f);
		return NULL;
	}
	if (fseek(f, 0, SEEK_SET) != 0) {
		fclose(f);
		return NULL;
	}
	buf = malloc(size);
	if (buf == NULL) {
		fclose(f);
		return NULL;
	}
	if (fread(buf, 1, size, f) != (size_t)size) {
		free(buf);
		fclose(f);
		return NULL;
	}
	fclose(f);
	*size_out = size;
	return buf;
}

static int
scan_a65(const byte *image, long size, word *entry_out, word *base_out,
    word *end_out, long *first_segment_out)
{
	long offset;
	word marker;
	word start;
	word end;
	word entry;
	byte zero;
	word base;
	word high;

	offset = 0;
	if (!read_word(image, size, &offset, &marker) || marker != 0xffff)
		return 0;
	if (!read_word(image, size, &offset, &entry) ||
	    !read_word(image, size, &offset, &start) || offset >= size)
		return 0;
	zero = image[offset++];
	if (entry != start || zero != 0)
		return 0;
	base = 0xffff;
	high = 0;
	*first_segment_out = offset;
	while (offset < size) {
		long count;

		if (!read_word(image, size, &offset, &start) ||
		    !read_word(image, size, &offset, &end))
			return 0;
		if (end < start)
			return 0;
		count = end - start + 1;
		if (offset + count > size)
			return 0;
		if (start < base)
			base = start;
		if (end > high)
			high = end;
		offset += count;
	}
	*entry_out = entry;
	*base_out = base;
	*end_out = high;
	return 1;
}

static int
write_prg_from_a65(const char *a65_path, char *prg_path, size_t prg_path_size,
    word *entry_out)
{
	byte *image;
	byte *payload;
	long size;
	long offset;
	long first_segment;
	word base;
	word high;
	word start;
	word end;
	int fd;
	FILE *f;
	long payload_size;

	image = read_file(a65_path, &size);
	if (image == NULL) {
		fprintf(stderr, "fredvice: cannot read %s: %s\n", a65_path,
		    strerror(errno));
		return 0;
	}
	if (!scan_a65(image, size, entry_out, &base, &high, &first_segment)) {
		fprintf(stderr, "fredvice: %s is not an A65/Slinky load file\n",
		    a65_path);
		free(image);
		return 0;
	}
	payload_size = high - base + 1;
	payload = calloc(payload_size, 1);
	if (payload == NULL) {
		free(image);
		return 0;
	}
	offset = first_segment;
	while (offset < size) {
		long count;

		read_word(image, size, &offset, &start);
		read_word(image, size, &offset, &end);
		count = end - start + 1;
		memcpy(payload + start - base, image + offset, count);
		offset += count;
	}
	snprintf(prg_path, prg_path_size, "/tmp/fredvice-reno-XXXXXX.prg");
	fd = mkstemps(prg_path, 4);
	if (fd < 0) {
		fprintf(stderr, "fredvice: cannot create temp PRG: %s\n",
		    strerror(errno));
		free(payload);
		free(image);
		return 0;
	}
	f = fdopen(fd, "wb");
	if (f == NULL) {
		close(fd);
		unlink(prg_path);
		free(payload);
		free(image);
		return 0;
	}
	fputc(base & 0xff, f);
	fputc(base >> 8, f);
	fwrite(payload, 1, payload_size, f);
	fclose(f);
	fprintf(stderr,
	    "fredvice: converted %s to %s, load $%04x-$%04x, entry $%04x\n",
	    a65_path, prg_path, base, high, *entry_out);
	free(payload);
	free(image);
	return 1;
}

int
vice_load_a65(const char *path, word *entry_out)
{
	byte *image;
	long size;
	long offset;
	word marker;
	word start;
	word end;
	word entry;
	byte zero;
	int segments;

	image = read_file(path, &size);
	if (image == NULL) {
		fprintf(stderr, "fredvice: cannot read %s: %s\n", path,
		    strerror(errno));
		return 0;
	}
	offset = 0;
	if (!read_word(image, size, &offset, &marker) || marker != 0xffff) {
		fprintf(stderr, "fredvice: %s is not an A65/Slinky load file\n",
		    path);
		free(image);
		return 0;
	}
	if (!read_word(image, size, &offset, &entry) ||
	    !read_word(image, size, &offset, &start) || offset >= size) {
		fprintf(stderr, "fredvice: %s has a truncated entry record\n", path);
		free(image);
		return 0;
	}
	zero = image[offset++];
	if (entry != start || zero != 0) {
		fprintf(stderr, "fredvice: %s has an unexpected entry record\n",
		    path);
		free(image);
		return 0;
	}
	segments = 0;
	while (offset < size) {
		long count;

		if (!read_word(image, size, &offset, &start) ||
		    !read_word(image, size, &offset, &end)) {
			fprintf(stderr, "fredvice: %s has a truncated segment header\n",
			    path);
			free(image);
			return 0;
		}
		if (end < start) {
			fprintf(stderr, "fredvice: %s has descending segment $%04x-$%04x\n",
			    path, start, end);
			free(image);
			return 0;
		}
		count = end - start + 1;
		if (offset + count > size) {
			fprintf(stderr, "fredvice: %s segment $%04x-$%04x overruns file\n",
			    path, start, end);
			free(image);
			return 0;
		}
		down(image + offset, (word)count, start);
		offset += count;
		++segments;
	}
	if (entry_out != NULL)
		*entry_out = entry;
	fprintf(stderr, "fredvice: loaded %d Reno segment(s), entry $%04x\n",
	    segments, entry);
	free(image);
	return 1;
}

int
fred_load_reno(const char *path)
{
	word entry;
	char prg_path[256];
	int ok;

	if (!write_prg_from_a65(path, prg_path, sizeof(prg_path), &entry))
		return 0;
	ok = vice_load_prg(prg_path);
	unlink(prg_path);
	if (!ok)
		return 0;
	if (!vice_goto(entry))
		return 0;
	/* Give Reno time to complete its init sequence before Fred
	   starts poking the communication memory slots. */
	usleep(500000);
	return 1;
}

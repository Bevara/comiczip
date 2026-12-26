/*
 *			GPAC - Multimedia Framework C SDK
 *
 *  This file is part of GPAC / comic book demultiplexer filters.
 *
 *  Reads a ZIP or TAR archive and extracts one of its pages, in the order of
 *  their names. The only compression of comic books in ZIP is deflate,
 *  undone by zlib, which the solver holds.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "comic_page.h"

typedef struct
{
	double offset, packed, size; /* offset: of the local header */
	unsigned int method, flags;
	unsigned long crc;
} Entry;

static unsigned int u16(const unsigned char *p) { return p[0] | (p[1] << 8); }
static double u32(const unsigned char *p) { return u16(p) + 65536.0 * u16(p + 2); }
static double u64(const unsigned char *p) { return u32(p) + 4294967296.0 * u32(p + 4); }

static void copy_name(char *out, size_t room, const unsigned char *in, size_t len)
{
	if (len >= room)
		len = room - 1;
	memcpy(out, in, len);
	out[len] = 0;
}

/* ------------------------------------------------------------------- ZIP */

/* The sizes that do not fit in the header are in a field of their own. */
static void zip64_sizes(Entry *e, const unsigned char *x, size_t extra)
{
	while (extra >= 4 && extra - 4 >= u16(x + 2))
	{
		size_t n = u16(x + 2);
		if (u16(x) == 1)
		{
			const unsigned char *q = x + 4, *end = q + n;
			double *values[3];
			int i;
			values[0] = &e->size;
			values[1] = &e->packed;
			values[2] = &e->offset;
			for (i = 0; i < 3; i++)
			{
				if (*values[i] == 4294967295.0 && end - q >= 8)
				{
					*values[i] = u64(q);
					q += 8;
				}
			}
		}
		x += 4 + n;
		extra -= 4 + n;
	}
}

/* An entry of the list of files, or the header in front of a file; and where
 * its name is. Returns the size of the whole, 0 if it is not one. */
static size_t zip_entry(const unsigned char *data, size_t size, size_t at, Entry *e, const unsigned char **name, size_t *len)
{
	const unsigned char *h = data + at, *f;
	size_t fixed, extra, comment = 0;
	if (size - at >= 46 && !memcmp(h, "PK\1\2", 4))
	{
		fixed = 46;
		f = h + 8;
		comment = u16(h + 32);
		e->offset = u32(h + 42);
	}
	else if (size - at >= 30 && !memcmp(h, "PK\3\4", 4))
	{
		fixed = 30;
		f = h + 6;
		e->offset = (double)at;
	}
	else
		return 0;
	/* both hold the same fields, in the same order */
	e->flags = u16(f);
	e->method = u16(f + 2);
	e->crc = (unsigned long)u32(f + 8);
	e->packed = u32(f + 12);
	e->size = u32(f + 16);
	*len = u16(f + 20);
	extra = u16(f + 22);
	if (size - at - fixed < *len + extra + comment)
		return 0;
	*name = h + fixed;
	zip64_sizes(e, h + fixed + *len, extra);
	return fixed + *len + extra + comment;
}

/* A file of the archive. */
static int zip_add(CBAPage *page, const Entry *e, const unsigned char *text, size_t len, size_t at, int *encrypted)
{
	char name[1024];
	if (e->flags & 1)
	{
		*encrypted = 1;
		return CBA_OK;
	}
	copy_name(name, sizeof(name), text, len);
	return cba_add(page, name, (double)at);
}

/* The list of files at the end of the archive. Returns -1 if there is none. */
static int zip_directory(const unsigned char *data, size_t size, CBAPage *page, int *encrypted)
{
	size_t i, at;
	double count, start;

	if (size < 22)
		return -1;
	/* before a comment of 64 kB at most */
	for (i = size - 22; memcmp(data + i, "PK\5\6", 4); i--)
		if (!i || size - i > 22 + 65535)
			return -1;
	count = u16(data + i + 10);
	start = u32(data + i + 16);
	if ((count == 65535 || start == 4294967295.0) && i >= 20 && !memcmp(data + i - 20, "PK\6\7", 4))
	{
		double r = u64(data + i - 12);
		if (r + 56 > (double)size || memcmp(data + (size_t)r, "PK\6\6", 4))
			return -1;
		count = u64(data + (size_t)r + 32);
		start = u64(data + (size_t)r + 48);
	}
	if (start > (double)size)
		return -1;
	if (count > MAX_ENTRIES)
		count = MAX_ENTRIES;
	for (at = (size_t)start; count > 0; count--)
	{
		const unsigned char *name;
		size_t len, n;
		Entry e;
		n = size - at < 4 || memcmp(data + at, "PK\1\2", 4) ? 0 : zip_entry(data, size, at, &e, &name, &len);
		if (!n)
			break;
		if (zip_add(page, &e, name, len, at, encrypted))
			return CBA_ERR_MEMORY;
		at += n;
	}
	if (count > 0)
		snprintf(page->message, sizeof(page->message), "the list of files is cut short");
	return CBA_OK;
}

/* Without a list, as in a file cut short, each file still has its header. */
static int zip_scan(const unsigned char *data, size_t size, CBAPage *page, int *encrypted)
{
	size_t at = 0, len, n;
	const unsigned char *name;
	unsigned int i;
	Entry e;

	snprintf(page->message, sizeof(page->message), "the list of files is missing");
	for (i = 0; i < MAX_ENTRIES; i++)
	{
		n = zip_entry(data, size, at, &e, &name, &len);
		/* bit 3: the sizes come after the data, wherever that ends */
		if (!n || (e.flags & 8) || e.packed > (double)(size - at - n))
			break;
		if (zip_add(page, &e, name, len, at, encrypted))
			return CBA_ERR_MEMORY;
		at += n + (size_t)e.packed;
	}
	return CBA_OK;
}

static int inflate_page(CBAPage *page, const unsigned char *in, size_t packed)
{
	z_stream z;
	int res;
	memset(&z, 0, sizeof(z));
	if (inflateInit2(&z, -15) != Z_OK)
		return CBA_ERR_MEMORY;
	z.next_in = (Bytef *)in;
	z.avail_in = (uInt)packed;
	z.next_out = page->data;
	z.avail_out = (uInt)page->size;
	res = inflate(&z, Z_FINISH);
	page->size -= z.avail_out;
	inflateEnd(&z);
	return res == Z_STREAM_END && !z.avail_out ? CBA_OK : CBA_ERR_PAGE;
}

static int zip_extract(const unsigned char *data, size_t size, const Entry *e, CBAPage *page)
{
	const unsigned char *h;
	size_t at;
	int res = CBA_OK;

	if (e->offset + 30 > (double)size)
		return CBA_ERR_PAGE;
	h = data + (size_t)e->offset;
	if (memcmp(h, "PK\3\4", 4))
		return CBA_ERR_PAGE;
	at = (size_t)e->offset + 30 + u16(h + 26) + u16(h + 28);
	if (at > size || e->packed > (double)(size - at))
	{
		snprintf(page->message, sizeof(page->message), "the archive is cut short");
		return CBA_ERR_PAGE;
	}
	if (e->method != 0 && e->method != 8)
	{
		snprintf(page->message, sizeof(page->message), "compression %u is not read", e->method);
		return CBA_ERR_PAGE;
	}
	/* deflate cannot do better than 1032 to 1: checked before the size
	 * announced is allocated */
	if (!e->size || e->size > (double)MAX_PAGE_SIZE || e->size > e->packed * 1032 + 64 || (!e->method && e->size != e->packed))
	{
		snprintf(page->message, sizeof(page->message), "its size is wrong");
		return CBA_ERR_PAGE;
	}
	page->size = (size_t)e->size;
	page->data = malloc(page->size);
	if (!page->data)
		return CBA_ERR_MEMORY;
	if (e->method)
		res = inflate_page(page, data + at, (size_t)e->packed);
	else
		memcpy(page->data, data + at, page->size);
	if (res == CBA_ERR_PAGE || (!res && crc32(0, page->data, (uInt)page->size) != e->crc))
	{
		snprintf(page->message, sizeof(page->message), "damaged data");
		res = CBA_ERR_PAGE;
	}
	return res;
}

/* ------------------------------------------------------------------- TAR */

/* Octal digits, or the number itself if its first bit is set. */
static double tar_number(const unsigned char *p, int len)
{
	double v = 0;
	int i;
	if (p[0] & 0x80)
	{
		for (i = 1; i < len; i++)
			v = v * 256 + p[i];
		return v;
	}
	for (i = 0; i < len && p[i] == ' '; i++)
		;
	for (; i < len && p[i] >= '0' && p[i] <= '7'; i++)
		v = v * 8 + (p[i] - '0');
	return v;
}

static int is_tar_header(const unsigned char *h)
{
	unsigned int sum = 0, i;
	for (i = 0; i < 512; i++)
		sum += i >= 148 && i < 156 ? ' ' : h[i];
	return h[0] && tar_number(h + 148, 8) == sum;
}

static size_t text_length(const unsigned char *p, size_t max)
{
	size_t n = 0;
	while (n < max && p[n])
		n++;
	return n;
}

/* "27 path=folder/page.jpg\n", among other lines of that kind */
static void pax_path(const unsigned char *p, size_t size, char *name, size_t room)
{
	while (size)
	{
		size_t len = 0, i = 0;
		while (i < size && i < 9 && p[i] >= '0' && p[i] <= '9')
			len = len * 10 + (p[i++] - '0');
		if (i >= size || p[i] != ' ' || len <= i + 1 || len > size)
			return;
		if (len - i > 6 && !memcmp(p + i + 1, "path=", 5))
			copy_name(name, room, p + i + 6, len - i - 7);
		p += len;
		size -= len;
	}
}

/* Returns how many files there are, -1 if memory lacks. */
static int tar_list(const unsigned char *data, size_t size, CBAPage *page)
{
	char name[1024], other[1024] = "";
	size_t at = 0;
	unsigned int n;

	for (n = 0; n < MAX_ENTRIES && size - at >= 512 && is_tar_header(data + at); n++)
	{
		const unsigned char *h = data + at;
		double len = tar_number(h + 124, 12);
		int type = h[156];
		size_t body;
		at += 512;
		if (len > (double)(size - at))
		{
			snprintf(page->message, sizeof(page->message), "the archive is cut short");
			break;
		}
		body = (size_t)len;
		if (type == 'L') /* the next name, too long for its header */
			copy_name(other, sizeof(other), data + at, text_length(data + at, body));
		else if (type == 'x')
			pax_path(data + at, body, other, sizeof(other));
		else
		{
			if (type == '0' || type == 0 || type == '7')
			{
				if (other[0])
					strcpy(name, other);
				else
				{
					size_t k = 0;
					if (!memcmp(h + 257, "ustar\0", 6) && h[345])
					{
						k = text_length(h + 345, 155);
						memcpy(name, h + 345, k);
						name[k++] = '/';
					}
					copy_name(name + k, sizeof(name) - k, h, text_length(h, 100));
				}
				if (len && cba_add(page, name, (double)(at - 512)))
					return -1;
			}
			other[0] = 0;
		}
		at += body;
		body = (512 - body % 512) % 512;
		at = body > size - at ? size : at + body;
	}
	return (int)n;
}

/* ------------------------------------------------------------------------ */

int cba_read_page(const unsigned char *data, size_t size, unsigned int item, CBAPage *page)
{
	double where;
	int encrypted = 0, res, zip;

	memset(page, 0, sizeof(*page));
	zip = size >= 4 && (!memcmp(data, "PK\3\4", 4) || !memcmp(data, "PK\5\6", 4));
	if (zip)
	{
		res = zip_directory(data, size, page, &encrypted);
		if (res < 0)
			res = zip_scan(data, size, page, &encrypted);
		if (res)
			return res;
	}
	else
	{
		res = tar_list(data, size, page);
		if (res <= 0)
			return res ? CBA_ERR_MEMORY : CBA_ERR_ARCHIVE;
	}
	if (!page->pages)
		return encrypted ? CBA_ERR_ENCRYPTED : CBA_ERR_NO_PAGE;
	where = cba_choose(page, item);
	if (where < 0)
		return CBA_ERR_ITEM;
	if (zip)
	{
		const unsigned char *name;
		size_t len;
		Entry e;
		if (!zip_entry(data, size, (size_t)where, &e, &name, &len))
			return CBA_ERR_PAGE;
		return zip_extract(data, size, &e, page);
	}
	data += (size_t)where;
	if (tar_number(data + 124, 12) > (double)MAX_PAGE_SIZE)
		return CBA_ERR_PAGE;
	page->size = (size_t)tar_number(data + 124, 12);
	page->data = malloc(page->size);
	if (!page->data)
		return CBA_ERR_MEMORY;
	memcpy(page->data, data + 512, page->size);
	return CBA_OK;
}

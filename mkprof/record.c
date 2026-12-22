/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#if defined(HAVE_NBCOMPAT_H)
#  include <nbcompat/config.h>
#  include <nbcompat/cdefs.h>
#  include <nbcompat/err.h>
#else
#  include <err.h>
#endif
#include <fcntl.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "panic.h"
#include "record.h"

typedef struct {
	uint8_t version;
} file_header;

struct record_reader {
	char *in_path;
	FILE *in;
	bool close_in;
	bool last_rec_valid;
	record last_rec;
};

static void record__destroy(record *r);
static file_header record_reader__read_header(record_reader *rr);
static uint8_t record_reader__read_uint8(record_reader *rr);
static uint_fast64_t record_reader__read_varuint(record_reader *rr);
static struct timespec record_reader__read_timespec(record_reader *rr);
static char *record_reader__read_string(record_reader *rr);

record_reader *
record_reader__new(const char *path)
{
	record_reader *rr = malloc(sizeof(record_reader));
	rr->in_path = strdup(path);
	passert(rr->in_path != NULL);
	rr->last_rec_valid = false;

	if (!strcmp(path, "-")) {
		rr->in = stdin;
		rr->close_in = false;
	}
	else {
		rr->in = fopen(path, "r");
		if (!rr->in)
			err(1, "Can't open `%s'", path);

		if (flock(fileno(rr->in), LOCK_SH | LOCK_NB) != 0)
			err(1, "Can't lock `%s'", path);

		rr->close_in = true;
	}

	const file_header hd = record_reader__read_header(rr);
	switch (hd.version) {
	case 1:
		break;
	default:
		errx(1, "Unknown file version in `%s': %"PRIu8, rr->in_path, hd.version);
	}
	return rr;
}

void
record_reader__free(record_reader *rr)
{
	free(rr->in_path);
	if (rr->close_in && rr->in)
		fclose(rr->in);
	if (rr->last_rec_valid)
		record__destroy(&rr->last_rec);
	free(rr);
}

const char*
record_reader__file_path(const record_reader *rr)
{
	return rr->in_path;
}

const record *
record_reader__next(record_reader *rr)
{
	const int type = getc(rr->in);
	if (type == EOF) {
		if (feof(rr->in)) {
			fclose(rr->in);
			rr->in = NULL;
			return NULL;
		}
		else {
			err(1, "Cannot read file `%s'", rr->in_path);
		}
	}

	if (rr->last_rec_valid)
		record__destroy(&rr->last_rec);

	record *r = &rr->last_rec;
	r->type = (uint8_t)type;
	r->process = record_reader__read_varuint(rr);
	if (type == RT_DEFINE_STRING)
		r->time = (struct timespec) {.tv_sec = 0, .tv_nsec = 0};
	else
		r->time = record_reader__read_timespec(rr);

	switch (r->type) {
	case RT_DEFINE_STRING:
		r->data.define_str.id = record_reader__read_varuint(rr);
		r->data.define_str.str = record_reader__read_string(rr);
		break;
	case RT_BEGIN_FILE:
		r->data.begin_file.path = record_reader__read_varuint(rr);
		break;
	case RT_END_FILE:
		break;
	case RT_BEGIN_INCLUDE:
		r->data.begin_include.line_no = record_reader__read_varuint(rr);
		r->data.begin_include.path = record_reader__read_varuint(rr);
		break;
	case RT_END_INCLUDE:
		break;
	case RT_VAR_ASSIGNMENT:
		r->data.var_assignment.line_no = record_reader__read_varuint(rr);
		r->data.var_assignment.var_name = record_reader__read_varuint(rr);
		r->data.var_assignment.duration = record_reader__read_timespec(rr);
		break;
	case RT_VAR_EXPANSION:
		r->data.var_expansion.path = record_reader__read_varuint(rr);
		r->data.var_expansion.line_no = record_reader__read_varuint(rr);
		r->data.var_expansion.duration = record_reader__read_timespec(rr);
		break;
	case RT_UNUSED_VARIABLE:
		r->data.unused_var.path = record_reader__read_varuint(rr);
		r->data.unused_var.line_no = record_reader__read_varuint(rr);
		r->data.unused_var.var_name = record_reader__read_varuint(rr);
		break;
	default:
		errx(1, "Unknown record type in `%s': %d", rr->in_path, type);
	}

	rr->last_rec_valid = true;
	return r;
}

static void
record__destroy(record *r)
{
	switch (r->type)
	{
	case RT_DEFINE_STRING:
		free(r->data.define_str.str);
		break;
	case RT_BEGIN_FILE:
	case RT_END_FILE:
	case RT_BEGIN_INCLUDE:
	case RT_END_INCLUDE:
	case RT_VAR_ASSIGNMENT:
	case RT_VAR_EXPANSION:
	case RT_UNUSED_VARIABLE:
		break;
	default:
		panic("Unknown record type: %d", r->type);
	}
}

static file_header
record_reader__read_header(record_reader *rr)
{
	file_header hd;
	if (fscanf(rr->in, "bmake-prof%c", &hd.version) < 1)
		errx(1, "File `%s' does not have a valid header", rr->in_path);
	return hd;
}

static uint8_t
record_reader__read_uint8(record_reader *rr)
{
	const int c = getc(rr->in);
	if (c == EOF)
		err(1, "Cannot read file `%s'", rr->in_path);

	return (uint8_t)c;
}

static uint_fast64_t
record_reader__read_varuint(record_reader *rr)
{
	uint_fast64_t n = 0;
	for (int i = 0;; i += 7) {
		const uint8_t o = record_reader__read_uint8(rr);
		n |= (uint_fast64_t)(o & 0x7F) << i;
		if ((o & 0x80) == 0)
			break;
	}
	return n;
}

static struct timespec
record_reader__read_timespec(record_reader *rr)
{
	const uint_fast64_t s = record_reader__read_varuint(rr);
	const uint_fast64_t ns = record_reader__read_varuint(rr);
	return (struct timespec) {
		.tv_sec = (time_t)s,
		.tv_nsec = (long)ns
	};
}

static char *
record_reader__read_string(record_reader *rr)
{
	size_t len = record_reader__read_varuint(rr);
	if (len > 4096)
		errx(1, "String too long: %"PRIuMAX, (uintmax_t)len);

	char *str = malloc(len + 1);
	passert(str != NULL);

	if (len > 0 && fread(str, len, 1, rr->in) == 0)
		err(1, "Cannot read file `%s'", rr->in_path);
	str[len] = '\0';

	return str;
}

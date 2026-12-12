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

#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#include "err.h"
#include "record.h"
#include "str.h"

struct record {
};

struct record_reader {
	char *in_path;
	FILE *in;
};

struct file_header {
	uint8_t version;
};
typedef struct file_header file_header;

static file_header record_reader_read_header(record_reader *in);

record_reader *
record_reader_new(const char *path)
{
	FILE *in;
	if (str_eq(path, "-")) {
		in = stdin;
	}
	else {
		in = fopen(path, "r");
		if (!in)
			die_errno(1, "Can't open `%s'", path);

		if (flock(fileno(in), LOCK_SH | LOCK_NB) != 0)
			die_errno(1, "Can't lock `%s'", path);
	}

	record_reader *rr = malloc(sizeof(record_reader));
	rr->in_path = strdup(path);
	rr->in = in;

	const file_header hd = record_reader_read_header(rr);
	switch (hd.version) {
	case 1:
		break;
	default:
		die(1, "Unknown file version in `%s': %"PRIu8, rr->in_path, hd.version);
	}
	return rr;
}

void
record_reader_free(record_reader *rr)
{
	free(rr->in_path);
	fclose(rr->in);
	free(rr);
}

static file_header
record_reader_read_header(record_reader *rr)
{
	file_header hd;
	if (fscanf(rr->in, "bmake-prof%c", &hd.version) < 1)
		die(1, "File `%s' does not have a valid header", rr->in_path);
	return hd;
}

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
#  include <nbcompat/stdlib.h>
#else
#  include <stdlib.h>
#endif
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "options.h"

static void
options__usage(void)
{
	printf("Usage: %s [OPTIONS...] [FILE]\n", getprogname());
	printf("\n");
	printf("  FILE     read the given file (default: mkprof.out)\n");
	printf("  -h       print this help\n");
	printf("  -o FILE  output the result to FILE (default: stdout)\n");
}

options *
options__new(int argc, char *argv[])
{
	options *opts = calloc(1, sizeof(options));

	int ch;
	while ((ch = getopt(argc, argv, "ho:")) != -1) {
		switch (ch) {
		case 'h':
			options__usage();
			exit(0);
		case 'o':
			opts->out_file = strdup(optarg);
			break;
		default:
			options__usage();
			exit(1);
		}
	}
	argc -= optind;
	argv += optind;

	switch (argc) {
	case 0:
		opts->in_file = strdup("mkprof.out");
		break;
	case 1:
		opts->in_file = strdup(argv[0]);
		break;
	default:
		options__usage();
		exit(1);
	}

	return opts;
}

void
options__free(options *opts)
{
	free(opts->in_file);
	free(opts->out_file);
	free(opts);
}

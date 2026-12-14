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
#include <inttypes.h>
#include <stdlib.h>
#include <sys/types.h>

#include "fasthash.h"
#include "hashmap.h"
#include "panic.h"
#include "statistics.h"
#include "vector.h"

static pid_t
pid_of(uint_fast64_t process)
{
	return (pid_t)(process >> 32);
}

/* We maintain a stack of makefile inclusion for each process. */
typedef struct makefile_frame {
	char *path; /* path to makefile */
	uint_fast64_t began_at;
} makefile_frame;
static void makefile_frame__init(makefile_frame *frame, const record *r);
static void makefile_frame__destroy(makefile_frame *frame);
VECTOR_DEFINE(frames, makefile_frame, &makefile_frame__destroy);

/* Per-process context */
typedef struct proc_ctx {
	uint_fast64_t total_spent;
	VECTOR_OF(frames) *stack;
} proc_ctx;
static void proc_ctx__init(proc_ctx *ctx);
static void proc_ctx__destroy(proc_ctx *ctx);
HASHMAP_DEFINE(
	contexts, uint_fast64_t, proc_ctx,
	&hashmap__uint_fast64_equal,
	&hashmap__uint_fast64_hash,
	&hashmap__uint_fast64_destroy,
	&proc_ctx__destroy);

typedef struct makefile_stats {
	size_t num_loaded;
	uint_fast64_t incl_load_time;
	uint_fast64_t excl_load_time;
} makefile_stats;
static void makefile_stats__init(makefile_stats *msg);
static void makefile_stats__destroy(makefile_stats *mst);
HASHMAP_DEFINE(
	mstats, char *, makefile_stats,
	&hashmap__string_equal,
	&hashmap__string_hash,
	&hashmap__string_destroy,
	&makefile_stats__destroy);

struct statistics {
	char *in_file;
	HASHMAP_OF(contexts) *contexts;
	HASHMAP_OF(mstats) *mstats;
};
static void statistics__got_begin_file(statistics *st, const record *r);
static void statistics__got_end_file(statistics *st, const record *r);

statistics *statistics__new(record_reader* rr)
{
	statistics *st = malloc(sizeof(*st));
	st->in_file = strdup(record_reader__file_path(rr));
	passert(st->in_file != NULL);
	st->contexts = hashmap__new(contexts)(HASHMAP_DEFAULT_LOAD_FACTOR);
	st->mstats = hashmap__new(mstats)(HASHMAP_DEFAULT_LOAD_FACTOR);

	const record* r;
	while ((r = record_reader__next(rr)) != NULL) {
		switch (r->type) {
		case RT_BEGIN_FILE:
			statistics__got_begin_file(st, r);
			break;
		case RT_END_FILE:
			statistics__got_end_file(st, r);
			break;
		default:
			//panic("Unknown record type: %d", record__get_type(r));
		}
	}

	/* Verify that every per-process context is concluded at this
	 * point, otherwise the input is truncated.
	 */
	for (HASHMAP_CONST_ITERATOR_OF(contexts) it = hashmap__const_iterator(contexts)(st->contexts);
	     !hashmap_const_iterator__is_end(contexts)(&it);
	     hashmap_const_iterator__next(contexts)(&it)) {
		const proc_ctx *ctx = hashmap_const_iterator__value(contexts)(&it);
		if (vector__size(frames)(ctx->stack) > 0) {
			const uint_fast64_t process = *hashmap_const_iterator__key(contexts)(&it);
			/* POSIX mandates that pid_t is a signed integer
			 * type with no specific width, which means we can
			 * safely cast it to intmax_t.
			 */
			errx(1, "Unpaired RT_BEGIN_FILE for pid %"PRIdMAX" in `%s': possibly a truncated file",
			    (intmax_t)pid_of(process), st->in_file);
		}
	}

	record_reader__free(rr);
	return st;
}

void statistics__free(statistics *st)
{
	free(st->in_file);
	hashmap__free(contexts)(st->contexts);
	hashmap__free(mstats)(st->mstats);
	free(st);
}

static void
makefile_frame__init(makefile_frame *frame, const record *r)
{
	switch (r->type) {
	case RT_BEGIN_FILE:
		frame->path = strdup(r->data.begin_file.path);
		break;
	case RT_BEGIN_INCLUDE:
		frame->path = strdup(r->data.begin_include.path);
		break;
	default:
		/* Should not reach here. */
		passert("Unexpected record type" == NULL);
	}
	passert(frame->path != NULL);
	frame->began_at = r->time;
}

static void
makefile_frame__destroy(makefile_frame *frame)
{
	free(frame->path);
}

static void
proc_ctx__init(proc_ctx *ctx)
{
	ctx->total_spent = 0;
	ctx->stack = vector__new(frames)();
}

static void
proc_ctx__destroy(proc_ctx *ctx)
{
	vector__free(frames)(ctx->stack);
}

static void makefile_stats__init(makefile_stats *mst)
{
	mst->num_loaded = 0;
	mst->incl_load_time = 0;
	mst->excl_load_time = 0;
}

static void makefile_stats__destroy(makefile_stats *mst)
{
}

static void
statistics__got_begin_file(statistics *st, const record *r)
{
	/* Obtain a per-process context for this process, or create one.
	 */
	proc_ctx *ctx = hashmap__get(contexts)(st->contexts, &r->process);
	if (!ctx) {
		uint_fast64_t key = r->process;
		proc_ctx val;
		proc_ctx__init(&val);
		ctx = hashmap__insert(contexts)(st->contexts, &key, &val);
	}

	/* Push a root frame on the stack. */
	makefile_frame frame;
	makefile_frame__init(&frame, r);
	vector__push_back(frames)(ctx->stack, &frame);

	/* Create a makefile_stats for this makefile if we haven't seen it
	 * before.
	 */
	if (!hashmap__contains(mstats)(st->mstats, &r->data.begin_file.path)) {
		char *key = strdup(r->data.begin_file.path);
		passert(key != NULL);
		makefile_stats mst;
		makefile_stats__init(&mst);
		hashmap__insert(mstats)(st->mstats, &key, &mst);
	}
}

static void
statistics__got_end_file(statistics *st, const record *r)
{
	/* Obtain a per-process context for this process. It must always
	 * exist.
	 */
	proc_ctx *ctx = hashmap__get(contexts)(st->contexts, &r->process);
	if (!ctx) {
		errx(1, "Orphan RT_END_FILE for pid %"PRIdMAX" in `%s': the profiling output is corrupted",
		    (intmax_t)pid_of(r->process), st->in_file);
	}

	/* Obtain the frame from the stack. It must always exist and it
	 * must be the lowest one in the stack.
	 */
	makefile_frame *frame;
	if (vector__size(frames)(ctx->stack) == 1)
		frame = vector__back(frames)(ctx->stack);
	else
		errx(1, "Unpaired RT_BEGIN_INCLUDE for pid %"PRIdMAX" in `%s': the profiling output is corrupted",
		    (intmax_t)pid_of(r->process), st->in_file);

	/* Update the per-process context. */
	if (frame->began_at > r->time)
		errx(1, "Event order inverted for pid %"PRIdMAX" in `%s': the profiling output is corrupted",
		    (intmax_t)pid_of(r->process), st->in_file);
	ctx->total_spent += r->time - frame->began_at;

	/* Update a makefile_stats for this makefile. It must always
	 * exist.
	 */
	makefile_stats *mst = hashmap__get(mstats)(st->mstats, &frame->path);
	passert(mst != NULL);
	mst->num_loaded++;
	// FIXME: update other fields

	/* Pop the from the stack. The stack becomes empty here. */
	vector__pop_back(frames)(ctx->stack);
}

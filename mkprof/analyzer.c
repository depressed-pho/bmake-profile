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

#include "analyzer.h"
#include "fasthash.h"
#include "hashmap.h"
#include "hashset.h"
#include "intern.h"
#include "panic.h"
#include "vector.h"

__attribute__((__const__))
static pid_t
pid_of(uint_fast64_t process)
{
	return (pid_t)(process >> 32);
}

__attribute__((__const__))
static double
timespec_to_double(struct timespec t)
{
	return (double)t.tv_sec + (double)t.tv_nsec / 1000.0 / 1000.0 / 1000.0;
}

HASHMAP_DEFINE(
	strings, uint_fast64_t, const char * /* interned */,
	&hashmap__uint_fast64_equal,
	&hashmap__uint_fast64_hash,
	&hashmap__uint_fast64_destroy,
	NULL);
static const char *string_table__get(
	uint_fast64_t process, const HASHMAP_OF(strings) *strings, uint_fast64_t id);

/* We maintain a stack of makefile inclusion for each process. */
typedef struct makefile_frame {
	const char *path; /* path to makefile */
	double began_at;
	double resumed_at;
	double suspended_at;
} makefile_frame;
static void makefile_frame__init(
	makefile_frame *frame, const HASHMAP_OF(strings) *strings, const record *r);
VECTOR_DEFINE(frames, makefile_frame, NULL);

/* Per-process context */
typedef struct proc_ctx {
	uint_fast64_t process;
	double total_spent;
	HASHMAP_OF(strings) *strings;
	VECTOR_OF(frames) *stack;
} proc_ctx;
static void proc_ctx__init(proc_ctx *ctx, uint_fast64_t process);
static void proc_ctx__destroy(proc_ctx *ctx);
static const char *proc_ctx__get_string(const proc_ctx *ctx, uint_fast64_t id);
HASHMAP_DEFINE(
	contexts, uint_fast64_t, proc_ctx,
	&hashmap__uint_fast64_equal,
	&hashmap__uint_fast64_hash,
	&hashmap__uint_fast64_destroy,
	&proc_ctx__destroy);

typedef struct makefile_stats {
	size_t num_loaded;
	double incl_load_time;
	double excl_load_time;
	/*
	 * RT_BEGIN_FILE: foo.mk
	 * |                            <- a
	 * `--. RT_BEGIN_INCLUDE: bar.mk
	 *    |                         <- b
	 *    `--. RT_BEGIN_INCLUDE: baz.mk
	 *       |                      <- c
	 *    ,--' RT_END_INCLUDE: baz.mk
	 *    |                         <- d
	 * ,--' RT_END_INCLUDE: bar.mk
	 * |                            <- e
	 * RT_END_FILE: foo.mk
	 *
	 * foo.mk: incl = a+b+c+d+e, excl = a+e
	 * bar.mk: incl =   b+c+d  , excl = b+d
	 * baz.mk: incl =     c    , excl = c
	 */
} makefile_stats;
static void makefile_stats__init(makefile_stats *msg);
HASHMAP_DEFINE(
	mstats, const char *, makefile_stats,
	__FPTRCAST(HASHMAP_EQUAL_KEYS_OF(mstats), &hashmap__string_equal),
	__FPTRCAST(HASHMAP_HASH_KEY_OF(mstats), &hashmap__string_hash),
	NULL, NULL);

typedef struct variable_loc {
	const char *path;
	size_t line_no;
	const char *var_name;
} variable_loc;
static bool variable_loc__equal(const variable_loc *a, const variable_loc *b);
static size_t variable_loc__hash(const variable_loc *loc, size_t seed);
HASHSET_DEFINE(
	variables, variable_loc,
	&variable_loc__equal,
	&variable_loc__hash,
	NULL);

typedef struct assignment_stats {
	size_t num_assigned;
	double time_spent;
} assignment_stats;
HASHMAP_DEFINE(
	assigns, variable_loc, assignment_stats,
	&variable_loc__equal,
	&variable_loc__hash,
	NULL, NULL);

typedef struct source_loc {
	const char *path;
	size_t line_no;
} source_loc;
static bool source_loc__equal(const source_loc *a, const source_loc *b);
static size_t source_loc__hash(const source_loc *loc, size_t seed);

typedef struct expansion_stats {
	size_t num_expanded;
	double time_spent;
} expansion_stats;
HASHMAP_DEFINE(
	expands, source_loc, expansion_stats,
	&source_loc__equal,
	&source_loc__hash,
	NULL, NULL);

struct analyzer {
	HASHMAP_OF(contexts) *contexts;
	HASHMAP_OF(mstats) *mstats;
	HASHMAP_OF(assigns) *assigns;
	HASHMAP_OF(expands) *expands;
	HASHSET_OF(variables) *unused_vars;
	report *rep;
};
static void analyzer__got_define_str(analyzer *ar, const record *r);
static void analyzer__got_begin_file(analyzer *ar, const record *r);
static void analyzer__got_end_file(analyzer *ar, const record *r);
static void analyzer__got_begin_include(analyzer *ar, const record *r);
static void analyzer__got_end_include(analyzer *ar, const record *r);
static void analyzer__got_var_assignment(analyzer *ar, const record *r);
static void analyzer__got_var_expansion(analyzer *ar, const record *r);
static void analyzer__got_unused_var(analyzer *ar, const record *r);

analyzer *analyzer__new(void)
{
	analyzer *ar = malloc(sizeof(*ar));
	passert(ar != NULL);
	ar->contexts = hashmap__new(contexts)(HASHMAP_DEFAULT_LOAD_FACTOR);
	ar->mstats = hashmap__new(mstats)(HASHMAP_DEFAULT_LOAD_FACTOR);
	ar->assigns = hashmap__new(assigns)(HASHMAP_DEFAULT_LOAD_FACTOR);
	ar->expands = hashmap__new(expands)(HASHMAP_DEFAULT_LOAD_FACTOR);
	ar->unused_vars = hashset__new(variables)(HASHSET_DEFAULT_LOAD_FACTOR);
	ar->rep = report__new();
	return ar;
}

void analyzer__free(analyzer *ar)
{
	hashmap__free(contexts)(ar->contexts);
	hashmap__free(mstats)(ar->mstats);
	hashmap__free(assigns)(ar->assigns);
	hashmap__free(expands)(ar->expands);
	hashset__free(variables)(ar->unused_vars);
	free(ar);
}

void
analyzer__feed(analyzer *ar, const record *r)
{
	switch (r->type) {
	case RT_DEFINE_STRING:
		analyzer__got_define_str(ar, r);
		break;
	case RT_BEGIN_FILE:
		analyzer__got_begin_file(ar, r);
		break;
	case RT_END_FILE:
		analyzer__got_end_file(ar, r);
		break;
	case RT_BEGIN_INCLUDE:
		analyzer__got_begin_include(ar, r);
		break;
	case RT_END_INCLUDE:
		analyzer__got_end_include(ar, r);
		break;
	case RT_VAR_ASSIGNMENT:
		analyzer__got_var_assignment(ar, r);
		break;
	case RT_VAR_EXPANSION:
		analyzer__got_var_expansion(ar, r);
		break;
	case RT_UNUSED_VARIABLE:
		analyzer__got_unused_var(ar, r);
		break;
	default:
		panic("Unknown record type: %d", r->type);
	}
}

const report *
analyzer__report(const analyzer *ar)
{
	for (HASHMAP_CONST_ITERATOR_OF(contexts) it = hashmap__const_iterator(contexts)(ar->contexts);
	     !hashmap_const_iterator__is_end(contexts)(&it);
	     hashmap_const_iterator__next(contexts)(&it)) {
		const proc_ctx *ctx = hashmap_const_iterator__value(contexts)(&it);
		/* Verify that every per-process context is concluded at this
		 * point, otherwise the input is truncated.
		 */
		if (vector__size(frames)(ctx->stack) > 0) {
			const uint_fast64_t process = *hashmap_const_iterator__key(contexts)(&it);
			/* POSIX mandates that pid_t is a signed integer
			 * type with no specific width, which means we can
			 * safely cast it to intmax_t.
			 */
			errx(1, "Unpaired RT_BEGIN_FILE for pid %"PRIdMAX": possibly a truncated file",
			    (intmax_t)pid_of(process));
		}
		report__add_process(ar->rep, ctx->total_spent);
	}

	for (HASHMAP_CONST_ITERATOR_OF(mstats) it = hashmap__const_iterator(mstats)(ar->mstats);
	     !hashmap_const_iterator__is_end(mstats)(&it);
	     hashmap_const_iterator__next(mstats)(&it)) {
		const char *path = *hashmap_const_iterator__key(mstats)(&it);
		const makefile_stats *mstats = hashmap_const_iterator__value(mstats)(&it);
		report__add_makefile(
			ar->rep,
			path,
			mstats->num_loaded,
			mstats->incl_load_time,
			mstats->excl_load_time);
	}

	for (HASHMAP_CONST_ITERATOR_OF(assigns) it = hashmap__const_iterator(assigns)(ar->assigns);
	     !hashmap_const_iterator__is_end(assigns)(&it);
	     hashmap_const_iterator__next(assigns)(&it)) {
		const variable_loc *loc = hashmap_const_iterator__key(assigns)(&it);
		const assignment_stats *ast = hashmap_const_iterator__value(assigns)(&it);
		const bool is_unused = hashset__contains(variables)(ar->unused_vars, loc);
		report__add_assignment(
			ar->rep, loc->path, loc->line_no, loc->var_name,
			is_unused, ast->num_assigned, ast->time_spent);
	}

	for (HASHMAP_CONST_ITERATOR_OF(expands) it = hashmap__const_iterator(expands)(ar->expands);
	     !hashmap_const_iterator__is_end(expands)(&it);
	     hashmap_const_iterator__next(expands)(&it)) {
		const source_loc *loc = hashmap_const_iterator__key(expands)(&it);
		const expansion_stats *est = hashmap_const_iterator__value(expands)(&it);
		report__add_expansion(
			ar->rep, loc->path, loc->line_no,
			est->num_expanded, est->time_spent);
	}

	return ar->rep;
}

static const char *
string_table__get(
	uint_fast64_t process, const HASHMAP_OF(strings) *strings, uint_fast64_t id)
{
	if (id == 0) {
		return "";
	}
	else {
		const __typeof__(const char *) *str =
		    hashmap__get_const(strings)(strings, &id);

		if (str)
			return *str;
		else
			errx(1, "Undefined string ID %"PRIuMAX" for pid %"PRIuMAX": the profiling output is corrupted",
			    (uintmax_t)id, (uintmax_t)pid_of(process));
	}
}

static void makefile_frame__init(
	makefile_frame *frame, const HASHMAP_OF(strings) *strings, const record *r)
{
	switch (r->type) {
	case RT_BEGIN_FILE:
		frame->path = string_table__get(r->process, strings, r->data.begin_file.path);
		break;
	case RT_BEGIN_INCLUDE:
		frame->path = string_table__get(r->process, strings, r->data.begin_include.path);
		break;
	default:
		/* Should not reach here. */
		passert("Unexpected record type" == NULL);
	}
	frame->began_at = timespec_to_double(r->time);
	frame->resumed_at = timespec_to_double(r->time);
	frame->suspended_at = 0;
}

static void
proc_ctx__init(proc_ctx *ctx, uint_fast64_t process)
{
	ctx->process = process;
	ctx->total_spent = 0;
	ctx->strings = hashmap__new(strings)(HASHMAP_DEFAULT_LOAD_FACTOR);
	ctx->stack = vector__new(frames)();
}

static void
proc_ctx__destroy(proc_ctx *ctx)
{
	hashmap__free(strings)(ctx->strings);
	vector__free(frames)(ctx->stack);
}

static const char *
proc_ctx__get_string(const proc_ctx *ctx, uint_fast64_t id)
{
	return string_table__get(ctx->process, ctx->strings, id);
}

static void makefile_stats__init(makefile_stats *mst)
{
	mst->num_loaded = 0;
	mst->incl_load_time = 0;
	mst->excl_load_time = 0;
}

static bool variable_loc__equal(const variable_loc *a, const variable_loc *b)
{
	return !strcmp(a->path, b->path) &&
	    a->line_no == b->line_no &&
	    !strcmp(a->var_name, b->var_name);
}

static size_t variable_loc__hash(const variable_loc *loc, size_t seed)
{
	size_t hash = seed;
	hash = fasthash_string(loc->path, hash);
	hash = fasthash_any(loc->line_no, hash);
	hash = fasthash_string(loc->var_name, hash);
	return hash;
}

static bool source_loc__equal(const source_loc *a, const source_loc *b)
{
	return !strcmp(a->path, b->path) && a->line_no == b->line_no;
}

static size_t source_loc__hash(const source_loc *loc, size_t seed)
{
	size_t hash = seed;
	hash = fasthash_string(loc->path, hash);
	hash = fasthash_any(loc->line_no, hash);
	return hash;
}

static void
analyzer__got_define_str(analyzer *ar, const record *r)
{
	/* Obtain a per-process context for this process, or create one.
	 */
	proc_ctx *ctx = hashmap__get(contexts)(ar->contexts, &r->process);
	if (!ctx) {
		uint_fast64_t key = r->process;
		proc_ctx val;
		proc_ctx__init(&val, r->process);
		ctx = hashmap__insert(contexts)(ar->contexts, &key, &val).value;
	}

	/* Define a string for this process. */
	if (r->data.define_str.id == 0) {
		errx(1, "Forbidden RT_DEFINE_STRING for ID 0 was found: the profiling output is corrupted");
	}
	else if (hashmap__contains(strings)(ctx->strings, &r->data.define_str.id)) {
		errx(1, "Redefinition of string ID %"PRIuMAX" for pid %"PRIuMAX": the profiling output is corrupted",
		    (uintmax_t)r->data.define_str.id, (uintmax_t)pid_of(r->process));
	}
	else {
		uint_fast64_t key = r->data.define_str.id;
		const char* val = intern(r->data.define_str.str);
		hashmap__insert(strings)(ctx->strings, &key, &val);
	}
}

static void
analyzer__got_begin_file(analyzer *ar, const record *r)
{
	/* Obtain a per-process context for this process, or create one.
	 */
	proc_ctx *ctx = hashmap__get(contexts)(ar->contexts, &r->process);
	if (!ctx) {
		uint_fast64_t key = r->process;
		proc_ctx val;
		proc_ctx__init(&val, r->process);
		ctx = hashmap__insert(contexts)(ar->contexts, &key, &val).value;
	}

	/* Push a root frame on the stack. */
	makefile_frame frame;
	makefile_frame__init(&frame, ctx->strings, r);
	vector__push_back(frames)(ctx->stack, &frame);

	/* Create a makefile_stats for this makefile if we haven't seen it
	 * before.
	 */
	const char *path = proc_ctx__get_string(ctx, r->data.begin_file.path);
	if (!hashmap__contains(mstats)(ar->mstats, &path)) {
		const char *key = proc_ctx__get_string(ctx, r->data.begin_file.path);
		makefile_stats mst;
		makefile_stats__init(&mst);
		hashmap__insert(mstats)(ar->mstats, &key, &mst);
	}
}

static void
analyzer__got_end_file(analyzer *ar, const record *r)
{
	/* Obtain a per-process context for this process. It must always
	 * exist.
	 */
	proc_ctx *ctx = hashmap__get(contexts)(ar->contexts, &r->process);
	if (!ctx) {
		errx(1, "Orphan RT_END_FILE for pid %"PRIdMAX": the profiling output is corrupted",
		    (intmax_t)pid_of(r->process));
	}

	/* Obtain the frame from the stack. It must always exist and it
	 * must be the lowest one in the stack.
	 */
	makefile_frame *frame;
	if (vector__size(frames)(ctx->stack) == 1)
		frame = vector__back(frames)(ctx->stack);
	else
		errx(1, "Unpaired RT_BEGIN_INCLUDE for pid %"PRIdMAX": the profiling output is corrupted",
		    (intmax_t)pid_of(r->process));

	/* Update the per-process context. */
	if (frame->began_at > timespec_to_double(r->time))
		errx(1, "Event order inverted for pid %"PRIdMAX": the profiling output is corrupted",
		    (intmax_t)pid_of(r->process));
	ctx->total_spent += timespec_to_double(r->time) - frame->began_at;

	/* Update a makefile_stats for this makefile. It must always
	 * exist.
	 */
	makefile_stats *mst = hashmap__get(mstats)(ar->mstats, &frame->path);
	passert(mst != NULL);
	mst->num_loaded++;

	/* Update its inclusive loading time. */
	if (frame->resumed_at > timespec_to_double(r->time))
		errx(1, "Event order inverted for pid %"PRIdMAX": the profiling output is corrupted",
		    (intmax_t)pid_of(r->process));
	mst->incl_load_time += timespec_to_double(r->time) - frame->began_at;

	/* And the exclusive one. */
	if (frame->resumed_at > timespec_to_double(r->time))
		errx(1, "Event order inverted for pid %"PRIdMAX": the profiling output is corrupted",
		    (intmax_t)pid_of(r->process));
	mst->excl_load_time += timespec_to_double(r->time) - frame->resumed_at;

	/* Pop the from the stack. The stack becomes empty here. */
	vector__pop_back(frames)(ctx->stack);
}

static void analyzer__got_begin_include(analyzer *ar, const record *r)
{
	/* Obtain a per-process context for this process. It must always
	 * exist.
	 */
	proc_ctx *ctx = hashmap__get(contexts)(ar->contexts, &r->process);
	if (!ctx) {
		errx(1, "Orphan RT_BEGIN_INCLUDE for pid %"PRIdMAX": the profiling output is corrupted",
		    (intmax_t)pid_of(r->process));
	}

	/* Obtain the current frame on the stack. It must always exist. */
	makefile_frame *cur_fr;
	if (vector__size(frames)(ctx->stack) > 0)
		cur_fr = vector__back(frames)(ctx->stack);
	else
		errx(1, "Unpaired RT_END_{FILE,INCLUDE} for pid %"PRIdMAX": the profiling output is corrupted",
		    (intmax_t)pid_of(r->process));

	/* The current one suspends here. */
	cur_fr->suspended_at = timespec_to_double(r->time);

	/* And update its exclusive loading time. */
	makefile_stats *cur_st = hashmap__get(mstats)(ar->mstats, &cur_fr->path);
	assert(cur_st != NULL);
	if (cur_fr->resumed_at > timespec_to_double(r->time))
		errx(1, "Event order inverted for pid %"PRIdMAX": the profiling output is corrupted",
		    (intmax_t)pid_of(r->process));
	cur_st->excl_load_time += timespec_to_double(r->time) - cur_fr->resumed_at;

	/* Push a new frame on the stack. */
	makefile_frame next_fr;
	makefile_frame__init(&next_fr, ctx->strings, r);
	vector__push_back(frames)(ctx->stack, &next_fr);

	/* Create a makefile_stats for this makefile if we haven't seen it
	 * before.
	 */
	const char *path = proc_ctx__get_string(ctx, r->data.begin_include.path);
	if (!hashmap__contains(mstats)(ar->mstats, &path)) {
		const char *key = proc_ctx__get_string(ctx, r->data.begin_include.path);
		makefile_stats mst;
		makefile_stats__init(&mst);
		hashmap__insert(mstats)(ar->mstats, &key, &mst);
	}
}

static void analyzer__got_end_include(analyzer *ar, const record *r)
{
	/* Obtain a per-process context for this process. It must always
	 * exist.
	 */
	proc_ctx *ctx = hashmap__get(contexts)(ar->contexts, &r->process);
	if (!ctx) {
		errx(1, "Orphan RT_END_INCLUDE for pid %"PRIdMAX": the profiling output is corrupted",
		    (intmax_t)pid_of(r->process));
	}

	/* Obtain the current frame on the stack. It must always exist. */
	makefile_frame *cur_fr;
	if (vector__size(frames)(ctx->stack) > 1)
		cur_fr = vector__back(frames)(ctx->stack);
	else
		errx(1, "Unpaired RT_END_{FILE,INCLUDE} for pid %"PRIdMAX": the profiling output is corrupted",
		    (intmax_t)pid_of(r->process));

	/* The current one ends here. Update its loading count. */
	makefile_stats *cur_st = hashmap__get(mstats)(ar->mstats, &cur_fr->path);
	assert(cur_st != NULL);
	cur_st->num_loaded++;

	/* And its inclusive loading time. */
	if (cur_fr->began_at > timespec_to_double(r->time))
		errx(1, "Event order inverted for pid %"PRIdMAX": the profiling output is corrupted",
		    (intmax_t)pid_of(r->process));
	cur_st->incl_load_time += timespec_to_double(r->time) - cur_fr->began_at;

	/* And the exclusive one. */
	if (cur_fr->resumed_at > timespec_to_double(r->time))
		errx(1, "Event order inverted for pid %"PRIdMAX": the profiling output is corrupted",
		    (intmax_t)pid_of(r->process));
	cur_st->excl_load_time += timespec_to_double(r->time) - cur_fr->resumed_at;

	/* Now the top-most frame can go. */
	vector__pop_back(frames)(ctx->stack);

	/* There must be another frame on the stack. Obtain it. */
	makefile_frame *prev_fr = vector__back(frames)(ctx->stack);

	/* The parent resumes here. */
	prev_fr->resumed_at = timespec_to_double(r->time);
}

static void
analyzer__got_var_assignment(analyzer *ar, const record *r)
{
	/* Obtain a per-process context for this process. It must always
	 * exist.
	 */
	proc_ctx *ctx = hashmap__get(contexts)(ar->contexts, &r->process);
	if (!ctx) {
		errx(1, "Orphan RT_END_INCLUDE for pid %"PRIdMAX": the profiling output is corrupted",
		    (intmax_t)pid_of(r->process));
	}

	/* Obtain the current frame on the stack. It must always exist. */
	makefile_frame *frame;
	if (vector__size(frames)(ctx->stack) > 0)
		frame = vector__back(frames)(ctx->stack);
	else
		errx(1, "Unpaired RT_END_{FILE,INCLUDE} for pid %"PRIdMAX": the profiling output is corrupted",
		    (intmax_t)pid_of(r->process));

	/* Now we can construct a location of variable assignment. */
	variable_loc loc = {
		.path = frame->path,
		.line_no = r->data.var_assignment.line_no,
		.var_name = proc_ctx__get_string(ctx, r->data.var_assignment.var_name)
	};

	/* Use that location to lookup an assignment stats. Create one if
	 * it doesn't exist yet.
	 */
	assignment_stats *ast = hashmap__get(assigns)(ar->assigns, &loc);
	if (!ast) {
		assignment_stats tmp = {
			.num_assigned = 0,
			.time_spent = 0
		};
		ast = hashmap__insert(assigns)(ar->assigns, &loc, &tmp).value;
	}

	/* Now we can update the stats. */
	ast->num_assigned++;
	ast->time_spent += timespec_to_double(r->data.var_assignment.duration);
}

static void
analyzer__got_var_expansion(analyzer *ar, const record *r)
{
	/* Obtain a per-process context for this process. It must always
	 * exist.
	 */
	proc_ctx *ctx = hashmap__get(contexts)(ar->contexts, &r->process);
	if (!ctx) {
		errx(1, "Orphan RT_END_INCLUDE for pid %"PRIdMAX": the profiling output is corrupted",
		    (intmax_t)pid_of(r->process));
	}

	const char *path = proc_ctx__get_string(ctx, r->data.var_expansion.path);

	if (path[0] == '\0') {
		/* Obtain the current frame on the stack. It must always exist. */
		makefile_frame *frame;
		if (vector__size(frames)(ctx->stack) > 0)
			frame = vector__back(frames)(ctx->stack);
		else
			errx(1, "Unpaired RT_END_{FILE,INCLUDE} for pid %"PRIdMAX": the profiling output is corrupted",
			    (intmax_t)pid_of(r->process));

		path = frame->path;
	}

	/* Now we can construct a location of variable expansion. */
	source_loc loc = {
		.path = path,
		.line_no = r->data.var_expansion.line_no
	};

	/* Use that location to lookup an assignment stats. Create one if
	 * it doesn't exist yet.
	 */
	expansion_stats *est = hashmap__get(expands)(ar->expands, &loc);
	if (!est) {
		expansion_stats tmp = {
			.num_expanded = 0,
			.time_spent = 0
		};
		est = hashmap__insert(expands)(ar->expands, &loc, &tmp).value;
	}

	/* Now we can update the stats. */
	est->num_expanded++;
	est->time_spent += timespec_to_double(r->data.var_expansion.duration);
}

static void
analyzer__got_unused_var(analyzer *ar, const record *r)
{
	/* Obtain a per-process context for this process. It must always
	 * exist.
	 */
	proc_ctx *ctx = hashmap__get(contexts)(ar->contexts, &r->process);
	if (!ctx) {
		errx(1, "Orphan RT_END_INCLUDE for pid %"PRIdMAX": the profiling output is corrupted",
		    (intmax_t)pid_of(r->process));
	}

	variable_loc loc = {
		.path = proc_ctx__get_string(ctx, r->data.unused_var.path),
		.line_no = r->data.unused_var.line_no,
		.var_name = proc_ctx__get_string(ctx, r->data.unused_var.var_name)
	};
	hashset__insert(variables)(ar->unused_vars, &loc);
}

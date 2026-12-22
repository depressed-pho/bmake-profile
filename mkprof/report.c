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
#  include <sys/cdefs.h>
#endif
#include <fcntl.h>
#include <inttypes.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "hashmap.h"
#include "intern.h"
#include "panic.h"
#include "report.h"
#include "str.h"
#include "vector.h"

typedef struct makefile {
	const char *path;
	size_t num_loaded;
	double incl_load_time;
	double excl_load_time;
} makefile;
static int makefile__cmp_excl_desc(const makefile *a, const makefile *b, const void *);
VECTOR_DEFINE(makefile, makefile, NULL);

typedef struct assignment {
	const char *path;
	size_t line_no;
	const char *var_name;
	bool is_unused;
	size_t num_assigned;
	double time_spent;
} assignment;
static int assignment__cmp_time_spent(const assignment *a, const assignment *b, const void *);
static bool assignment__is_unused(const assignment *a, const void *);
VECTOR_DEFINE(assignment, assignment, NULL);

typedef struct expansion {
	const char *path;
	size_t line_no;
	size_t num_expanded;
	double time_spent;
} expansion;
static int expansion__cmp_time_spent(const expansion *a, const expansion *b, const void *);
VECTOR_DEFINE(expansion, expansion, NULL);

typedef struct aggregate {
	double total;
	double avg;
	double stddev;
} aggregate;
static aggregate aggregate_vector(const untyped_vector *v, size_t offset);

struct report {
	size_t num_procs;
	VECTOR_OF(makefile) *makefiles;
	VECTOR_OF(assignment) *assigns;
	VECTOR_OF(expansion) *expands;
};
static void report__print_makefiles(
	FILE *out, VECTOR_OF(makefile) *makefiles, const aggregate *agr, double stddev_cutoff);
static void report__print_assigns(
	FILE *out, VECTOR_OF(assignment) *assigns, const aggregate *agr, double stddev_cutoff);
static void report__print_expands(
	FILE *out, VECTOR_OF(expansion) *expands, const aggregate *agr, double stddev_cutoff);
static void report__fmt_time(FILE *out, double secs);
static void report__print_makefile_excerpt(
	FILE *out, const char *path, size_t line_no, size_t indent);

VECTOR_DEFINE(string_view, string_view, NULL);

report *report__new(void)
{
	report *rep = malloc(sizeof(*rep));
	passert(rep != NULL);
	rep->num_procs = 0;
	rep->makefiles = vector__new(makefile)();
	rep->assigns = vector__new(assignment)();
	rep->expands = vector__new(expansion)();
	return rep;
}

void report__free(report *rep)
{
	vector__free(makefile)(rep->makefiles);
	vector__free(assignment)(rep->assigns);
	vector__free(expansion)(rep->expands);
	free(rep);
}

void report__add_process(report *rep, double _total_spent)
{
	assert(rep);
	rep->num_procs++;
}

void
report__add_makefile(
	report *rep, const char *path,
	size_t num_loaded, double incl_load_time, double excl_load_time)
{
	assert(rep);
	assert(path);

	makefile mk = {
		.path		= intern(path),
		.num_loaded	= num_loaded,
		.incl_load_time	= incl_load_time,
		.excl_load_time	= excl_load_time
	};
	vector__push_back(makefile)(rep->makefiles, &mk);
}

void report__add_assignment(
	report *rep, const char *path, size_t line_no, const char *var_name,
	bool is_unused, size_t num_assigned, double time_spent)
{
	assert(rep);
	assert(path);

	assignment as = {
		.path		= intern(path),
		.line_no	= line_no,
		.var_name       = intern(var_name),
		.is_unused      = is_unused,
		.num_assigned	= num_assigned,
		.time_spent	= time_spent
	};
	vector__push_back(assignment)(rep->assigns, &as);
}

void report__add_expansion(
	report *rep, const char *path, size_t line_no,
	size_t num_expanded, double time_spent)
{
	assert(rep);
	assert(path);

	expansion exp = {
		.path		= intern(path),
		.line_no	= line_no,
		.num_expanded	= num_expanded,
		.time_spent	= time_spent
	};
	vector__push_back(expansion)(rep->expands, &exp);
}

void
report__output(const report *rep, const char *path, double stddev_cutoff)
{
	assert(rep);

	FILE *out;
	bool close_out;
	if (path == NULL || !strcmp(path, "-")) {
		out = stdout;
		close_out = false;
	}
	else {
		out = fopen(path, "w");
		if (!out)
			err(1, "Can't open `%s'", path);
		close_out = true;
	}

	fprintf(out, "# Makefile profiling report\n");
	fprintf(out, "\n");
	fprintf(out, "Number of makefiles involved: %"PRIuMAX"\n",
	    (uintmax_t)vector__size(makefile)(rep->makefiles));
	fprintf(out, "\n");
	fprintf(out, "Number of `make(1)` processes participated in profiling: %"PRIuMAX"\n",
	    (uintmax_t)rep->num_procs);
	fprintf(out, "\n");

	{
		const aggregate agr = aggregate_vector(
			vector__untype_const(rep->makefiles),
			offsetof(makefile, excl_load_time));
		fprintf(out, "## The most troubled makefiles\n");
		fprintf(out, "\n");
		fprintf(out, "Total loading time: ");
		report__fmt_time(out, agr.total);
		fprintf(out, "\n");
		fprintf(out, "\n");
		fprintf(out, "The loading time includes makefile parsing, variable assignments and\n");
		fprintf(out, "expansions. It doesn't include running time of jobs. Inclusive time\n");
		fprintf(out, "means its own loading time plus any child makefiles it includes.\n");
		fprintf(out, "\n");
		report__print_makefiles(out, rep->makefiles, &agr, stddev_cutoff);
	}

	if (vector__size(assignment)(rep->assigns) > 0) {
		const aggregate agr =
		    aggregate_vector(
			    vector__untype_const(rep->assigns),
			    offsetof(assignment, time_spent));
		fprintf(out, "\n");
		fprintf(out, "## The most troubled variable assignments\n");
		fprintf(out, "\n");
		fprintf(out, "Total assignment time: ");
		report__fmt_time(out, agr.total);
		fprintf(out, "\n");
		fprintf(out, "\n");
		fprintf(out, "The assignment time includes expansion time took for `!=` and `:=`\n");
		fprintf(out, "assignments.\n");
		fprintf(out, "\n");
		report__print_assigns(out, rep->assigns, &agr, stddev_cutoff);
	}

	VECTOR_OF(assignment) *unused_assigns =
	    vector__new_filtered(assignment, void, rep->assigns, &assignment__is_unused, NULL);
	if (vector__size(assignment)(unused_assigns) > 0) {
		const aggregate agr = aggregate_vector(
			vector__untype_const(unused_assigns),
			offsetof(assignment, time_spent));
		fprintf(out, "\n");
		fprintf(out, "## The most wasted assignments\n");
		fprintf(out, "\n");
		fprintf(out, "Total wasted time: ");
		report__fmt_time(out, agr.total);
		fprintf(out, "\n");
		fprintf(out, "\n");
		fprintf(out, "These variables were expensive to assign, but they were never used while\n");
		fprintf(out, "profiling.\n");
		fprintf(out, "\n");
		report__print_assigns(out, unused_assigns, &agr, stddev_cutoff);
	}

	if (vector__size(expansion)(rep->expands) > 0) {
		const aggregate agr = aggregate_vector(
			vector__untype_const(rep->expands),
			offsetof(expansion, time_spent));
		fprintf(out, "\n");
		fprintf(out, "## The most troubled variable expansions\n");
		fprintf(out, "\n");
		fprintf(out, "Total expansion time: ");
		report__fmt_time(out, agr.total);
		fprintf(out, "\n");
		fprintf(out, "\n");
		report__print_expands(out, rep->expands, &agr, stddev_cutoff);
	}

	if (close_out)
		fclose(out);
}

static int
makefile__cmp_excl_desc(const makefile *a, const makefile *b, const void *)
{
	return (int)copysign(1, b->excl_load_time - a->excl_load_time);
}

static int assignment__cmp_time_spent(const assignment *a, const assignment *b, const void *)
{
	return (int)copysign(1, b->time_spent - a->time_spent);
}

static bool assignment__is_unused(const assignment *a, const void *)
{
	return a->is_unused;
}

static int expansion__cmp_time_spent(const expansion *a, const expansion *b, const void *)
{
	return (int)copysign(1, b->time_spent - a->time_spent);
}

static aggregate aggregate_vector(const untyped_vector *v, size_t offset)
{
	aggregate ret = {
		.total	= 0,
		.avg	= 0,
		.stddev	= 0
	};

	for (size_t i = 0; i < untyped_vector__size(v); i++) {
		const void *e = untyped_vector__get_const(v, i);
		const double *r = (const double *)(((const unsigned char *)e) + offset);
		ret.total += *r;
	}

	ret.avg = ret.total / (double)untyped_vector__size(v);

	double dev2s = 0;
	for (size_t i = 0; i < untyped_vector__size(v); i++) {
		const void *e = untyped_vector__get_const(v, i);
		const double *r = (const double *)(((const unsigned char *)e) + offset);
		dev2s += pow(*r - ret.avg, 2);
	}
	ret.stddev = sqrt(dev2s / (double)untyped_vector__size(v));

	return ret;
}

static void
report__print_makefiles(
	FILE *out, VECTOR_OF(makefile) *makefiles, const aggregate *agr, double stddev_cutoff)
{
	vector__sort(makefile, void, makefiles, &makefile__cmp_excl_desc, NULL);

	size_t n_omitted = 0;
	bool omit_further = false;
	for (size_t i = 0; i < vector__size(makefile)(makefiles); i++) {
		if (omit_further) {
			n_omitted = vector__size(makefile)(makefiles) - i;
			break;
		}
		const makefile *mk = vector__get_const(makefile)(makefiles, i);
		if (mk->excl_load_time < agr->avg + stddev_cutoff * agr->stddev) {
			/* It's too boring to show from now on. Omit these. */
			omit_further = true;
		}
		fprintf(out, "%"PRIuMAX". `%s`: loaded %"PRIuMAX" %s, spent ",
		    (uintmax_t)i + 1, mk->path, (uintmax_t)mk->num_loaded, mk->num_loaded == 1 ? "time" : "times");
		report__fmt_time(out, mk->incl_load_time);
		fprintf(out, " (%.1f%%) incl., ", (mk->incl_load_time / agr->total) * 100);
		report__fmt_time(out, mk->excl_load_time);
		fprintf(out, " (%.1f%%) excl.\n", (mk->excl_load_time / agr->total) * 100);
	}
	if (n_omitted > 0) {
		size_t n_shown = vector__size(makefile)(makefiles) - n_omitted;
		fprintf(out, "%"PRIuMAX". (%"PRIuMAX" makefiles omitted)\n",
		    (uintmax_t)n_shown + 1, (uintmax_t)n_omitted);
	}
}

static void
report__print_assigns(
	FILE *out, VECTOR_OF(assignment) *assigns, const aggregate *agr, double stddev_cutoff)
{
	vector__sort(assignment, void, assigns, &assignment__cmp_time_spent, NULL);

	size_t n_omitted = 0;
	bool omit_further = false;
	for (size_t i = 0; i < vector__size(assignment)(assigns); i++) {
		if (omit_further) {
			n_omitted = vector__size(assignment)(assigns) - i;
			break;
		}
		const assignment *as = vector__get_const(assignment)(assigns, i);
		if (as->time_spent < agr->avg + stddev_cutoff * agr->stddev) {
			/* It's too boring to show from now on. Omit these. */
			omit_further = true;
		}
		fprintf(out, "%"PRIuMAX". `%s`:%"PRIuMAX": `%s`: assigned %"PRIuMAX" %s, spent ",
		    (uintmax_t)i + 1, as->path, (uintmax_t)as->line_no, as->var_name,
		    as->num_assigned, as->num_assigned == 1 ? "time" : "times");
		report__fmt_time(out, as->time_spent);
		fprintf(out, " (%.1f%%)\n", (as->time_spent / agr->total) * 100);
		report__print_makefile_excerpt(out, as->path, as->line_no, 2);
	}
	if (n_omitted > 0) {
		size_t n_shown = vector__size(assignment)(assigns) - n_omitted;
		fprintf(out, "%"PRIuMAX". (%"PRIuMAX" assignments omitted)\n",
		    (uintmax_t)n_shown + 1, n_omitted);
	}
}

static void
report__print_expands(
	FILE *out, VECTOR_OF(expansion) *expands, const aggregate *agr, double stddev_cutoff)
{
	vector__sort(expansion, void, expands, &expansion__cmp_time_spent, NULL);

	size_t n_omitted = 0;
	size_t omit_further = false;
	for (size_t i = 0; i < vector__size(expansion)(expands); i++) {
		if (omit_further) {
			n_omitted = vector__size(expansion)(expands) - i;
			break;
		}
		const expansion *exp = vector__get_const(expansion)(expands, i);
		if (exp->time_spent < agr->avg + stddev_cutoff * agr->stddev) {
			/* It's too boring to show from now on. Omit these. */
			omit_further = true;
		}
		fprintf(out, "%"PRIuMAX". `%s`:%"PRIuMAX": expanded %"PRIuMAX" %s, spent ",
		    (uintmax_t)i + 1, exp->path, (uintmax_t)exp->line_no,
		    exp->num_expanded, exp->num_expanded == 1 ? "time" : "times");
		report__fmt_time(out, exp->time_spent);
		fprintf(out, " (%.1f%%)\n", (exp->time_spent / agr->total) * 100);
		report__print_makefile_excerpt(out, exp->path, exp->line_no, 2);
	}
	if (n_omitted > 0) {
		size_t n_shown = vector__size(expansion)(expands) - n_omitted;
		fprintf(out, "%"PRIuMAX". (%"PRIuMAX" expansions omitted)\n",
		    (uintmax_t)n_shown + 1, n_omitted);
	}
}

static void
report__fmt_time(FILE *out, double secs)
{
	if (secs >= 60 * 60) {
		const unsigned h = (unsigned)(secs / 60 / 60);
		secs -= h * 60 * 60;
		fprintf(out, "%uh", h);
	}
	if (secs >= 60) {
		const unsigned m = (unsigned)(secs / 60);
		secs -= m * 60;
		fprintf(out, "%um", m);
	}

	if (secs >= 1) {
		fprintf(out, "%.1fs", secs);
	}
	else if (secs >= 1.0 / 1000.0) {
		fprintf(out, "%.1fms", secs * 1000);
	}
	else if (secs >= 1.0 / 1000.0 / 1000.0) {
		fprintf(out, "%.1fμs", secs * 1000 * 1000);
	}
	else {
		fprintf(out, "%.0fns", secs * 1000 * 1000 * 1000);
	}
}

static void
report__print_makefile_excerpt(
	FILE *out, const char *path, size_t line_no, size_t indent)
{
	char pad[indent + 1];
	for (size_t i = 0; i < indent; i++)
		pad[i] = ' ';
	pad[indent] = '\0';

	int fd = open(path, O_RDONLY|O_REGULAR);
	if (fd < 0)
		return;

	struct stat st;
	if (fstat(fd, &st) != 0)
		goto close;

	char *mapped = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_FILE, fd, 0);
	if (mapped == MAP_FAILED)
		goto close;

	/* Locate the beginning of the line by skipping line_no-1 newlines. */
	const string_view file = string_view__from_bytes(mapped, (size_t)st.st_size);
	size_t begin = 0;
	for (size_t i = 1; i < line_no; i++) {
		begin = string_view__find(&file, '\n', begin, NPOS);
		if (begin == NPOS)
			goto munmap;
		begin++;
	}

	/* Locate the end of the line, but if it ends with an odd number of
	 * backslashes, continue searching for the logical end of line.
	 */
	VECTOR_OF(string_view) *lines = vector__new(string_view)();
	while (true) {
		const size_t end = string_view__find(&file, '\n', begin, NPOS);

		string_view line = string_view__substr(&file, begin, end);
		vector__push_back(string_view)(lines, &line);

		if (end != NPOS && end >= 1 && string_view__at(&file, end-1) == '\\') {
			/* end-1 is a backslash */
			size_t n_bs = 0;
			for (size_t i = end-1; i >= begin; i--) {
				if (string_view__at(&file, i) == '\\')
					n_bs++;
				else
					break;
			}
			if (n_bs % 2 == 1) {
				/* The line ends with an odd number of
				 * backslashes. */
				begin = end + 1;
				continue;
			}
		}
		break;
	}

	fprintf(out, "%s```make\n", pad);
	for (size_t i = 0; i < vector__size(string_view)(lines); i++) {
		string_view *line = vector__get(string_view)(lines, i);
		fprintf(out, "%s%.*s\n", pad, (int)string_view__length(line), string_view__data(line));
	}
	fprintf(out, "%s```\n", pad);

munmap:
	munmap(mapped, (size_t)st.st_size);
close:
	close(fd);
}

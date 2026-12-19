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
#  include <nbcompat/param.h>
#else
#  include <sys/param.h>
#endif
#include <assert.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>

#include "panic.h"
#include "vector.h"

#define VECTOR_INITIAL_CAPACITY 16
static_assert(VECTOR_INITIAL_CAPACITY > 0);

struct untyped_vector {
	untyped_vector__destroy_element_t dtor;
	size_t vsiz;
	size_t cap;
	size_t len;
	void *elems;
};

untyped_vector *
untyped_vector__new(
	untyped_vector__destroy_element_t destroy_element,
	size_t element_size)
{
	untyped_vector *v = malloc(sizeof(untyped_vector));
	passert(v != NULL);
	v->dtor = destroy_element;
	v->vsiz = element_size;
	v->cap = 0;
	v->len = 0;
	v->elems = NULL;
	return v;
}

untyped_vector *
untyped_vector__new_slice(const untyped_vector *v, size_t begin, size_t end)
{
	assert(v);
	untyped_vector *slice = untyped_vector__new(NULL, v->vsiz);
	if (begin < v->len) {
		end = MIN(end, v->len);
		if (begin < end) {
			slice->cap = end - begin;
			slice->len = slice->cap;
			slice->elems = malloc(slice->cap * slice->vsiz);
			passert(slice->elems != NULL);

			const uint8_t *elems = v->elems;
			memcpy(slice->elems,
			    elems + begin * v->vsiz,
			    slice->cap * slice->vsiz);
		}
	}
	return slice;
}

untyped_vector *
untyped_vector__new_filtered(
	const untyped_vector *v,
	bool (*pred)(const void* value, const void* ctx),
	const void* ctx)
{
	assert(v);
	assert(pred);
	untyped_vector *filtered = untyped_vector__new(NULL, v->vsiz);
	for (size_t i = 0; i < v->len; i++) {
		const void *value = untyped_vector__get_const(v, i);
		if (pred(value, ctx))
			untyped_vector__push_back(filtered, __UNCONST(value));
	}
	return filtered;
}

void
untyped_vector__free(untyped_vector *v)
{
	assert(v);
	untyped_vector__clear(v);
	free(v);
}

size_t
untyped_vector__size(const untyped_vector *v)
{
	assert(v);
	return v->len;
}

const void *
untyped_vector__get_const(const untyped_vector *v, size_t idx)
{
	assert(v);
	assert(idx < v->len);
	const uint8_t *elems = v->elems;
	return elems + idx * v->vsiz;
}

void
untyped_vector__clear(untyped_vector *v)
{
	assert(v);
	if (v->elems && v->dtor) {
		uint8_t *elems = v->elems;
		for (size_t i = 0; i < v->vsiz * v->len; i += v->vsiz) {
			v->dtor(elems + i);
		}
	}
	free(v->elems);
	v->cap = 0;
	v->len = 0;
	v->elems = NULL;
}

void
untyped_vector__push_back(untyped_vector *v, void *elem)
{
	assert(v);
	assert(elem);
	if (v->len >= v->cap) {
		v->cap = MAX(v->cap * 2, VECTOR_INITIAL_CAPACITY);
		v->elems = realloc(v->elems, v->cap * v->vsiz);
		passert(v->elems != NULL);
	}
	uint8_t *elems = v->elems;
	memcpy(elems + v->len++ * v->vsiz, elem, v->vsiz);
}

void
untyped_vector__pop_back(untyped_vector *v)
{
	assert(v);
	assert(v->len > 0);
	if (v->len < v->cap / 4 && v->len > VECTOR_INITIAL_CAPACITY) {
		v->cap = MAX(v->cap / 2, VECTOR_INITIAL_CAPACITY);
		v->elems = realloc(v->elems, v->cap * v->vsiz);
		passert(v->elems != NULL);
	}
	v->len--;
}

static size_t
untyped_vector__extend_run(
	untyped_vector *v,
	size_t begin,
	int (*cmp)(const void *a, const void *b, const void *ctx),
	const void *ctx)
{
	assert(begin < v->len);

	if (begin == v->len - 1)
		return begin + 1;

	size_t end = begin + 1;
	if (cmp(untyped_vector__get_const(v, begin),
		untyped_vector__get_const(v, end), ctx) <= 0) {

		while (end < v->len &&
		    cmp(untyped_vector__get_const(v, end - 1),
			untyped_vector__get_const(v, end), ctx) <= 0) {

			end++;
		}
	}
	else {
		while (end < v->len &&
		    cmp(untyped_vector__get_const(v, end - 1),
			untyped_vector__get_const(v, end), ctx) > 0) {

			end++;
		}
		/* Reverse the elements in [begin, end) */
		for (size_t i = begin, j = end - 1; i < j; i++, j--) {
			unsigned char tmp[v->vsiz];
			memcpy(&tmp, untyped_vector__get(v, j), v->vsiz);
			memcpy(untyped_vector__get(v, j), untyped_vector__get(v, i), v->vsiz);
			memcpy(untyped_vector__get(v, i), &tmp, v->vsiz);
		}
	}
	return end;
}

typedef struct untyped_vector_run {
	size_t begin;
	size_t end;
	size_t power;
} untyped_vector_run;
VECTOR_DEFINE(untyped_vector_run, untyped_vector_run, NULL);

static size_t
untyped_vector__power(
	const size_t beginA, const size_t endA,
	const size_t beginB, const size_t endB,
	const size_t len)
{
	const size_t lenA = endA - beginA;
	const size_t lenB = endB - beginB;
	size_t a = 2 * beginA + lenA;
	size_t b = a + lenA + lenB;
	size_t power = 0;
	while (true) {
		power++;
		if (a >= len) {
			assert(b >= a);
			a -= len;
			b -= len;
		}
		else if (b >= len) {
			break;
		}
		assert(a < b);
		assert(b < len);
		a <<= 1;
		b <<= 1;
	}
	return power;
}

static size_t
untyped_vector__merge_pos_a(
	untyped_vector *v,
	size_t begin,
	size_t end,
	const void *value,
	int (*cmp)(const void *a, const void *b, const void *ctx),
	const void *ctx)
{
	while (begin < end) {
		const size_t middle = begin + (end - begin) / 2;
		const void *m_value = untyped_vector__get_const(v, middle);
		if (cmp(m_value, value, ctx) > 0)
			end = middle;
		else
			begin = middle + 1;
	}
	return end;
}

static size_t
untyped_vector__merge_pos_b(
	untyped_vector *v,
	size_t begin,
	size_t end,
	const void *value,
	int (*cmp)(const void *a, const void *b, const void *ctx),
	const void *ctx)
{
	while (begin < end) {
		const size_t middle = begin + (end - begin) / 2;
		const void *m_value = untyped_vector__get_const(v, middle);
		if (cmp(m_value, value, ctx) < 0)
			begin = middle + 1;
		else
			end = middle;
	}
	return begin;
}

static void
untyped_vector__merge_inplace(
	untyped_vector *v,
	size_t begin,
	size_t middle,
	size_t end,
	int (*cmp)(const void *a, const void *b, const void *ctx),
	const void *ctx)
{
	assert(begin < middle);
	assert(middle < end);

	/* The first run spans [begin, middle), and the second run spans
	 * [middle, end). Find out the position where the smallest element
	 * of the second run would be inserted into the first run.
	 */
	const size_t from = untyped_vector__merge_pos_a(
		v, begin, middle, untyped_vector__get(v, middle), cmp, ctx);

	/* And find out the position where the largest element of the first
	 * run would be inserted into the second run.
	 */
	const size_t to = untyped_vector__merge_pos_b(
		v, middle, end, untyped_vector__get(v, middle - 1), cmp, ctx);

	/* So, elements in [begin, from) and [to, end) are already in their
	 * final positions and the runs where movement is required are
	 * [from, middle) and [middle, to).
	 */
	if (middle - from <= to - middle) {
		/* [from, middle) is smaller (or the sizes are the
		 * same). Copy them to a temporary buffer and merge runs
		 * from left to right.
		 */
		untyped_vector *tmp = untyped_vector__new_slice(v, from, middle);
		size_t idx_a = from;
		size_t idx_b = middle;
		for (size_t i = from; i < to; i++) {
			if (idx_a < middle &&
			    (idx_b >= to ||
				cmp(untyped_vector__get(tmp, idx_a - from),
				    untyped_vector__get(v, idx_b), ctx) <= 0)) {
				/* Take an element from the left run */
				memcpy(untyped_vector__get(v, i),
				    untyped_vector__get(tmp, idx_a - from), v->vsiz);
				idx_a++;
			}
			else {
				/* Take an element from the right run */
				memcpy(untyped_vector__get(v, i),
				    untyped_vector__get(v, idx_b), v->vsiz);
				idx_b++;
			}
		}
		untyped_vector__free(tmp);
	}
	else {
		/* [middle, to) is smaller. Copy them to a temporary buffer
		 * and merge runs from right to left.
		 */
		untyped_vector *tmp = untyped_vector__new_slice(v, middle, to);
		size_t idx_a = middle-1;
		size_t idx_b = to-1;
		for (size_t i = to-1;;) {
			if (idx_a != (size_t)-1 && idx_a >= from &&
			    (idx_b < middle ||
				cmp(untyped_vector__get(v, idx_a),
				    untyped_vector__get(tmp, idx_b - middle), ctx) > 0)) {
				/* Take an element from the left run */
				memcpy(untyped_vector__get(v, i),
				    untyped_vector__get(v, idx_a), v->vsiz);
				idx_a--;
			}
			else {
				/* Take an element from the right run */
				memcpy(untyped_vector__get(v, i),
				    untyped_vector__get(tmp, idx_b - middle), v->vsiz);
				idx_b--;
			}
			if (i > from)
				i--;
			else
				break;
		}
		untyped_vector__free(tmp);
	}
}

static void
untyped_vector__merge_topmost_2(
	untyped_vector *v,
	VECTOR_OF(untyped_vector_run) *runs,
	int (*cmp)(const void *a, const void *b, const void *ctx),
	const void *ctx)
{
	assert(vector__size(untyped_vector_run)(runs) >= 2);

	untyped_vector_run run_b = *vector__back(untyped_vector_run)(runs);
	vector__pop_back(untyped_vector_run)(runs);

	untyped_vector_run *run_a = vector__back(untyped_vector_run)(runs);
	assert(run_b.begin == run_a->end);

	untyped_vector__merge_inplace(
		v, run_a->begin, run_b.begin, run_b.end, cmp, ctx);
	run_a->end = run_b.end;
}

void
untyped_vector__sort(
	untyped_vector *v,
	int (*cmp)(const void *a, const void *b, const void *ctx),
	const void *ctx)
{
	assert(v);
	assert(cmp);
	if (v->len == 0)
		return;
	/*
	 * This is an implementation of Powersort:
	 * https://power-sort.github.io/
	 */
	VECTOR_OF(untyped_vector_run) *runs = vector__new(untyped_vector_run)();
	size_t end = untyped_vector__extend_run(v, 0, cmp, ctx);
	{
		untyped_vector_run run = {0, end, 0};
		vector__push_back(untyped_vector_run)(runs, &run);
	}
	size_t begin = end;
	while (begin < v->len) {
		end = untyped_vector__extend_run(v, begin, cmp, ctx);
		const untyped_vector_run *top =
		    vector__back_const(untyped_vector_run)(runs);
		const size_t power =
		    untyped_vector__power(top->begin, top->end, begin, end, v->len);
		while (power < vector__back_const(untyped_vector_run)(runs)->power) {
			untyped_vector__merge_topmost_2(v, runs, cmp, ctx);
		}
		untyped_vector_run run = {begin, end, power};
		vector__push_back(untyped_vector_run)(runs, &run);
		begin = end;
	}
	while (vector__size(untyped_vector_run)(runs) >= 2) {
		untyped_vector__merge_topmost_2(v, runs, cmp, ctx);
	}
	vector__free(untyped_vector_run)(runs);
}

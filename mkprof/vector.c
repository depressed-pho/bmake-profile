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
#include <stdlib.h>
#include <string.h>

#include "panic.h"
#include "vector.h"

#define VECTOR_INITIAL_CAPACITY 16
static_assert(VECTOR_INITIAL_CAPACITY > 0);

struct untyped_vector {
	untyped_vector__destroy_element_t dtor;
	size_t esize;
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
	v->esize = element_size;
	v->cap = 0;
	v->len = 0;
	v->elems = NULL;
	return v;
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
	return elems + idx * v->esize;
}

void
untyped_vector__clear(untyped_vector *v)
{
	assert(v);
	if (v->elems && v->dtor) {
		uint8_t *elems = v->elems;
		for (size_t i = 0; i < v->esize * v->len; i += v->esize) {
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
		v->elems = realloc(v->elems, v->cap * v->esize);
		passert(v->elems != NULL);
	}
	uint8_t *elems = v->elems;
	memcpy(elems + v->len++ * v->esize, elem, v->esize);
}

void
untyped_vector__pop_back(untyped_vector *v)
{
	assert(v);
	assert(v->len > 0);
	if (v->len < v->cap / 4 && v->len > VECTOR_INITIAL_CAPACITY) {
		v->cap = MAX(v->cap / 2, VECTOR_INITIAL_CAPACITY);
		v->elems = realloc(v->elems, v->cap * v->esize);
		passert(v->elems != NULL);
	}
	v->len--;
}

void
untyped_vector__sort(untyped_vector *v, int (*cmp)(const void *a, const void *b))
{
	assert(v);
	assert(cmp);
	qsort(v->elems, v->len, v->esize, cmp);
}

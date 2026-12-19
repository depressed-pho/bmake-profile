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

#pragma once

/*
 * An implementation of a dynamically sized vector with amortized O(1)
 * addition/removal of elements at the back position (but not the front).
 * Accessing any elements in the vector is also O(1).
 */

#if defined(HAVE_NBCOMPAT_H)
#  include <nbcompat/config.h>
#  include <nbcompat/cdefs.h>
#else
#  include <sys/cdefs.h>
#endif
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

/* The vector type is intentionally incomplete. Users must always use it
 * via a pointer.
 */
typedef struct untyped_vector untyped_vector;

/* The vector stores elements in-place. A destructor is supposed to
 * clean-up resources owned by an element, but not free(3) the element
 * itself.
 */
typedef void (*untyped_vector__destroy_element_t)(void *element);

/* The element destructor is allowed to be NULL. */
__attribute__((__warn_unused_result__))
untyped_vector *
untyped_vector__new(
	untyped_vector__destroy_element_t destroy_element,
	size_t element_size);

/* Create a shallow copy of [begin, end) of a vector. The resulting copy
 * has no destructor, and must be freed after use with
 * untyped_vector__free().
 */
__attribute__((__warn_unused_result__))
untyped_vector *
untyped_vector__new_slice(const untyped_vector *v, size_t begin, size_t end);

/* Create a shallow copy of a vector but only elements that satisfy the
 * given predicate. The resulting copy has no destructor, and must be freed
 * after use with untyped_vector__free().
 */
__attribute__((__warn_unused_result__))
untyped_vector *
untyped_vector__new_filtered(
	const untyped_vector *v,
	bool (*pred)(const void* value, const void* ctx),
	const void* ctx);

void untyped_vector__free(untyped_vector *v);

__attribute__((__pure__))
size_t
untyped_vector__size(const untyped_vector *v);

__attribute__((__pure__))
const void *
untyped_vector__get_const(const untyped_vector *v, size_t idx);

/* The vector still owns the returned element. Do not free it. */
__attribute__((__pure__))
static inline void *
untyped_vector__get(untyped_vector *v, size_t idx)
{
	return __UNCONST(untyped_vector__get_const(v, idx));
}

__attribute__((__pure__))
static inline const void *
untyped_vector__back_const(const untyped_vector *v)
{
	return untyped_vector__get_const(v, untyped_vector__size(v) - 1);
}

/* The vector still owns the returned element. Do not free it. */
__attribute__((__pure__))
static inline void *
untyped_vector__back(untyped_vector *v)
{
	return __UNCONST(untyped_vector__back_const(v));
}

void untyped_vector__clear(untyped_vector *v);

/* Takes the ownership of the given element. */
void untyped_vector__push_back(untyped_vector *v, void *elem);

/* Remove and destroy the last element of the vector. */
void
untyped_vector__pop_back(untyped_vector *v);

/* Sort elements based on the given comparator in worst-case O(n log
 * n). The sort is stable. The comparator is expected to return <0, 0, or
 * >0 when a<b, a==b, or a>b respectively.
 */
void
untyped_vector__sort(
	untyped_vector *v,
	int (*cmp)(const void *a, const void *b, const void *ctx),
	const void *ctx);

/* Typed vectors */
#define VECTOR_OF(name)		struct vector_of_ ## name
#define VECTOR_VALUE_OF(name)	vector_of_ ## name ## __value_t
#define VECTOR_DEFINE(name, type, destroy_element)			      \
	VECTOR_OF(name);						      \
	typedef __typeof__(type) vector_of_ ## name ## __value_t;	      \
	typedef void (*vector_of_ ## name ## __destroy_element_t)(__typeof__(type) *);	\
									      \
	__attribute__((__warn_unused_result__))				      \
	static inline VECTOR_OF(name) *					      \
	vector_of_ ## name ## __new(void)				      \
	{								      \
		vector_of_ ## name ## __destroy_element_t dtor = destroy_element; \
		return (VECTOR_OF(name) *)				      \
		    untyped_vector__new(				      \
			    __FPTRCAST(untyped_vector__destroy_element_t, dtor), \
			    sizeof(type));				      \
	}								      \
									      \
	__attribute__((__warn_unused_result__))				      \
	static inline VECTOR_OF(name) *					      \
	vector_of_ ## name ## __new_slice(				      \
		const VECTOR_OF(name) *v, size_t begin, size_t end)	      \
	{								      \
		return (VECTOR_OF(name) *)				      \
		    untyped_vector__new_slice((const untyped_vector *)v, begin, end); \
	}								      \
									      \
	static inline void						      \
	vector_of_ ## name ## __free(VECTOR_OF(name) *v)		      \
	{								      \
		untyped_vector__free((untyped_vector *)v);		      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline size_t						      \
	vector_of_ ## name ## __size(const VECTOR_OF(name) *v)		      \
	{								      \
		return untyped_vector__size((const untyped_vector *)v);	      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline const __typeof__(type) *				      \
	vector_of_ ## name ## __get_const(const VECTOR_OF(name) *v, size_t idx) \
	{								      \
		return untyped_vector__get_const((const untyped_vector *)v, idx); \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline __typeof__(type) *				      \
	vector_of_ ## name ## __get(VECTOR_OF(name) *v, size_t idx)	      \
	{								      \
		return untyped_vector__get((untyped_vector *)v, idx);	      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline const __typeof__(type) *				      \
	vector_of_ ## name ## __back_const(const VECTOR_OF(name) *v)	      \
	{								      \
		return untyped_vector__back_const((const untyped_vector *)v); \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline __typeof__(type) *				      \
	vector_of_ ## name ## __back(VECTOR_OF(name) *v)		      \
	{								      \
		return untyped_vector__back((untyped_vector *)v);	      \
	}								      \
									      \
	static inline void						      \
	vector_of_ ## name ## __clear(VECTOR_OF(name) *v)		      \
	{								      \
		untyped_vector__clear((untyped_vector *)v);		      \
	}								      \
									      \
	static inline void						      \
	vector_of_ ## name ## __push_back(VECTOR_OF(name) *v, __typeof__(type) *elem) \
	{								      \
		untyped_vector__push_back((untyped_vector *)v, elem);	      \
	}								      \
									      \
	static inline void						      \
	vector_of_ ## name ## __pop_back(VECTOR_OF(name) *v)		      \
	{								      \
		untyped_vector__pop_back((untyped_vector *)v);		      \
	}
#define vector__new(name)		vector_of_ ## name ## __new
#define vector__new_slice(name)		vector_of_ ## name ## __new_slice
#define vector__new_filtered(name, ctx_t, v, pred, ctx)			      \
	({								      \
		VECTOR_OF(name) *_v = v;				      \
		bool (*_pred)(						      \
			const VECTOR_VALUE_OF(name) *,			      \
			const __typeof__(ctx_t) *) = pred;		      \
		const __typeof__(ctx_t) *_ctx = ctx;			      \
									      \
		(VECTOR_OF(name) *)					      \
		    untyped_vector__new_filtered(			      \
			    (const untyped_vector *)_v,			      \
			    __FPTRCAST(bool (*)(const void*, const void*), _pred), \
			    _ctx);					      \
	})
#define vector__free(name)		vector_of_ ## name ## __free
#define vector__size(name)		vector_of_ ## name ## __size
#define vector__get_const(name)		vector_of_ ## name ## __get_const
#define vector__get(name)		vector_of_ ## name ## __get
#define vector__back_const(name)	vector_of_ ## name ## __back_const
#define vector__back(name)		vector_of_ ## name ## __back
#define vector__clear(name)		vector_of_ ## name ## __clear
#define vector__push_back(name)		vector_of_ ## name ## __push_back
#define vector__pop_back(name)		vector_of_ ## name ## __pop_back
#define vector__sort(name, ctx_t, v, cmp, ctx)				      \
	{								      \
		VECTOR_OF(name) *_v = v;				      \
		int (*_cmp)(						      \
			const VECTOR_VALUE_OF(name) *,			      \
			const VECTOR_VALUE_OF(name) *,			      \
			const __typeof__(ctx_t) *) = cmp;		      \
		const __typeof__(ctx_t) *_ctx = ctx;			      \
									      \
		untyped_vector__sort(					      \
			(untyped_vector *)_v,				      \
			__FPTRCAST(int (*)(const void *, const void*, const void*), _cmp), \
			_ctx);						      \
	}
#define vector__untype(v)		((untyped_vector *)v)
#define vector__untype_const(v)		((const untyped_vector *)v)

/*
 * Utility functions
 */
#include <string.h>

/* string elements */
static inline void
vector__string_destroy(__typeof__(char *) *str)
{
	free(*str);
}

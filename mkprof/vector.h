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

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

/* Private */
#define VECTOR__UNCONST(x)						      \
	((void *)(intptr_t)(const void*)(x))

typedef struct untyped_vector untyped_vector;
typedef void (*untyped_vector__destroy_element_t)(void *element);

/* The element destructor is allowed to be NULL. */
__attribute__((__warn_unused_result__))
untyped_vector *
untyped_vector__new(
	untyped_vector__destroy_element_t destroy_element,
	size_t element_size);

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
	return VECTOR__UNCONST(untyped_vector__get_const(v, idx));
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
	return VECTOR__UNCONST(untyped_vector__back_const(v));
}

void untyped_vector__clear(untyped_vector *v);

/* Takes the ownership of the given element. */
void untyped_vector__push_back(untyped_vector *v, void *elem);

void
untyped_vector__pop_back(untyped_vector *v);

/* Typed vectors */
#define VECTOR__TYPE(name) struct vector_of__ ## name
#define VECTOR__DEFINE(name, type, dtor)				      \
	struct vector_of__ ## name {					      \
		untyped_vector v;					      \
	};								      \
									      \
	__attribute__((__warn_unused_result__))				      \
	static inline VECTOR__TYPE(name) *				      \
	vector_of__ ## name ## __new(void)				      \
	{								      \
		return (VECTOR__TYPE(name) *)				      \
		    untyped_vector__new(sizeof(type), dtor);		      \
	}								      \
									      \
	static inline void						      \
	vector_of__ ## name ## __free(VECTOR__TYPE(name) *v)		      \
	{								      \
		untyped_vector__free((untyped_vector *)v);		      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline size_t						      \
	vector_of__ ## name ## __size(const VECTOR__TYPE(name) *v)	      \
	{								      \
		return untyped_vector__size((untyped_vector *)v);	      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline const type *					      \
	vector_of__ ## name ## __get_const(const VECTOR__TYPE(name) *v, size_t idx) \
	{								      \
		return untyped_vector__get_const((const untyped_vector *)v, idx); \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline type *						      \
	vector_of__ ## name ## __get(VECTOR__TYPE(name) *v, size_t idx)	      \
	{								      \
		return untyped_vector__get((untyped_vector *)v, idx);	      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline const type *					      \
	vector_of__ ## name ## __back_const(const VECTOR__TYPE(name) *v)      \
	{								      \
		return untyped_vector__back_const((const untyped_vector *)v); \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline type *						      \
	vector_of__ ## name ## __back(VECTOR__TYPE(name) *v)		      \
	{								      \
		return untyped_vector__back((untyped_vector *)v);	      \
	}								      \
									      \
	static inline void						      \
	vector_of__ ## name ## __clear(VECTOR__TYPE(name) *v)		      \
	{								      \
		untyped_vector__clear((untyped_vector *)v);		      \
	}								      \
									      \
	static inline void						      \
	vector_of__ ## name ## __push_back(VECTOR__TYPE(name) *v, type elem)  \
	{								      \
		untyped_vector__push_back((untyped_vector *)v, &elem);	      \
	}								      \
									      \
	static inline void						      \
	vector_of__ ## name ## __pop_back(VECTOR__TYPE(name) *v)	      \
	{								      \
		untyped_vector__pop_back((untyped_vector *)v);		      \
	}
#define vector__new(name) vector_of__ ## name ## __new
#define vector__free(name) vector_of__ ## name ## __free
#define vector__size(name) vector_of__ ## name ## __size
#define vector__get_const(name) vector_of__ ## name ## __get_const
#define vector__get(name) vector_of__ ## name ## __get
#define vector__back_const(name) vector_of__ ## name ## __back_const
#define vector__back(name) vector_of__ ## name ## __back
#define vector__clear(name) vector_of__ ## name ## __clear
#define vector__push_back(name) vector_of__ ## name ## __push_back
#define vector__pop_back(name) vector_of__ ## name ## __pop_back

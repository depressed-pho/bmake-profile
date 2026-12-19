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
 * An implementation of a finite set based on Robin Hood hashing. Lookup,
 * insertion, and removal of elements are all amortized O(1).
 */

#if defined(HAVE_NBCOMPAT_H)
#  include <nbcompat/config.h>
#  include <nbcompat/cdefs.h>
#else
#  include <sys/cdefs.h>
#endif
#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include <sys/types.h>

#if !defined(__FPTRCAST)
/* __FPTRCAST() might be missing from <nbcompat/cdefs.h> */
#  define __FPTRCAST(t, f) ((t)(void *)(f))
#endif

/* The hashset type is intentionally incomplete. Users must always use it
 * via a pointer.
 */
typedef struct untyped_hashset untyped_hashset;

typedef struct {
	/* It's very very opaque. */
	unsigned char _it[sizeof(void *) + sizeof(size_t)];
} untyped_hashset_iterator;

#define HASHSET_DEFAULT_LOAD_FACTOR 0.9

typedef bool (*untyped_hashset__equality_t)(const void *a, const void *b);
typedef size_t (*untyped_hashset__hash_t)(const void *value, size_t seed);
/*
 * The hashset stores elements in-place. Destructors are supposed to
 * clean-up resources owned by an element, but not free(3) themselves.
 */
typedef void (*untyped_hashset__destroy_value_t)(void *value);

__attribute__((__warn_unused_result__))
untyped_hashset *
untyped_hashset__new(
	untyped_hashset__equality_t equality,
	untyped_hashset__hash_t hash,
	untyped_hashset__destroy_value_t destroy,
	size_t value_size,
	double load_factor);
void untyped_hashset__free(untyped_hashset *s);

__attribute__((__pure__))
size_t
untyped_hashset__size(const untyped_hashset *s);

__attribute__((__pure__))
bool
untyped_hashset__contains(const untyped_hashset *s, const void *value);

void untyped_hashset__clear(untyped_hashset *s);

/* Takes the ownership of the given element. If the element already exists
 * in the set, it will be destroyed. Returns the address of the inserted
 * element, which is NOT the same as the address of the supplied element
 * (because it's moved in the set).
 */
const void *untyped_hashset__insert(untyped_hashset *s, void *value);

/* Returns true if the given element existed in the map, or false
 * otherwise.
 */
bool untyped_hashset__remove(untyped_hashset *s, const void *value);

/* Returns an iterator object that iterates over elements in the set. The
 * iterator becomes invalid once the set is mutated. Any further use of it
 * after the invalidation is UB.
 */
__attribute__((__pure__))
untyped_hashset_iterator
untyped_hashset__iterator(const untyped_hashset *s);

__attribute__((__pure__))
bool
untyped_hashset_iterator__is_end(const untyped_hashset_iterator *it);

__attribute__((__pure__))
const void *
untyped_hashset_iterator__value(const untyped_hashset_iterator *it);

void untyped_hashset_iterator__next(untyped_hashset_iterator *it);

/*
 * Typed hashsets
 */
#define HASHSET_OF(name)		struct hashset_of_ ## name
#define HASHSET_ITERATOR_OF(name)	struct hashset_iterator_of_ ## name
#define HASHSET_VALUE_OF(name)		hashset_of_ ## name ## __value_t
#define HASHSET_EQUALITY_OF(name)	hashset_of_ ## name ## __equality_t
#define HASHSET_DESTROY_VALUE_OF(name)	hashset_of_ ## name ## __destroy_value_t
#define HASHSET_DEFINE(name, value_type, equality, hash, destroy_value)	      \
	HASHSET_OF(name);						      \
	HASHSET_ITERATOR_OF(name) {					      \
		untyped_hashset_iterator _it;				      \
	};								      \
	typedef value_type hashset_of_ ## name ## __value_t;		      \
	typedef bool (*hashset_of_ ## name ## __equality_t)(const __typeof__(value_type) *a, const __typeof__(value_type) *b); \
	typedef size_t (*hashset_of_ ## name ## __hash_t)(const __typeof__(value_type) *value, size_t seed); \
	typedef void (*hashset_of_ ## name ## __destroy_value_t)(__typeof__(value_type) *value); \
									      \
	__attribute__((__warn_unused_result__))				      \
	static inline HASHSET_OF(name) *				      \
	hashset_of_ ## name ## __new(double load_factor)		      \
	{								      \
		hashset_of_ ## name ## __equality_t eq = equality;	      \
		hashset_of_ ## name ## __hash_t hasher = hash;		      \
		hashset_of_ ## name ## __destroy_value_t dtor = destroy_value; \
		return (HASHSET_OF(name) *)				      \
		    untyped_hashset__new(				      \
			    __FPTRCAST(untyped_hashset__equality_t, eq),      \
			    __FPTRCAST(untyped_hashset__hash_t, hasher),      \
			    __FPTRCAST(untyped_hashset__destroy_value_t, dtor), \
			    sizeof(value_type),				      \
			    load_factor);				      \
	}								      \
									      \
	static inline void						      \
	hashset_of_ ## name ## __free(HASHSET_OF(name) *s)		      \
	{								      \
		untyped_hashset__free((untyped_hashset *)s);		      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline size_t						      \
	hashset_of_ ## name ## __size(const HASHSET_OF(name) *s)	      \
	{								      \
		return untyped_hashset__size((const untyped_hashset *)s);     \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline bool						      \
	hashset_of_ ## name ## __contains(const HASHSET_OF(name) *s, const __typeof__(value_type) *value) \
	{								      \
		return untyped_hashset__contains((const untyped_hashset *)s, value); \
	}								      \
									      \
	static inline void						      \
	hashset_of_ ## name ## __clear(HASHSET_OF(name) *s)		      \
	{								      \
		untyped_hashset__clear((untyped_hashset *)s);		      \
	}								      \
									      \
	static inline const __typeof__(value_type) *			      \
	hashset_of_ ## name ## __insert(HASHSET_OF(name) *s, __typeof__(value_type) *value) \
	{								      \
		return untyped_hashset__insert((untyped_hashset *)s, value);  \
	}								      \
									      \
	static inline bool						      \
	hashset_of_ ## name ## __remove(HASHSET_OF(name) *s, const __typeof__(value_type) *value) \
	{								      \
		return untyped_hashset__remove((untyped_hashset *)s, value);  \
	}								      \
									      \
	static inline HASHSET_ITERATOR_OF(name)				      \
	hashset_of_ ## name ## __iterator(const HASHSET_OF(name) *s)	      \
	{								      \
		return (HASHSET_ITERATOR_OF(name)) {			      \
			._it = untyped_hashset__iterator((const untyped_hashset *)s) \
		};							      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline bool						      \
	hashset_iterator_of_ ## name ## __is_end(const HASHSET_ITERATOR_OF(name) *it) \
	{								      \
		return untyped_hashset_iterator__is_end(&it->_it);	      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline const __typeof__(value_type) *			      \
	hashset_iterator_of_ ## name ## __value(const HASHSET_ITERATOR_OF(name) *it) \
	{								      \
		return untyped_hashset_iterator__value(&it->_it);	      \
	}								      \
									      \
	static inline void						      \
	hashset_iterator_of_ ## name ## __next(HASHSET_ITERATOR_OF(name) *it) \
	{								      \
		untyped_hashset_iterator__next(&it->_it);		      \
	}
#define hashset__new(name)			hashset_of_ ## name ## __new
#define hashset__free(name)			hashset_of_ ## name ## __free
#define hashset__size(name)			hashset_of_ ## name ## __size
#define hashset__contains(name)			hashset_of_ ## name ## __contains
#define hashset__clear(name)			hashset_of_ ## name ## __clear
#define hashset__insert(name)			hashset_of_ ## name ## __insert
#define hashset__remove(name)			hashset_of_ ## name ## __remove
#define hashset__iterator(name)			hashset_of_ ## name ## __iterator
#define hashset_iterator__is_end(name)		hashset_iterator_of_ ## name ## __is_end
#define hashset_iterator__key(name)		hashset_iterator_of_ ## name ## __key
#define hashset_iterator__value(name)		hashset_iterator_of_ ## name ## __value
#define hashset_iterator__next(name)		hashset_iterator_of_ ## name ## __next

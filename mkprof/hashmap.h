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
 * An implementation of a finite map based on Robin Hood hashing.
 */

#if defined(HAVE_NBCOMPAT_H)
#  include <nbcompat/config.h>
#  include <nbcompat/cdefs.h>
#else
#  include <sys/cdefs.h>
#endif
#include <stdbool.h>
#include <sys/types.h>

#if !defined(__FPTRCAST)
/* __FPTRCAST() might be missing from <nbcompat/cdefs.h> */
#  define __FPTRCAST(t, f) ((t)(void *)(f))
#endif

typedef struct untyped_hashmap untyped_hashmap;

typedef struct {
	/* It's very very opaque. */
	void *val1;
	size_t val2;
} untyped_hashmap_iterator;

typedef struct {
	untyped_hashmap_iterator it;
} untyped_hashmap_const_iterator;

#define HASHMAP_DEFAULT_LOAD_FACTOR 0.9

typedef bool (*untyped_hashmap__equal_keys_t)(const void *a, const void *b);
typedef size_t (*untyped_hashmap__hash_key_t)(const void *key, size_t seed);
typedef void (*untyped_hashmap__destroy_key_t)(void *key);
typedef void (*untyped_hashmap__destroy_value_t)(void *value);

__attribute__((__warn_unused_result__))
untyped_hashmap *
untyped_hashmap__new(
	untyped_hashmap__equal_keys_t equal_keys,
	untyped_hashmap__hash_key_t hash_key,
	untyped_hashmap__destroy_key_t destroy_key,
	untyped_hashmap__destroy_value_t destroy_value,
	size_t key_size,
	size_t value_size,
	double load_factor);
void untyped_hashmap__free(untyped_hashmap *m);

__attribute__((__pure__))
size_t
untyped_hashmap__size(const untyped_hashmap *m);

__attribute__((__pure__))
bool
untyped_hashmap__contains(const untyped_hashmap *m, const void *key);

/* Returns NULL if the key is not found. Even when it returns non-NULL, the
 * hashmap still owns the value. It's okay to modify it, but do not free
 * it.
 */
__attribute__((__pure__))
void *
untyped_hashmap__get(untyped_hashmap *m, const void *key);

__attribute__((__pure__))
static inline const void *
untyped_hashmap__get_const(const untyped_hashmap *m, const void *key)
{
	return untyped_hashmap__get(__UNCONST(m), key);
}

void untyped_hashmap__clear(untyped_hashmap *m);

/* Takes the ownership of the given key and the value. If the key/value
 * pair already exists in the map, it will be destroyed. Returns true iff
 * the key existed.
 */
bool untyped_hashmap__insert(untyped_hashmap *m, void *key, void *value);

/* Returns true if the given key existed in the map, or false otherwise. */
bool untyped_hashmap__remove(untyped_hashmap *m, const void *key);

/* Returns an iterator object that iterates key/value pairs in the map. The
 * iterator becomes invalid once the map is mutated. Any further use of it
 * after the invalidation is UB.
 */
void
untyped_hashmap__init_iterator(untyped_hashmap *m, untyped_hashmap_iterator *it);

__attribute__((__pure__))
const void *
untyped_hashmap_iterator__key(const untyped_hashmap_iterator *it);

__attribute__((__pure__))
void *
untyped_hashmap_iterator__value(const untyped_hashmap_iterator *it);

/* Return true if there are more, or false otherwise. */
bool untyped_hashmap_iterator__next(untyped_hashmap_iterator *it);

/* Like untyped_hashmap__init_iterator but it doesn't allow value
 * mutation.
 */
static inline void
untyped_hashmap__init_const_iterator(
	const untyped_hashmap *m, untyped_hashmap_const_iterator *it)
{
	untyped_hashmap__init_iterator(__UNCONST(m), &it->it);
}

__attribute__((__pure__))
static inline const void *
untyped_hashmap_const_iterator__key(const untyped_hashmap_const_iterator *it)
{
	return untyped_hashmap_iterator__key(&it->it);
}

__attribute__((__pure__))
static inline const void *
untyped_hashmap_const_iterator__value(const untyped_hashmap_const_iterator *it)
{
	return untyped_hashmap_iterator__value(&it->it);
}

static inline bool
untyped_hashmap_const_iterator__next(untyped_hashmap_const_iterator *it)
{
	return untyped_hashmap_iterator__next(&it->it);
}

/*
 * Typed hashmaps
 */
#define HASHMAP_OF(name)		struct hashmap_of__ ## name
#define HASHMAP_ITERATOR_OF(name)	struct hashmap_iterator_of__ ## name
#define HASHMAP_CONST_ITERATOR_OF(name)	struct hashmap_const_iterator_of__ ## name
#define HASHMAP_DEFINE(							      \
	name, key_type, value_type,					      \
	equal_keys, hash_key, destroy_key, destroy_value)		      \
	HASHMAP_OF(name);						      \
	HASHMAP_ITERATOR_OF(name);					      \
	HASHMAP_CONST_ITERATOR_OF(name);				      \
	typedef bool (*hashmap_of__ ## name ## __equal_keys_t)(key_type const *a, key_type const *b); \
	typedef size_t (*hashmap_of__ ## name ## __hash_key_t)(key_type const *key, size_t seed); \
	typedef void (*hashmap_of__ ## name ## __destroy_key_t)(key_type *key);	\
	typedef void (*hashmap_of__ ## name ## __destroy_value_t)(value_type *value); \
									      \
	__attribute__((__warn_unused_result__))				      \
	static inline HASHMAP_OF(name) *				      \
	hashmap_of__ ## name ## __new(double load_factor)		      \
	{								      \
		return (HASHMAP_OF(name) *)				      \
		    untyped_hashmap__new(				      \
			    __FPTRCAST(untyped_hashmap__equal_keys_t, (hashmap_of__ ## name ## __equal_keys_t)equal_keys), \
			    __FPTRCAST(untyped_hashmap__hash_key_t, (hashmap_of__ ## name ## __hash_key_t)hash_key), \
			    __FPTRCAST(untyped_hashmap__destroy_key_t, (hashmap_of__ ## name ## __destroy_key_t)destroy_key), \
			    __FPTRCAST(untyped_hashmap__destroy_value_t, (hashmap_of__ ## name ## __destroy_value_t)destroy_value), \
			    sizeof(key_type),				      \
			    sizeof(value_type),				      \
			    load_factor);				      \
	}								      \
									      \
	static inline void						      \
	hashmap_of__ ## name ## __free(HASHMAP_OF(name) *m)		      \
	{								      \
		untyped_hashmap__free((untyped_hashmap *)m);		      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline size_t						      \
	hashmap_of__ ## name ## __size(const HASHMAP_OF(name) *m)	      \
	{								      \
		return untyped_hashmap__size((const untyped_hashmap *)m);     \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline bool						      \
	hashmap_of__ ## name ## __contains(const HASHMAP_OF(name) *m, key_type const *key) \
	{								      \
		return untyped_hashmap__contains((const untyped_hashmap *)m, key); \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline value_type *					      \
	hashmap_of__ ## name ## __get(HASHMAP_OF(name) *m, key_type const *key)	\
	{								      \
		return untyped_hashmap__get((untyped_hashmap *)m, key);	      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline value_type const *				      \
	hashmap_of__ ## name ## __get_const(const HASHMAP_OF(name) *m, key_type const *key) \
	{								      \
		return untyped_hashmap__get_const((const untyped_hashmap *)m, key); \
	}								      \
									      \
	static inline void						      \
	hashmap_of__ ## name ## __clear(HASHMAP_OF(name) *m)		      \
	{								      \
		untyped_hashmap__clear((untyped_hashmap *)m);		      \
	}								      \
									      \
	static inline bool						      \
	hashmap_of__ ## name ## __insert(HASHMAP_OF(name) *m, key_type *key, value_type *value)	\
	{								      \
		return untyped_hashmap__insert((untyped_hashmap *)m, key, value); \
	}								      \
									      \
	static inline bool						      \
	hashmap_of__ ## name ## __remove(HASHMAP_OF(name) *m, key_type const *key) \
	{								      \
		return untyped_hashmap__remove((untyped_hashmap *)m, key);    \
	}								      \
									      \
	static inline void						      \
	hashmap_of__ ## name ## __init_iterator(HASHMAP_OF(name) *m, HASHMAP_ITERATOR_OF(name) *it) \
	{								      \
		untyped_hashmap__init_iterator((untyped_hashmap *)m, (untyped_hashmap_iterator *)it); \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline key_type const *					      \
	hashmap_iterator_of__ ## name ## __key(const HASHMAP_ITERATOR_OF(name) *it) \
	{								      \
		return untyped_hashmap_iterator__key((const untyped_hashmap_iterator *)it); \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline value_type *					      \
	hashmap_iterator_of__ ## name ## __value(const HASHMAP_ITERATOR_OF(name) *it) \
	{								      \
		return untyped_hashmap_iterator__value((const untyped_hashmap_iterator *)it); \
	}								      \
									      \
	static inline bool						      \
	hashmap_iterator_of__ ## name ## __next(HASHMAP_ITERATOR_OF(name) *it) \
	{								      \
		return untyped_hashmap_iterator__next((untyped_hashmap_iterator *)it); \
	}								      \
									      \
	static inline void						      \
	hashmap_of_ ## name ## __init_const_iterator(			      \
		const HASHMAP_OF(name) *m, HASHMAP_CONST_ITERATOR_OF(name) *it)	\
	{								      \
		untyped_hashmap__init_const_iterator(			      \
			(const untyped_hashmap *)m, (untyped_hashmap_const_iterator *)it); \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline key_type const *					      \
	hashmap_const_iterator_of__ ## name ## __key(			      \
		const HASHMAP_CONST_ITERATOR_OF(name) *it)		      \
	{								      \
		return untyped_hashmap_const_iterator__key(		      \
			(const untyped_hashmap_const_iterator *)it);	      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline value_type const *				      \
	hashmap_const_iterator_of__ ## name ## __value(			      \
		const HASHMAP_CONST_ITERATOR_OF(name) *it)		      \
	{								      \
		return untyped_hashmap_const_iterator__value(		      \
			(const untyped_hashmap_const_iterator *)it);	      \
	}								      \
									      \
	static inline bool						      \
	hashmap_const_iterator_of__ ## name ## __next(HASHMAP_CONST_ITERATOR_OF(name) *it) \
	{								      \
		return untyped_hashmap_const_iterator__next((untyped_hashmap_const_iterator *)it); \
	}
#define hashmap__new(name)			hashmap_of__ ## name ## __new
#define hashmap__free(name)			hashmap_of__ ## name ## __free
#define hashmap__size(name)			hashmap_of__ ## name ## __size
#define hashmap__contains(name)			hashmap_of__ ## name ## __contains
#define hashmap__get(name)			hashmap_of__ ## name ## __get
#define hashmap__get_const(name)		hashmap_of__ ## name ## __get_const
#define hashmap__clear(name)			hashmap_of__ ## name ## __clear
#define hashmap__insert(name)			hashmap_of__ ## name ## __insert
#define hashmap__remove(name)			hashmap_of__ ## name ## __remove
#define hashmap__init_iterator(name)		hashmap_of__ ## name ## __init_iterator
#define hashmap_iterator__key(name)		hashmap_iterator_of__ ## name ## __key
#define hashmap_iterator__value(name)		hashmap_iterator_of__ ## name ## __value
#define hashmap_iterator__next(name)		hashmap_iterator_of__ ## name ## __next
#define hashmap__init_const_iterator(name)	hashmap_of__ ## name ## __init_const_iterator
#define hashmap_const_iterator__key(name)	hashmap_const_iterator_of__ ## name ## __key
#define hashmap_const_iterator__value(name)	hashmap_const_iterator_of__ ## name ## __value
#define hashmap_const_iterator__next(name)	hashmap_const_iterator_of__ ## name ## __next

/*
 * Utility functions
 */
#include <string.h>

#include "fasthash.h"

__attribute__((__pure__))
static inline bool
hashmap__string_equal(const char **a, const char **b)
{
	return !strcmp(*a, *b);
}

__attribute__((__pure__))
static inline size_t
hashmap__string_hash(const char **str, size_t seed)
{
	return fasthash(*str, strlen(*str), seed);
}

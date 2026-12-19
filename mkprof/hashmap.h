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
 * An implementation of a finite map based on Robin Hood hashing. Lookup,
 * insertion, and removal of key/value pairs are all amortized O(1).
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

/* The hashmap type is intentionally incomplete. Users must always use it
 * via a pointer.
 */
typedef struct untyped_hashmap untyped_hashmap;

typedef struct {
	const void *key;
	void *value;
} untyped_hashmap_pair;

typedef struct {
	/* It's very very opaque. */
	unsigned char _it[sizeof(void *) + sizeof(size_t)];
} untyped_hashmap_iterator;

typedef struct {
	/* It's very very opaque. */
	unsigned char _it[sizeof(void *) + sizeof(size_t)];
} untyped_hashmap_const_iterator;

#define HASHMAP_DEFAULT_LOAD_FACTOR 0.9

typedef bool (*untyped_hashmap__equal_keys_t)(const void *a, const void *b);
typedef size_t (*untyped_hashmap__hash_key_t)(const void *key, size_t seed);
/*
 * The hashmap stores key/value pairs in-place. Destructors are supposed to
 * clean-up resources owned by a key or a value, but not free(3)
 * themselves.
 */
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
 * pair already exists in the map, the existing pair will be destroyed and
 * overwritten. Returns addresses of the inserted key and the value, which
 * are NOT the same as the address of the supplied ones (because they're
 * moved in the map).
 */
untyped_hashmap_pair untyped_hashmap__insert(untyped_hashmap *m, void *key, void *value);

/* Returns true if the given key existed in the map, or false otherwise. */
bool untyped_hashmap__remove(untyped_hashmap *m, const void *key);

/* Returns an iterator object that iterates over key/value pairs in the
 * map. The iterator becomes invalid once the map is mutated. Any further
 * use of it after the invalidation is UB.
 */
__attribute__((__pure__))
untyped_hashmap_iterator
untyped_hashmap__iterator(untyped_hashmap *m);

__attribute__((__pure__))
bool
untyped_hashmap_iterator__is_end(const untyped_hashmap_iterator *it);

__attribute__((__pure__))
const void *
untyped_hashmap_iterator__key(const untyped_hashmap_iterator *it);

__attribute__((__pure__))
void *
untyped_hashmap_iterator__value(const untyped_hashmap_iterator *it);

void untyped_hashmap_iterator__next(untyped_hashmap_iterator *it);

/* Like untyped_hashmap__init_iterator but it doesn't allow value
 * mutation.
 */
__attribute__((__pure__))
static inline untyped_hashmap_const_iterator
untyped_hashmap__const_iterator(const untyped_hashmap *m)
{
	const untyped_hashmap_iterator it = untyped_hashmap__iterator(__UNCONST(m));
	untyped_hashmap_const_iterator cit;
	static_assert(sizeof(it) == sizeof(cit));
	memcpy(&cit, &it, sizeof(it));
	return cit;
}

__attribute__((__pure__))
static inline bool
untyped_hashmap_const_iterator__is_end(const untyped_hashmap_const_iterator *it)
{
	return untyped_hashmap_iterator__is_end((const untyped_hashmap_iterator *)it);
}

__attribute__((__pure__))
static inline const void *
untyped_hashmap_const_iterator__key(const untyped_hashmap_const_iterator *it)
{
	return untyped_hashmap_iterator__key((const untyped_hashmap_iterator *)it);
}

__attribute__((__pure__))
static inline const void *
untyped_hashmap_const_iterator__value(const untyped_hashmap_const_iterator *it)
{
	return untyped_hashmap_iterator__value((const untyped_hashmap_iterator *)it);
}

static inline void
untyped_hashmap_const_iterator__next(untyped_hashmap_const_iterator *it)
{
	untyped_hashmap_iterator__next((untyped_hashmap_iterator *)it);
}

/*
 * Typed hashmaps
 */
#define HASHMAP_OF(name)		struct hashmap_of_ ## name
#define HASHMAP_PAIR_OF(name)		struct hashmap_pair_of_ ## name
#define HASHMAP_ITERATOR_OF(name)	struct hashmap_iterator_of_ ## name
#define HASHMAP_CONST_ITERATOR_OF(name)	struct hashmap_const_iterator_of_ ## name
#define HASHMAP_KEY_OF(name)		hashmap_of_ ## name ## __key_t
#define HASHMAP_VALUE_OF(name)		hashmap_of_ ## name ## __value_t
#define HASHMAP_EQUAL_KEYS_OF(name)	hashmap_of_ ## name ## __equal_keys_t
#define HASHMAP_HASH_KEY_OF(name)	hashmap_of_ ## name ## __hash_key_t
#define HASHMAP_DESTROY_KEY_OF(name)	hashmap_of_ ## name ## __destroy_key_t
#define HASHMAP_DESTROY_VALUE_OF(name)	hashmap_of_ ## name ## __destroy_value_t
#define HASHMAP_DEFINE(							      \
	name, key_type, value_type,					      \
	equal_keys, hash_key, destroy_key, destroy_value)		      \
									      \
	HASHMAP_OF(name);						      \
	HASHMAP_PAIR_OF(name) {						      \
		const key_type *key;					      \
		value_type *value;					      \
	};								      \
	HASHMAP_ITERATOR_OF(name) {					      \
		untyped_hashmap_iterator _it;				      \
	};								      \
	HASHMAP_CONST_ITERATOR_OF(name) {				      \
		untyped_hashmap_const_iterator _it;			      \
	};								      \
	typedef key_type hashmap_of_ ## name ## __key_t;		      \
	typedef value_type hashmap_of_ ## name ## __value_t;		      \
	typedef bool (*hashmap_of_ ## name ## __equal_keys_t)(const __typeof__(key_type) *a, const __typeof__(key_type) *b); \
	typedef size_t (*hashmap_of_ ## name ## __hash_key_t)(const __typeof__(key_type) *key, size_t seed); \
	typedef void (*hashmap_of_ ## name ## __destroy_key_t)(__typeof__(key_type) *key); \
	typedef void (*hashmap_of_ ## name ## __destroy_value_t)(__typeof__(value_type) *value); \
									      \
	__attribute__((__warn_unused_result__))				      \
	static inline HASHMAP_OF(name) *				      \
	hashmap_of_ ## name ## __new(double load_factor)		      \
	{								      \
		hashmap_of_ ## name ## __equal_keys_t eq = equal_keys;	      \
		hashmap_of_ ## name ## __hash_key_t hasher = hash_key;	      \
		hashmap_of_ ## name ## __destroy_key_t dkey = destroy_key;    \
		hashmap_of_ ## name ## __destroy_value_t dval = destroy_value; \
		return (HASHMAP_OF(name) *)				      \
		    untyped_hashmap__new(				      \
			    __FPTRCAST(untyped_hashmap__equal_keys_t, eq),    \
			    __FPTRCAST(untyped_hashmap__hash_key_t, hasher),  \
			    __FPTRCAST(untyped_hashmap__destroy_key_t, dkey), \
			    __FPTRCAST(untyped_hashmap__destroy_value_t, dval), \
			    sizeof(key_type),				      \
			    sizeof(value_type),				      \
			    load_factor);				      \
	}								      \
									      \
	static inline void						      \
	hashmap_of_ ## name ## __free(HASHMAP_OF(name) *m)		      \
	{								      \
		untyped_hashmap__free((untyped_hashmap *)m);		      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline size_t						      \
	hashmap_of_ ## name ## __size(const HASHMAP_OF(name) *m)	      \
	{								      \
		return untyped_hashmap__size((const untyped_hashmap *)m);     \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline bool						      \
	hashmap_of_ ## name ## __contains(const HASHMAP_OF(name) *m, const __typeof__(key_type) *key) \
	{								      \
		return untyped_hashmap__contains((const untyped_hashmap *)m, key); \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline __typeof__(value_type) *				      \
	hashmap_of_ ## name ## __get(HASHMAP_OF(name) *m, const __typeof__(key_type) *key) \
	{								      \
		return untyped_hashmap__get((untyped_hashmap *)m, key);	      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline const __typeof__(value_type) *			      \
	hashmap_of_ ## name ## __get_const(const HASHMAP_OF(name) *m, const __typeof__(key_type) *key) \
	{								      \
		return untyped_hashmap__get_const((const untyped_hashmap *)m, key); \
	}								      \
									      \
	static inline void						      \
	hashmap_of_ ## name ## __clear(HASHMAP_OF(name) *m)		      \
	{								      \
		untyped_hashmap__clear((untyped_hashmap *)m);		      \
	}								      \
									      \
	static inline HASHMAP_PAIR_OF(name)				      \
	hashmap_of_ ## name ## __insert(HASHMAP_OF(name) *m, __typeof__(key_type) *key, __typeof__(value_type) *value)	\
	{								      \
		untyped_hashmap_pair pair =				      \
		    untyped_hashmap__insert((untyped_hashmap *)m, key, value); \
		return (HASHMAP_PAIR_OF(name)) {			      \
			.key = __UNCONST(pair.key),			      \
			.value = pair.value				      \
		};							      \
	}								      \
									      \
	static inline bool						      \
	hashmap_of_ ## name ## __remove(HASHMAP_OF(name) *m, const __typeof__(key_type) *key) \
	{								      \
		return untyped_hashmap__remove((untyped_hashmap *)m, key);    \
	}								      \
									      \
	static inline HASHMAP_ITERATOR_OF(name)				      \
	hashmap_of_ ## name ## __iterator(HASHMAP_OF(name) *m)		      \
	{								      \
		return (HASHMAP_ITERATOR_OF(name)) {			      \
			._it = untyped_hashmap__iterator((untyped_hashmap *)m) \
		};							      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline bool						      \
	hashmap_iterator_of_ ## name ## __is_end(const HASHMAP_ITERATOR_OF(name) *it) \
	{								      \
		return untyped_hashmap_iterator__is_end(&it->_it);	      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline const __typeof__(key_type) *			      \
	hashmap_iterator_of_ ## name ## __key(const HASHMAP_ITERATOR_OF(name) *it) \
	{								      \
		return untyped_hashmap_iterator__key(&it->_it);		      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline __typeof__(value_type) *				      \
	hashmap_iterator_of_ ## name ## __value(const HASHMAP_ITERATOR_OF(name) *it) \
	{								      \
		return untyped_hashmap_iterator__value(&it->_it);	      \
	}								      \
									      \
	static inline void						      \
	hashmap_iterator_of_ ## name ## __next(HASHMAP_ITERATOR_OF(name) *it) \
	{								      \
		untyped_hashmap_iterator__next(&it->_it);		      \
	}								      \
									      \
	static inline HASHMAP_CONST_ITERATOR_OF(name)			      \
	hashmap_of_ ## name ## __const_iterator(const HASHMAP_OF(name) *m)    \
	{								      \
		return (HASHMAP_CONST_ITERATOR_OF(name)) {		      \
			._it = untyped_hashmap__const_iterator((const untyped_hashmap *)m) \
		};							      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline bool						      \
	hashmap_const_iterator_of_ ## name ## __is_end(const HASHMAP_CONST_ITERATOR_OF(name) *it) \
	{								      \
		return untyped_hashmap_const_iterator__is_end(&it->_it);      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline const __typeof__(key_type) *					      \
	hashmap_const_iterator_of_ ## name ## __key(const HASHMAP_CONST_ITERATOR_OF(name) *it) \
	{								      \
		return untyped_hashmap_const_iterator__key(&it->_it);	      \
	}								      \
									      \
	__attribute__((__pure__))					      \
	static inline const __typeof__(value_type) *				      \
	hashmap_const_iterator_of_ ## name ## __value(const HASHMAP_CONST_ITERATOR_OF(name) *it) \
	{								      \
		return untyped_hashmap_const_iterator__value(&it->_it);	      \
	}								      \
									      \
	static inline void						      \
	hashmap_const_iterator_of_ ## name ## __next(HASHMAP_CONST_ITERATOR_OF(name) *it) \
	{								      \
		untyped_hashmap_const_iterator__next(&it->_it);		      \
	}
#define hashmap__new(name)			hashmap_of_ ## name ## __new
#define hashmap__free(name)			hashmap_of_ ## name ## __free
#define hashmap__size(name)			hashmap_of_ ## name ## __size
#define hashmap__contains(name)			hashmap_of_ ## name ## __contains
#define hashmap__get(name)			hashmap_of_ ## name ## __get
#define hashmap__get_const(name)		hashmap_of_ ## name ## __get_const
#define hashmap__clear(name)			hashmap_of_ ## name ## __clear
#define hashmap__insert(name)			hashmap_of_ ## name ## __insert
#define hashmap__remove(name)			hashmap_of_ ## name ## __remove
#define hashmap__iterator(name)			hashmap_of_ ## name ## __iterator
#define hashmap_iterator__is_end(name)		hashmap_iterator_of_ ## name ## __is_end
#define hashmap_iterator__key(name)		hashmap_iterator_of_ ## name ## __key
#define hashmap_iterator__value(name)		hashmap_iterator_of_ ## name ## __value
#define hashmap_iterator__next(name)		hashmap_iterator_of_ ## name ## __next
#define hashmap__const_iterator(name)		hashmap_of_ ## name ## __const_iterator
#define hashmap_const_iterator__is_end(name)	hashmap_const_iterator_of_ ## name ## __is_end
#define hashmap_const_iterator__key(name)	hashmap_const_iterator_of_ ## name ## __key
#define hashmap_const_iterator__value(name)	hashmap_const_iterator_of_ ## name ## __value
#define hashmap_const_iterator__next(name)	hashmap_const_iterator_of_ ## name ## __next

/*
 * Utility functions
 */
#include <string.h>
#include "fasthash.h"

/* string keys */
__attribute__((__pure__))
static inline bool
hashmap__string_equal(const __typeof__(char *) *a, const __typeof__(char *) *b)
{
	return !strcmp(*a, *b);
}
__attribute__((__pure__))
static inline size_t
hashmap__string_hash(const __typeof__(char *) *str, size_t seed)
{
	return fasthash(*str, strlen(*str), seed);
}
static inline void
hashmap__string_destroy(__typeof__(char *) *str)
{
	free(*str);
}

/* uint_fast64_t keys */
__attribute__((__pure__))
static inline bool
hashmap__uint_fast64_equal(const uint_fast64_t *a, const uint_fast64_t *b)
{
	return *a == *b;
}
__attribute__((__pure__))
static inline size_t
hashmap__uint_fast64_hash(const uint_fast64_t *n, size_t seed)
{
	return fasthash(n, sizeof(*n), seed);
}
static inline void
hashmap__uint_fast64_destroy(uint_fast64_t *)
{
}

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
#include <stdlib.h>
#include <string.h>

#include "hashmap.h"
#include "panic.h"

#if !defined(powerof2)
/* powerof2() might be missing from <nbcompat/param.h> */
#  define powerof2(x) ((((x)-1)&(x))==0)
#endif

#define HASHMAP_INITIAL_CAPACITY 16
static_assert(
	HASHMAP_INITIAL_CAPACITY > 0 && powerof2(HASHMAP_INITIAL_CAPACITY));

typedef struct untyped_hashmap_slot {
	/* The LSB of the hash is repurposed. 0 being an empty slot, and 1
	 * being a full one.
	 */
	size_t hash;
	/* DIB stands for Distance to Initial Bucket. */
	size_t dib;
	/* A key, followed by a value. */
	uint8_t pair[];
} untyped_hashmap_slot;

struct untyped_hashmap {
	untyped_hashmap__equal_keys_t eq;
	untyped_hashmap__hash_key_t hasher;
	untyped_hashmap__destroy_key_t dkey;
	untyped_hashmap__destroy_value_t dval;
	size_t ksiz;
	size_t vsiz;
	size_t hseed;
	size_t cap; /* invariant: cap is a power of 2 */
	size_t count;
	double factor;
	void *slots;
};

__attribute__((__pure__))
static bool
untyped_hashmap_slot__is_occupied(const untyped_hashmap_slot *sl)
{
	return sl->hash & 1;
}

__attribute__((__pure__))
static size_t
untyped_hashmap_slot__get_hash(const untyped_hashmap_slot *sl)
{
	return sl->hash >> 1;
}

static void
untyped_hashmap_slot__set_hash(untyped_hashmap_slot *sl, size_t hash)
{
	sl->hash = hash << 1 | 1;
}

__attribute__((__pure__))
static size_t
untyped_hashmap_slot__get_dib(const untyped_hashmap_slot *sl)
{
	return sl->dib;
}

static void
untyped_hashmap_slot__set_dib(untyped_hashmap_slot *sl, size_t dib)
{
	sl->dib = dib;
}

__attribute__((__pure__))
static size_t
untyped_hashmap__slot_size(const untyped_hashmap *m)
{
	return sizeof(untyped_hashmap_slot) + m->ksiz + m->vsiz;
}

__attribute__((__pure__))
static untyped_hashmap_slot *
untyped_hashmap__get_slot(untyped_hashmap *m, size_t idx)
{
	uint8_t *slots = m->slots;
	return (untyped_hashmap_slot *)(slots + idx * untyped_hashmap__slot_size(m));
}

__attribute__((__pure__))
static void *
untyped_hashmap__slot_key(untyped_hashmap *, untyped_hashmap_slot *sl)
{
	return &sl->pair[0];
}

__attribute__((__pure__))
static void *
untyped_hashmap__slot_value(untyped_hashmap *m, untyped_hashmap_slot *sl)
{
	return &sl->pair[m->ksiz];
}

__attribute__((__pure__))
static bool
untyped_hashmap__slot_key_equals(
	untyped_hashmap *m, untyped_hashmap_slot *sl, size_t hash, const void *key)
{
	return untyped_hashmap_slot__get_hash(sl) == hash &&
	    m->eq(untyped_hashmap__slot_key(m, sl), key);
}

static void
untyped_hashmap__clear_slot(untyped_hashmap *m, untyped_hashmap_slot *sl)
{
	if (untyped_hashmap_slot__is_occupied(sl)) {
		if (m->dkey)
			m->dkey(untyped_hashmap__slot_key(m, sl));
		if (m->dval)
			m->dval(untyped_hashmap__slot_value(m, sl));
		sl->hash = 0;
	}
}

static void
untyped_hashmap__occupy_slot(
	untyped_hashmap *m, untyped_hashmap_slot *sl, size_t hash, size_t dib, void *key, void *value)
{
	untyped_hashmap__clear_slot(m, sl);
	untyped_hashmap_slot__set_hash(sl, hash);
	untyped_hashmap_slot__set_dib(sl, dib);
	memcpy(untyped_hashmap__slot_key(m, sl), key, m->ksiz);
	memcpy(untyped_hashmap__slot_value(m, sl), value, m->vsiz);
}

static void
untyped_hashmap__swap_slot(
	untyped_hashmap *m, untyped_hashmap_slot *sl, size_t *hash, size_t *dib, void *key, void *value)
{
	untyped_hashmap_slot *tmp = malloc(untyped_hashmap__slot_size(m));
	passert(tmp != NULL);
	memcpy(tmp, sl, untyped_hashmap__slot_size(m));

	untyped_hashmap_slot__set_hash(sl, *hash);
	untyped_hashmap_slot__set_dib(sl, *dib);
	memcpy(untyped_hashmap__slot_key(m, sl), key, m->ksiz);
	memcpy(untyped_hashmap__slot_value(m, sl), value, m->vsiz);

	*hash = untyped_hashmap_slot__get_hash(tmp);
	*dib = untyped_hashmap_slot__get_dib(tmp);
	memcpy(key, untyped_hashmap__slot_key(m, tmp), m->ksiz);
	memcpy(value, untyped_hashmap__slot_value(m, tmp), m->vsiz);
}

__attribute__((__pure__))
static double
untyped_hashmap__get_load(const untyped_hashmap *m)
{
	return (double)m->count / (double)m->cap;
}

static untyped_hashmap_pair
untyped_hashmap__insert_impl(untyped_hashmap *m, size_t hash, void *key, void *value);

static void
untyped_hashmap__rehash(untyped_hashmap *m, size_t new_cap)
{
	untyped_hashmap tmp;
	memcpy(&tmp, m, sizeof(tmp));
	m->cap = new_cap;
	m->count = 0;
	m->slots = calloc(new_cap, untyped_hashmap__slot_size(m));
	passert(m->slots != NULL);
	for (size_t i = 0; i < tmp.cap; i++) {
		untyped_hashmap_slot *sl = untyped_hashmap__get_slot(&tmp, i);
		if (untyped_hashmap_slot__is_occupied(sl)) {
			const size_t hash = untyped_hashmap_slot__get_hash(sl);
			void *key = untyped_hashmap__slot_key(m, sl);
			void *value = untyped_hashmap__slot_value(m, sl);
			untyped_hashmap__insert_impl(m, hash, key, value);
		}
	}
	free(tmp.slots);
}

untyped_hashmap *
untyped_hashmap__new(
	untyped_hashmap__equal_keys_t equal_keys,
	untyped_hashmap__hash_key_t hash_key,
	untyped_hashmap__destroy_key_t destroy_key,
	untyped_hashmap__destroy_value_t destroy_value,
	size_t key_size,
	size_t value_size,
	double load_factor)
{
	assert(equal_keys);
	assert(hash_key);

	untyped_hashmap *m = malloc(sizeof(*m));
	passert(m != NULL);
	m->eq = equal_keys;
	m->hasher = hash_key;
	m->dkey = destroy_key;
	m->dval = destroy_value;
	m->ksiz = key_size;
	m->vsiz = value_size;
	m->hseed = (size_t)random();
	m->cap = 0;
	m->count = 0;
	m->factor = load_factor;
	m->slots = NULL;
	return m;
}

void untyped_hashmap__free(untyped_hashmap *m)
{
	assert(m);
	untyped_hashmap__clear(m);
	free(m);
}

size_t
untyped_hashmap__size(const untyped_hashmap *m)
{
	assert(m);
	return m->count;
}

static untyped_hashmap_slot*
untyped_hashmap__find(untyped_hashmap *m, const void *key, size_t* found_pos)
{
	if (!m->count)
		return NULL;

	const size_t hash = m->hasher(key, m->hseed) >> 1;
	const size_t mask = m->cap - 1; /* because it's a power of 2 */

	size_t pos = hash & mask;
	size_t dib = 0;
	while (true) {
		untyped_hashmap_slot *sl = untyped_hashmap__get_slot(m, pos);

		if (!untyped_hashmap_slot__is_occupied(sl)) {
			/* Found an empty slot. The key definitely doesn't
			 * exist in the map.
			 */
			return NULL;
		}
		else if (dib > untyped_hashmap_slot__get_dib(sl)) {
			/* Found an occupied slot but it's richer than us,
			 * which also means the key doesn't exist. It
			 * cannot be the key we're looking for, because if
			 * it was, there would been a swap during
			 * insertion.
			 */
			return NULL;
		}
		else if (untyped_hashmap__slot_key_equals(m, sl, hash, key)) {
			/* This is the key we've been searching for. */
			if (found_pos)
				*found_pos = pos;
			return sl;
		}
		else {
			pos = (pos + 1) & mask;
			dib++;
		}
	}
}

bool
untyped_hashmap__contains(const untyped_hashmap *m, const void *key)
{
	assert(m);
	assert(key);
	return untyped_hashmap__find(__UNCONST(m), key, NULL) != NULL;
}

void *
untyped_hashmap__get(untyped_hashmap *m, const void *key)
{
	assert(m);
	assert(key);
	untyped_hashmap_slot *sl = untyped_hashmap__find(m, key, NULL);
	return sl ? untyped_hashmap__slot_value(m, sl) : NULL;
}

void untyped_hashmap__clear(untyped_hashmap *m)
{
	assert(m);
	if (m->dkey || m->dval) {
		for (size_t i = 0; i < m->cap; i++) {
			untyped_hashmap_slot *sl = untyped_hashmap__get_slot(m, i);
			untyped_hashmap__clear_slot(m, sl);
		}
	}
	free(m->slots);
	m->cap = 0;
	m->count = 0;
	m->slots = NULL;
}

untyped_hashmap_pair
untyped_hashmap__insert(untyped_hashmap *m, void *key, void *value)
{
	assert(m);
	assert(key);
	if (!m->cap || untyped_hashmap__get_load(m) >= m->factor) {
		/* The map is becoming too occupied. Needs to grow. */
		untyped_hashmap__rehash(m, MAX(m->cap * 2, HASHMAP_INITIAL_CAPACITY));
	}
	const size_t hash = m->hasher(key, m->hseed) >> 1;
	return untyped_hashmap__insert_impl(m, hash, key, value);
}

static untyped_hashmap_pair
untyped_hashmap__insert_impl(untyped_hashmap *m, size_t hash, void *key, void *value)
{
	const size_t mask = m->cap - 1; /* because it's a power of 2 */

	size_t pos = hash & mask;
	size_t dib = 0;
	untyped_hashmap_slot *ret = NULL;
	while (true) {
		untyped_hashmap_slot *sl = untyped_hashmap__get_slot(m, pos);

		if (!untyped_hashmap_slot__is_occupied(sl)) {
			/* Found an empty slot. The key definitely doesn't
			 * exist in the map.
			 */
			untyped_hashmap__occupy_slot(m, sl, hash, dib, key, value);
			m->count++;
			if (ret == NULL)
				ret = sl;
			break;
		}
		else if (dib > untyped_hashmap_slot__get_dib(sl)) {
			/* Found an occupied slot but it's richer than us,
			 * which also means the key doesn't exist. Replace
			 * the slot with the current key, and continue to
			 * find another slot for the rich (which is going
			 * to be poorer).
			 */
			untyped_hashmap__swap_slot(m, sl, &hash, &dib, key, value);
			if (ret == NULL)
				ret = sl;
			/* Don't break yet. Just record that we're going to
			 * return this value.
			 */
		}
		else if (untyped_hashmap__slot_key_equals(m, sl, hash, key)) {
			/* Found an old key. Destroy it, and place the new
			 * one here.
			 */
			untyped_hashmap__occupy_slot(m, sl, hash, dib, key, value);
			m->count++;
			if (ret == NULL)
				ret = sl;
			break;
		}

		pos = (pos + 1) & mask;
		dib++;
	}
	return (untyped_hashmap_pair) {
		.key = untyped_hashmap__slot_key(m, ret),
		.value = untyped_hashmap__slot_value(m, ret)
	};
}

bool
untyped_hashmap__remove(untyped_hashmap *m, const void *key)
{
	assert(m);
	assert(key);

	size_t pos;
	untyped_hashmap_slot *sl = untyped_hashmap__find(m, key, &pos);
	if (!sl) {
		return false;
	}

	untyped_hashmap__clear_slot(m, sl);
	m->count--;

	/* It's not obvious what to do when the map becomes too
	 * vacant. More specifically, what should the lower bound of the
	 * load factor be for a shrinking rehash to happen? For now we use
	 * m->factor/4 as the threshold, but there might be a better
	 * number.
	 */
	if (untyped_hashmap__get_load(m) < m->factor / 4 && m->count > HASHMAP_INITIAL_CAPACITY) {
		untyped_hashmap__rehash(m, MAX(m->cap / 2, HASHMAP_INITIAL_CAPACITY));
		return true;
	}

	/* The map isn't too vacant yet. But either way we must not leave
	 * the cleared slot behind, because it will hinder lookups. We
	 * could leave a deletion marker there, but someone found that it
	 * was better to shift elements backwards to fill the gap. So let's
	 * do that instead:
	 * https://codecapsule.com/2013/11/17/robin-hood-hashing-backward-shift-deletion/
	 */
	const size_t mask = m->cap - 1;
	while (true) {
		const size_t next_pos = (pos + 1) & mask;
		untyped_hashmap_slot *next_sl =
		    untyped_hashmap__get_slot(m, next_pos);

		if (!untyped_hashmap_slot__is_occupied(next_sl)) {
			/* Found an empty slot, which means we are done. */
			break;
		}
		else if (untyped_hashmap_slot__get_dib(next_sl) == 0) {
			/* Found an occupied slot with infinite wealth!
			 * We're done in this case too!
			 */
			break;
		}
		else {
			/* Moving the element means its dib should be
			 * decreased. It is getting one step closer to its
			 * ideal position.
			 */
			untyped_hashmap_slot__set_dib(
				next_sl,
				untyped_hashmap_slot__get_dib(next_sl) - 1);
			memcpy(sl, next_sl, untyped_hashmap__slot_size(m));
			pos = next_pos;
		}
	}
	return true;
}

static inline
untyped_hashmap **
untyped_hashmap_iterator__map(untyped_hashmap_iterator *it)
{
	return (untyped_hashmap **)&it->_it[0];
}

static inline
const __typeof__(untyped_hashmap *) *
untyped_hashmap_iterator__map_const(const untyped_hashmap_iterator *it)
{
	return (const __typeof__(untyped_hashmap *) *)
	    untyped_hashmap_iterator__map(__UNCONST(it));
}

static inline
size_t *
untyped_hashmap_iterator__slot_idx(untyped_hashmap_iterator *it)
{
	return (size_t *)&it->_it[sizeof(untyped_hashmap *)];
}

static inline
const size_t *
untyped_hashmap_iterator__slot_idx_const(const untyped_hashmap_iterator *it)
{
	return (const size_t *)untyped_hashmap_iterator__slot_idx(__UNCONST(it));
}

untyped_hashmap_iterator
untyped_hashmap__iterator(untyped_hashmap *m)
{
	assert(m);

	untyped_hashmap_iterator it;
	untyped_hashmap **_m = untyped_hashmap_iterator__map(&it);
	size_t *_idx = untyped_hashmap_iterator__slot_idx(&it);
	*_m = m;

	for (size_t i = 0; i < m->cap; i++) {
		untyped_hashmap_slot *sl = untyped_hashmap__get_slot(m, i);
		if (untyped_hashmap_slot__is_occupied(sl)) {
			/* It's in fact a pointer to the map and the slot
			 * index!
			 */
			*_idx = i;
			return it;
		}
	}

	/* The map is empty. The iterator points at an out-of-bounds place.
	 */
	*_idx = m->cap;
	return it;
}

bool
untyped_hashmap_iterator__is_end(const untyped_hashmap_iterator *it)
{
	assert(it);
	const untyped_hashmap *m = *untyped_hashmap_iterator__map_const(it);
	const size_t idx = *untyped_hashmap_iterator__slot_idx_const(it);
	return idx >= m->cap;
}

const void *
untyped_hashmap_iterator__key(const untyped_hashmap_iterator *it)
{
	assert(it);

	untyped_hashmap *m = *untyped_hashmap_iterator__map_const(it);
	const size_t idx = *untyped_hashmap_iterator__slot_idx_const(it);
	assert(idx < m->cap);

	untyped_hashmap_slot *sl = untyped_hashmap__get_slot(m, idx);
	assert(untyped_hashmap_slot__is_occupied(sl));

	return untyped_hashmap__slot_key(m, sl);
}

void *
untyped_hashmap_iterator__value(const untyped_hashmap_iterator *it)
{
	assert(it);

	untyped_hashmap *m = *untyped_hashmap_iterator__map_const(it);
	size_t idx = *untyped_hashmap_iterator__slot_idx_const(it);
	assert(idx < m->cap);

	untyped_hashmap_slot *sl = untyped_hashmap__get_slot(m, idx);
	assert(untyped_hashmap_slot__is_occupied(sl));

	return untyped_hashmap__slot_value(m, sl);
}

void
untyped_hashmap_iterator__next(untyped_hashmap_iterator *it)
{
	assert(it);
	untyped_hashmap *m = *untyped_hashmap_iterator__map(it);
	size_t *_idx = untyped_hashmap_iterator__slot_idx(it);

	for (size_t i = *_idx + 1; i < m->cap; i++) {
		untyped_hashmap_slot *sl = untyped_hashmap__get_slot(m, i);
		if (untyped_hashmap_slot__is_occupied(sl)) {
			*_idx = i;
			return;
		}
	}

	*_idx = m->cap;
	return;
}

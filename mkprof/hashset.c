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

#include "hashset.h"
#include "panic.h"

#if !defined(powerof2)
/* powerof2() might be missing from <nbcompat/param.h> */
#  define powerof2(x) ((((x)-1)&(x))==0)
#endif

#define HASHSET_INITIAL_CAPACITY 16
static_assert(
	HASHSET_INITIAL_CAPACITY > 0 && powerof2(HASHSET_INITIAL_CAPACITY));

typedef struct untyped_hashset_slot {
	/* The LSB of the hash is repurposed. 0 being an empty slot, and 1
	 * being a full one.
	 */
	size_t hash;
	/* DIB stands for Distance to Initial Bucket. */
	size_t dib;
	/* An element. */
	uint8_t value[];
} untyped_hashset_slot;

struct untyped_hashset {
	untyped_hashset__equality_t eq;
	untyped_hashset__hash_t hasher;
	untyped_hashset__destroy_value_t dtor;
	size_t vsiz;
	size_t hseed;
	size_t cap; /* invariant: cap is a power of 2 */
	size_t count;
	double factor;
	void *slots;
};

__attribute__((__pure__))
static bool
untyped_hashset_slot__is_occupied(const untyped_hashset_slot *sl)
{
	return sl->hash & 1;
}

__attribute__((__pure__))
static size_t
untyped_hashset_slot__get_hash(const untyped_hashset_slot *sl)
{
	return sl->hash >> 1;
}

static void
untyped_hashset_slot__set_hash(untyped_hashset_slot *sl, size_t hash)
{
	sl->hash = hash << 1 | 1;
}

__attribute__((__pure__))
static size_t
untyped_hashset_slot__get_dib(const untyped_hashset_slot *sl)
{
	return sl->dib;
}

static void
untyped_hashset_slot__set_dib(untyped_hashset_slot *sl, size_t dib)
{
	sl->dib = dib;
}

__attribute__((__pure__))
static size_t
untyped_hashset__slot_size(const untyped_hashset *s)
{
	return sizeof(untyped_hashset_slot) + s->vsiz;
}

__attribute__((__pure__))
static untyped_hashset_slot *
untyped_hashset__get_slot(untyped_hashset *s, size_t idx)
{
	uint8_t *slots = s->slots;
	return (untyped_hashset_slot *)(slots + idx * untyped_hashset__slot_size(s));
}

__attribute__((__pure__))
static void *
untyped_hashset__slot_value(untyped_hashset *, untyped_hashset_slot *sl)
{
	return &sl->value[0];
}

__attribute__((__pure__))
static bool
untyped_hashset__slot_value_equals(
	untyped_hashset *s, untyped_hashset_slot *sl, size_t hash, const void *value)
{
	return untyped_hashset_slot__get_hash(sl) == hash &&
	    s->eq(untyped_hashset__slot_value(s, sl), value);
}

static void
untyped_hashset__clear_slot(untyped_hashset *s, untyped_hashset_slot *sl)
{
	if (untyped_hashset_slot__is_occupied(sl)) {
		if (s->dtor)
			s->dtor(untyped_hashset__slot_value(s, sl));
		sl->hash = 0;
	}
}

static void
untyped_hashset__occupy_slot(
	untyped_hashset *s, untyped_hashset_slot *sl, size_t hash, size_t dib, void *value)
{
	untyped_hashset__clear_slot(s, sl);
	untyped_hashset_slot__set_hash(sl, hash);
	untyped_hashset_slot__set_dib(sl, dib);
	memcpy(untyped_hashset__slot_value(s, sl), value, s->vsiz);
}

static void
untyped_hashset__swap_slot(
	untyped_hashset *s, untyped_hashset_slot *sl, size_t *hash, size_t *dib, void *value)
{
	untyped_hashset_slot *tmp = malloc(untyped_hashset__slot_size(s));
	passert(tmp != NULL);
	memcpy(tmp, sl, untyped_hashset__slot_size(s));

	untyped_hashset_slot__set_hash(sl, *hash);
	untyped_hashset_slot__set_dib(sl, *dib);
	memcpy(untyped_hashset__slot_value(s, sl), value, s->vsiz);

	*hash = untyped_hashset_slot__get_hash(tmp);
	*dib = untyped_hashset_slot__get_dib(tmp);
	memcpy(value, untyped_hashset__slot_value(s, tmp), s->vsiz);
}

__attribute__((__pure__))
static double
untyped_hashset__get_load(const untyped_hashset *s)
{
	return (double)s->count / (double)s->cap;
}

static const void *
untyped_hashset__insert_impl(untyped_hashset *s, size_t hash, void *value);

static void
untyped_hashset__rehash(untyped_hashset *s, size_t new_cap)
{
	untyped_hashset tmp;
	memcpy(&tmp, s, sizeof(tmp));
	s->cap = new_cap;
	s->count = 0;
	s->slots = calloc(new_cap, untyped_hashset__slot_size(s));
	passert(s->slots != NULL);
	for (size_t i = 0; i < tmp.cap; i++) {
		untyped_hashset_slot *sl = untyped_hashset__get_slot(&tmp, i);
		if (untyped_hashset_slot__is_occupied(sl)) {
			const size_t hash = untyped_hashset_slot__get_hash(sl);
			void *value = untyped_hashset__slot_value(s, sl);
			untyped_hashset__insert_impl(s, hash, value);
		}
	}
	free(tmp.slots);
}

untyped_hashset *
untyped_hashset__new(
	untyped_hashset__equality_t equality,
	untyped_hashset__hash_t hash,
	untyped_hashset__destroy_value_t destroy_value,
	size_t value_size,
	double load_factor)
{
	assert(equality);
	assert(hash);

	untyped_hashset *s = malloc(sizeof(*s));
	passert(s != NULL);
	s->eq = equality;
	s->hasher = hash;
	s->dtor = destroy_value;
	s->vsiz = value_size;
	s->hseed = (size_t)random();
	s->cap = 0;
	s->count = 0;
	s->factor = load_factor;
	s->slots = NULL;
	return s;
}

void untyped_hashset__free(untyped_hashset *s)
{
	assert(s);
	untyped_hashset__clear(s);
	free(s);
}

size_t
untyped_hashset__size(const untyped_hashset *s)
{
	assert(s);
	return s->count;
}

static untyped_hashset_slot*
untyped_hashset__find(untyped_hashset *s, const void *value, size_t* found_pos)
{
	if (!s->count)
		return NULL;

	const size_t hash = s->hasher(value, s->hseed) >> 1;
	const size_t mask = s->cap - 1; /* because it's a power of 2 */

	size_t pos = hash & mask;
	size_t dib = 0;
	while (true) {
		untyped_hashset_slot *sl = untyped_hashset__get_slot(s, pos);

		if (!untyped_hashset_slot__is_occupied(sl)) {
			/* Found an empty slot. The element definitely
			 * doesn't exist in the set.
			 */
			return NULL;
		}
		else if (dib > untyped_hashset_slot__get_dib(sl)) {
			/* Found an occupied slot but it's richer than us,
			 * which also means the element doesn't exist. It
			 * cannot be the element we're looking for, because
			 * if it was, there would been a swap during
			 * insertion.
			 */
			return NULL;
		}
		else if (untyped_hashset__slot_value_equals(s, sl, hash, value)) {
			/* This is the element we've been searching for. */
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
untyped_hashset__contains(const untyped_hashset *s, const void *value)
{
	assert(s);
	assert(value);
	return untyped_hashset__find(__UNCONST(s), value, NULL) != NULL;
}

void untyped_hashset__clear(untyped_hashset *s)
{
	assert(s);
	if (s->dtor) {
		for (size_t i = 0; i < s->cap; i++) {
			untyped_hashset_slot *sl = untyped_hashset__get_slot(s, i);
			untyped_hashset__clear_slot(s, sl);
		}
	}
	free(s->slots);
	s->cap = 0;
	s->count = 0;
	s->slots = NULL;
}

const void *
untyped_hashset__insert(untyped_hashset *s, void *value)
{
	assert(s);
	assert(value);
	if (!s->cap || untyped_hashset__get_load(s) >= s->factor) {
		/* The set is becoming too occupied. Needs to grow. */
		untyped_hashset__rehash(s, MAX(s->cap * 2, HASHSET_INITIAL_CAPACITY));
	}
	const size_t hash = s->hasher(value, s->hseed) >> 1;
	return untyped_hashset__insert_impl(s, hash, value);
}

static const void *
untyped_hashset__insert_impl(untyped_hashset *s, size_t hash, void *value)
{
	const size_t mask = s->cap - 1; /* because it's a power of 2 */

	size_t pos = hash & mask;
	size_t dib = 0;
	untyped_hashset_slot *ret = NULL;
	while (true) {
		untyped_hashset_slot *sl = untyped_hashset__get_slot(s, pos);

		if (!untyped_hashset_slot__is_occupied(sl)) {
			/* Found an empty slot. The element definitely
			 * doesn't exist in the set.
			 */
			untyped_hashset__occupy_slot(s, sl, hash, dib, value);
			s->count++;
			if (ret == NULL)
				ret = sl;
			break;
		}
		else if (dib > untyped_hashset_slot__get_dib(sl)) {
			/* Found an occupied slot but it's richer than us,
			 * which also means the element doesn't
			 * exist. Replace the slot with the current
			 * element, and continue to find another slot for
			 * the rich (which is going to be poorer).
			 */
			untyped_hashset__swap_slot(s, sl, &hash, &dib, value);
			if (ret == NULL)
				ret = sl;
			/* Don't break yet. Just record that we're going to
			 * return this element.
			 */
		}
		else if (untyped_hashset__slot_value_equals(s, sl, hash, value)) {
			/* Found an old element. Destroy it, and place the
			 * new one here.
			 */
			untyped_hashset__occupy_slot(s, sl, hash, dib, value);
			s->count++;
			if (ret == NULL)
				ret = sl;
			break;
		}

		pos = (pos + 1) & mask;
		dib++;
	}
	return untyped_hashset__slot_value(s, ret);
}

bool
untyped_hashset__remove(untyped_hashset *s, const void *value)
{
	assert(s);
	assert(value);

	size_t pos;
	untyped_hashset_slot *sl = untyped_hashset__find(s, value, &pos);
	if (!s) {
		return false;
	}

	untyped_hashset__clear_slot(s, sl);
	s->count--;

	/* It's not obvious what to do when the set becomes too
	 * vacant. More specifically, what should the lower bound of the
	 * load factor be for a shrinking rehash to happen? For now we use
	 * s->factor/4 as the threshold, but there might be a better
	 * number.
	 */
	if (untyped_hashset__get_load(s) < s->factor / 4 && s->count > HASHSET_INITIAL_CAPACITY) {
		untyped_hashset__rehash(s, MAX(s->cap / 2, HASHSET_INITIAL_CAPACITY));
		return true;
	}

	/* The set isn't too vacant yet. But either way we must not leave
	 * the cleared slot behind, because it will hinder lookups. We
	 * could leave a deletion marker there, but someone found that it
	 * was better to shift elements backwards to fill the gap. So let's
	 * do that instead:
	 * https://codecapsule.com/2013/11/17/robin-hood-hashing-backward-shift-deletion/
	 */
	const size_t mask = s->cap - 1;
	while (true) {
		const size_t next_pos = (pos + 1) & mask;
		untyped_hashset_slot *next_sl =
		    untyped_hashset__get_slot(s, next_pos);

		if (!untyped_hashset_slot__is_occupied(next_sl)) {
			/* Found an empty slot, which means we are done. */
			break;
		}
		else if (untyped_hashset_slot__get_dib(next_sl) == 0) {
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
			untyped_hashset_slot__set_dib(
				next_sl,
				untyped_hashset_slot__get_dib(next_sl) - 1);
			memcpy(sl, next_sl, untyped_hashset__slot_size(s));
			pos = next_pos;
		}
	}
	return true;
}

static inline
__typeof__(const untyped_hashset *) *
untyped_hashset_iterator__set(untyped_hashset_iterator *it)
{
	return (__typeof__(const untyped_hashset *) *)&it->_it[0];
}

static inline
const __typeof__(const untyped_hashset *) *
untyped_hashset_iterator__set_const(const untyped_hashset_iterator *it)
{
	return (const __typeof__(const untyped_hashset *) *)
	    untyped_hashset_iterator__set(__UNCONST(it));
}

static inline
size_t *
untyped_hashset_iterator__slot_idx(untyped_hashset_iterator *it)
{
	return (size_t *)&it->_it[sizeof(untyped_hashset *)];
}

static inline
const size_t *
untyped_hashset_iterator__slot_idx_const(const untyped_hashset_iterator *it)
{
	return (const size_t *)untyped_hashset_iterator__slot_idx(__UNCONST(it));
}

untyped_hashset_iterator
untyped_hashset__iterator(const untyped_hashset *s)
{
	assert(s);

	untyped_hashset_iterator it;
	__typeof__(const untyped_hashset *) *_s = untyped_hashset_iterator__set(&it);
	size_t *_idx = untyped_hashset_iterator__slot_idx(&it);
	*_s = s;

	for (size_t i = 0; i < s->cap; i++) {
		untyped_hashset_slot *sl = untyped_hashset__get_slot(__UNCONST(s), i);
		if (untyped_hashset_slot__is_occupied(sl)) {
			/* It's in fact a pointer to the map and the slot
			 * index!
			 */
			*_idx = i;
			return it;
		}
	}

	/* The set is empty. The iterator points at an out-of-bounds place.
	 */
	*_idx = s->cap;
	return it;
}

bool
untyped_hashset_iterator__is_end(const untyped_hashset_iterator *it)
{
	assert(it);
	const untyped_hashset *s = *untyped_hashset_iterator__set_const(it);
	const size_t idx = *untyped_hashset_iterator__slot_idx_const(it);
	return idx >= s->cap;
}

const void *
untyped_hashset_iterator__value(const untyped_hashset_iterator *it)
{
	assert(it);

	const untyped_hashset *s = *untyped_hashset_iterator__set_const(it);
	const size_t idx = *untyped_hashset_iterator__slot_idx_const(it);
	assert(idx < s->cap);

	untyped_hashset_slot *sl = untyped_hashset__get_slot(__UNCONST(s), idx);
	assert(untyped_hashset_slot__is_occupied(sl));

	return untyped_hashset__slot_value(__UNCONST(s), sl);
}

void
untyped_hashset_iterator__next(untyped_hashset_iterator *it)
{
	assert(it);
	const untyped_hashset *s = *untyped_hashset_iterator__set(it);
	size_t *_idx = untyped_hashset_iterator__slot_idx(it);

	for (size_t i = *_idx + 1; i < s->cap; i++) {
		untyped_hashset_slot *sl = untyped_hashset__get_slot(__UNCONST(s), i);
		if (untyped_hashset_slot__is_occupied(sl)) {
			*_idx = i;
			return;
		}
	}

	*_idx = s->cap;
	return;
}

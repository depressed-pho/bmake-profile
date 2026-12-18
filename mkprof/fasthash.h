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
 * fast-hash and a family of helper functions, ideal for hash maps. The
 * algorithm is explained at https://github.com/ztanml/fast-hash
 */

#include <stdint.h>
#include <string.h>
#include <sys/types.h>

/* Private */
__attribute__((__const__, __always_inline__))
static inline uint64_t
fasthash64__mix(uint64_t hash)
{
	hash ^= hash >> 23;
	hash *= 0x2127599bf4325c37ULL;
	hash ^= hash >> 47;
	return hash;
}

__attribute__((__pure__))
static inline uint64_t
fasthash64(const void *src, size_t len, uint64_t seed)
{
	const uint64_t mult = 0x880355f21e6d1965ULL;

	const uint64_t *pos = (const uint64_t *)src;
	const uint64_t *end = pos + (len / 8);
	uint64_t hash = seed ^ (len * mult);
	uint64_t word;
	while (pos != end) {
		word = *pos++;
		hash ^= fasthash64__mix(word);
		hash *= mult;
	}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
	const unsigned char *pos2 = (const unsigned char *)pos;
	word = 0;
	switch (len & 7) {
	case 7: word ^= (uint64_t)pos2[6] << 48;
	case 6: word ^= (uint64_t)pos2[5] << 40;
	case 5: word ^= (uint64_t)pos2[4] << 32;
	case 4: word ^= (uint64_t)pos2[3] << 24;
	case 3: word ^= (uint64_t)pos2[2] << 16;
	case 2: word ^= (uint64_t)pos2[1] <<  8;
	case 1: word ^= (uint64_t)pos2[0];
		hash ^= fasthash64__mix(word);
		hash *= mult;
	}
#pragma GCC diagnostic pop

	return fasthash64__mix(hash);
}

__attribute__((__pure__))
static inline uint32_t
fasthash32(const void *src, size_t len, uint32_t seed)
{
	const uint64_t hash = fasthash64(src, len, seed);
	return (uint32_t)(hash - (hash >> 32));
}

/*
 * Automatically select 32-bits or 64-bits fast-hash depending on the type
 * of seed.
 */
#define fasthash(src, len, seed)					      \
	_Generic((seed),						      \
		uint64_t: fasthash64,					      \
		uint32_t: fasthash32					      \
		)((src), (len), (seed))

__attribute__((__pure__))
static inline uint64_t
fasthash64_string(const char *str, uint64_t seed)
{
	return fasthash(str, strlen(str), seed);
}

__attribute__((__pure__))
static inline uint32_t
fasthash32_string(const char *str, uint32_t seed)
{
	return fasthash(str, strlen(str), seed);
}

#define fasthash_string(str, seed)					      \
	_Generic((seed),						      \
		uint64_t: fasthash64_string,				      \
		uint32_t: fasthash32_string				      \
	    )((str), (seed))

/*
 * Compute a hash value for any value v where the expressions "&v" and
 * "sizeof(v)" are both well-formed.
 */
#define fasthash_any(v, seed)						      \
	fasthash(&v, sizeof(v), seed)

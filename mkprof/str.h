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
#include <stdint.h>
#include <sys/types.h>

#define NPOS (size_t)-1

typedef struct string_view {
	/* Do not access these fields directly. Always use accessors. */
	const char *_str;
	size_t _len;
} string_view;

static inline string_view
string_view__from_bytes(const char *str, size_t len)
{
	return (string_view) {
		._str = str,
		._len = len
	};
}

static inline char
string_view__at(const string_view *sv, size_t idx)
{
	assert(sv);
	assert(idx < sv->_len);
	return *(sv->_str + idx);
}

/* Return a raw string pointer which isn't NUL-terminated. */
static inline const char *
string_view__data(const string_view *sv)
{
	assert(sv);
	return sv->_str;
}

static inline size_t
string_view__length(const string_view *sv)
{
	assert(sv);
	return sv->_len;
}

/* Find a character c in [begin, end). end being NPOS means the end of
 * the string. Returns NPOS when the character is not found.
 */
size_t string_view__find(const string_view *sv, char c, size_t begin, size_t end);

/* Return a substring of [begin, end). end being NPOS means the end of the
 * string.
 */
string_view string_view__substr(const string_view *sv, size_t begin, size_t end);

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

#include <stddef.h>
#include <stdlib.h>

#define VECTOR_TYPE(name) struct vector_of_ ## name

#define VECTOR_DEFINE(name, type, dtor)					      \
	struct vector_of_ ## name {					      \
		size_t cap;						      \
		size_t len;						      \
		type *elems;						      \
	};								      \
	static void(*vector_of_ ## name ## _dtor)(type *) = dtor;	      \
									      \
	__attribute__((__warn_unused_result__))				      \
	static inline VECTOR_TYPE(name) *				      \
	vector_of_ ## name ## _new(void)				      \
	{								      \
		VECTOR_TYPE(name) *vec = malloc(sizeof(VECTOR_TYPE(name)));   \
		vec->cap = 0;						      \
		vec->len = 0;						      \
		vec->elems = NULL;					      \
		return vec;						      \
	}								      \
									      \
	static inline void						      \
	vector_of_ ## name ## _free(VECTOR_TYPE(name) *vec)		      \
	{								      \
		if (vector_of_ ## name ## _dtor != NULL) {		      \
			for (size_t i = 0; i < vec->len; i++)		      \
				vector_of_ ## name ## _dtor(&vec->elems[i]);  \
		}							      \
		free(vec->elems);					      \
		free(vec);						      \
	}

#define vector_new(name) vector_of_ ## name ## _new
#define vector_free(name) vector_of_ ## name ## _free

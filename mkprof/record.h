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

#include <stdio.h>
#include <stdint.h>
#include <time.h>

typedef enum record_type {
	RT_DEFINE_STRING = 0x01,
	RT_BEGIN_FILE,
	RT_END_FILE,
	RT_BEGIN_INCLUDE,
	RT_END_INCLUDE,
	RT_VAR_ASSIGNMENT,
	RT_VAR_EXPANSION,
	RT_UNUSED_VARIABLE,
} record_type;

typedef struct record {
	record_type type;
	uint_fast64_t process;
	struct timespec time;
	union {
		struct {
			uint_fast64_t id;
			char *str;
		} define_str;
		struct {
			uint_fast64_t path;
		} begin_file;
		struct {
			size_t line_no;
			uint_fast64_t path;
		} begin_include;
		struct {
			size_t line_no;
			uint_fast64_t var_name;
			struct timespec duration;
		} var_assignment;
		struct {
			uint_fast64_t path;
			size_t line_no;
			struct timespec duration;
		} var_expansion;
		struct {
			uint_fast64_t path;
			size_t line_no;
			uint_fast64_t var_name;
		} unused_var;
	} data;
} record;

typedef struct record_reader record_reader;

record_reader *record_reader__new(const char *path);
void record_reader__free(record_reader *rr);
const char* record_reader__file_path(const record_reader *rr);
const record *record_reader__next(record_reader *rr);

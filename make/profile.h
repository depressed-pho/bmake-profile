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

/*
 * Profiling makefile parsing and variable expansion.
 */

#ifndef MAKE_PROFILE_H
#define MAKE_PROFILE_H

#include "make.h"

/*
 * Initialize the profiling module.
 */
void Profile_Init(void);

/*
 * Uninitialize the profiling module.
 */
void Profile_End(void);

/*
 * Record that parsing the top-level makefile has begun. This has to be
 * paired with Profile_EndFile().
 */
void Profile_BeginFile(const char *fName);

/*
 * Record that parsing the top-level makefile has ended.
 */
void Profile_EndFile(void);

/*
 * Record that .include of fName occured at lineNo of the current
 * file. This has to be paired with Profile_EndInclude().
 */
void Profile_BeginInclude(unsigned lineNo, const char *fName);

/*
 * Record the end of including a file.
 */
void Profile_EndInclude(void);

/*
 * Record that a variable assignment occured at lineNo of the current
 * file. This has to be paired with Profile_EndAssignment().
 */
void Profile_BeginAssignment(unsigned lineNo, const char *varName);

/*
 * Record the end of the last variable assignment.
 */
void Profile_EndAssignment(void);

/*
 * Record that a variable expansion (but not during an assignment) occured
 * at lineNo of the current file (when fName is NULL) or a given file (when
 * it's not). This has to be paired with Profile_EndExpansion().
 */
void Profile_BeginExpansion(const char *fName, unsigned lineNo);

/*
 * Record the end of the last variable expansion.
 */
void Profile_EndExpansion(void);

/*
 * Record that a variable was defined but was never used.
 */
void Profile_UnusedVariable(const char *fName, unsigned lineNo, const char *varName);

#endif

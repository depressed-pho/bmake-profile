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
 * Profiling makefile parsing and variable expansion. The file mkprof.out
 * starts with the following header:
 *
 * +--------------+---------+
 * |    Magic     | Version |
 * +==============+=========+
 * | "bmake-prof" |  0x01   |
 * +--------------+---------+
 *
 * After that, any number of records follow. VarUInt is a variable-length
 * litle-endian unsigned integer which is represented as follows:
 *
 * n <=     0x7F: 1xxxxxxx                   (1 octet)
 * n <=   0x3FFF: 1xxxxxxx 0xxxxxxx          (2 octets)
 * n <= 0x1FFFFF: 1xxxxxxx 0xxxxxxx 0xxxxxxx (3 octets)
 * ...
 *
 * String is represented as follows:
 * +---------+------------------------+
 * | Length  |         Data           |
 * +=========+========================+
 * | VarUInt | (any number of octets) |
 * +---------+------------------------+
 *
 * TimeStamp and Duration are both represented as follows:
 * +---------+----------+
 * |  Secs   | NanoSecs |
 * +=========+==========+
 * | VarUInt | VarUInt  |
 * +---------+----------+
 * TimeStamp is a monotonic wallclock time since an unspecified epoch,
 * represented as a pair of seconds and nanoseconds.
 *
 * Definition of a string:
 * +------+---------+----------+--------+
 * | Type | Process | StringID |  Data  |
 * +======+=========+==========+========+
 * | 0x01 | VarUInt | VarUInt  | string |
 * +------+---------+----------+--------+
 * StringID is scoped in "Process" which is an identifier that uniquely
 * identifies a process. ID 0 is reserved for an empty string and cannot be
 * defined. It is an error to redefine an existing string ID.
 *
 * Beginning of the top-level makefile:
 * +------+---------+-----------+----------+
 * | Type | Process |   Time    | FilePath |
 * +======+=========+===========+==========+
 * | 0x02 | VarUInt | TimeStamp | StringID |
 * +------+---------+-----------+----------+
 *
 * End of the top-level makefile:
 * +------+---------+-----------+
 * | Type | Process |   Time    |
 * +======+=========+===========+
 * | 0x03 | VarUInt | TimeStamp |
 * +------+---------+-----------+
 *
 * Beginning of including a makefile:
 * +------+---------------------+---------+----------+
 * | Type | Process |   Time    | LineNo  | FilePath |
 * +======+=========+===========+=========+==========+
 * | 0x04 | VarUInt | TimeStamp | VarUInt | StringID |
 * +------+---------+-----------+---------+----------+
 * where LineNo is the line number of the current file that had the
 * .include directive. FilePath is the file it included.
 *
 * End of including a makefile:
 * +------+---------+-----------+
 * | Type | Process |   Time    |
 * +======+=========+===========+
 * | 0x05 | VarUInt | TimeStamp |
 * +------+---------+-----------+
 *
 * Variable assignment:
 * +------+---------+-----------+---------+----------+----------+
 * | Type | Process |   Time    | LineNo  | VarName  | Duration |
 * +======+=========+===========+=========+==========+==========+
 * | 0x06 | VarUInt | TimeStamp | VarUInt | StringID | Duration |
 * +------+---------+-----------+---------+----------+----------+
 * where Duration is the time taken for the assignment.
 *
 * Variable expansion:
 * +------+---------+-----------+----------+---------+----------+
 * | Type | Process |   Time    | FilePath | LineNo  | Duration |
 * +======+=========+===========+==========+=========+==========+
 * | 0x07 | VarUInt | TimeStamp | StringID | VarUInt | Duration |
 * +------+---------+-----------+----------+---------+----------+
 * where "FilePath" is empty when the expansion happened while parsing a
 * makefile, in which case the makefile should be derived from the context.
 *
 * Unused variable:
 * +------+---------+-----------+----------+---------+----------+
 * | Type | Process |   Time    | FilePath | LineNo  | VarName  |
 * +======+=========+===========+==========+=========+==========+
 * | 0x08 | VarUInt | TimeStamp | StringID | VarUInt | StringID |
 * +------+---------+-----------+----------+---------+----------+
 */

#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/param.h>
#include <time.h>

#include "make.h"
#include "buf.h"
#include "hash.h"
#include "profile.h"

typedef struct {
	uint8_t version;
} Header;

typedef enum {
	RT_DEFINE_STRING = 0x01,
	RT_BEGIN_FILE,
	RT_END_FILE,
	RT_BEGIN_INCLUDE,
	RT_END_INCLUDE,
	RT_VAR_ASSIGNMENT,
	RT_VAR_EXPANSION,
	RT_UNUSED_VARIABLE,
} RecordType;

typedef struct {
	RecordType type;
	struct timespec time;
	union {
		struct {
			char *fName;
		} beginFile;
		struct {
			size_t lineNo;
			char *fName;
		} beginInclude;
		struct {
			size_t lineNo;
			char *varName;
			struct timespec duration;
		} varAssignment;
		struct {
			char *fName;
			size_t lineNo;
			struct timespec duration;
		} varExpansion;
		struct {
			char *fName;
			size_t lineNo;
			char *varName;
		} unusedVar;
	} data;
} Record;

static FILE *profOut = NULL;
static uint_fast64_t process;
static struct timespec epoch;
static pthread_t recorderThr;

static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t recorderNotified = PTHREAD_COND_INITIALIZER;
static bool shouldStop;
static Deque writeQ;
static Record lastAssignment;
static Record lastExpansion;

static void* Recorder_Main(void*);
static void Header_Write(FILE *, Header *);
static void Header_Read(FILE *, const char *, Header *);
static void Record_WriteAndDestroy(FILE *, HashTable *, Record *);
static void Record_WriteCommonHeader(Buffer *, Record *);
static void Record_WriteString(Buffer *, const char *);
static void Record_WriteStringID(FILE *, Buffer *, HashTable *, const char *);
static void Record_WriteTimespec(Buffer *, struct timespec);
static void Record_WriteVarUInt(Buffer *, uintmax_t);

static struct timespec
diff_timespec(struct timespec t0, struct timespec t1)
{
	struct timespec d;
	d.tv_sec = t1.tv_sec - t0.tv_sec;
	d.tv_nsec = t1.tv_nsec - t0.tv_nsec;
	if (d.tv_nsec < 0) {
		d.tv_sec--;
		d.tv_nsec += (long)1000 * 1000 * 1000;
	}
	return d;
}

static void
Record_Init(Record *r, RecordType type)
{
	r->type = type;

	if (clock_gettime(CLOCK_MONOTONIC, &r->time) != 0)
		Punt("Can't get CLOCK_MONOTONIC: %s", strerror(errno));
}

static struct timespec
Record_MeasureDuration(const Record *r)
{
	struct timespec t1;

	if (clock_gettime(CLOCK_MONOTONIC, &t1) != 0)
		Punt("Can't get CLOCK_MONOTONIC: %s", strerror(errno));
	return diff_timespec(r->time, t1);
}

void
Profile_Init(void)
{
	char *outFile;
	char buf[MAXPATHLEN + 1];

	if (!opts.profile)
		return;

	/* Find out where to place mkprof.out */
	outFile = getenv("MAKE_PROF_OUTPUT");
	if (outFile == NULL) {
		FStr objdir = Var_Value(SCOPE_GLOBAL, ".OBJDIR");
		assert(objdir.str != NULL);
		if ((size_t)snprintf(buf, sizeof(buf), "%s/mkprof.out", objdir.str) >= sizeof(buf))
			Punt(".OBJDIR too long: %s", objdir.str);
		outFile = buf;
		if (setenv("MAKE_PROF_OUTPUT", outFile, 1) != 0)
			Punt("Can't set MAKE_PROF_OUTPUT: %s", strerror(errno));
	}

	/* Open it for appending, take a lock, and if it's empty, write a
	 * header.
	 */
	if ((profOut = fopen(outFile, "a+")) == NULL)
		Punt("Cannot open `%s' for writing: %s", outFile, strerror(errno));

	flock(fileno(profOut), LOCK_EX);
	if (ftell(profOut) == 0) {
		/* 1 is the current version. */
		Header hd = {.version = 1};
		Header_Write(profOut, &hd);
		fflush(profOut);
	}
	else {
		/* It's not empty. Check if it's reallly a file we
		 * expect.
		 */
		Header hd;

		fseek(profOut, 0, SEEK_SET);
		Header_Read(profOut, outFile, &hd);

		switch (hd.version) {
		case 1:
			/* It's the current version. */
			break;
		default:
			Punt("Unknown file version in `%s': %"PRIu8, outFile, hd.version);
		}
	}
	flock(fileno(profOut), LOCK_UN);

	/* Can't just use getpid(2) because it may wrap around. Place it on
	 * the higher half of the 64 bits and fill the rest with random.
	 */
	{
		const uint_fast64_t pid_mask = ((uint_fast64_t)1 << (sizeof(pid_t) * 8)) - 1;
		process =
		    (((uint_fast64_t)getpid() & pid_mask) << 32) |
		    ((uint_fast64_t)random() & 0xFFFFFFFF);
	}
	/* The epoch of timestamps is unspecified, which means it can be
	 * now. This greatly reduces the number of octets required to
	 * represent them.
	 */
	if (clock_gettime(CLOCK_MONOTONIC, &epoch) != 0)
		Punt("Can't get CLOCK_MONOTONIC: %s", strerror(errno));
	shouldStop = false;
	Deque_Init(&writeQ, sizeof(Record));
	lastAssignment.data.varAssignment.lineNo = 0;
	lastExpansion.data.varExpansion.lineNo = 0;

	/* Profiling is obviously very sensitive to timing, but we must
	 * always flock(2) our output file because there are potentially
	 * many processes that have to write records concurrently to it. So
	 * we spawn a separate thread to offload the file I/O.
	 */
	if (pthread_create(&recorderThr, NULL, Recorder_Main, NULL) != 0)
		Punt("Failed to spawn a thread: %s", strerror(errno));

	/* writeQ is shared between the main thread and the recorder
	 * thread, and is synchronized using mutex. The ownership of
	 * profOut has been moved to the recorder thread at this point.
	 */
}

void
Profile_End(void)
{
	if (!opts.profile)
		return;

	pthread_mutex_lock(&mutex);
	shouldStop = true;
	pthread_mutex_unlock(&mutex);
	pthread_cond_signal(&recorderNotified);
	pthread_join(recorderThr, NULL);

	Deque_Done(&writeQ);
	fclose(profOut);
	profOut = NULL;
}

void
Profile_BeginFile(const char *fName)
{
	char *fNameCopy;
	char buf[MAXPATHLEN + 1];
	Record *rec;

	if (!opts.profile)
		return;

	if (strcmp(fName, "(stdin)") != 0) {
		cached_realpath(fName, buf);
		fName = buf;
	}

	fNameCopy = bmake_strdup(fName);
	pthread_mutex_lock(&mutex);

	rec = Deque_PushBack(&writeQ);
	Record_Init(rec, RT_BEGIN_FILE);
	rec->data.beginFile.fName = fNameCopy;

	pthread_mutex_unlock(&mutex);
	pthread_cond_signal(&recorderNotified);
}

void
Profile_EndFile(void)
{
	Record *rec;

	if (!opts.profile)
		return;

	pthread_mutex_lock(&mutex);

	rec = Deque_PushBack(&writeQ);
	Record_Init(rec, RT_END_FILE);

	pthread_mutex_unlock(&mutex);
	pthread_cond_signal(&recorderNotified);
}

void
Profile_BeginInclude(unsigned lineNo, const char *fName)
{
	char *fNameCopy;
	char buf[MAXPATHLEN + 1];
	Record *rec;

	if (!opts.profile)
		return;

	cached_realpath(fName, buf);

	fNameCopy = bmake_strdup(buf);
	pthread_mutex_lock(&mutex);

	rec = Deque_PushBack(&writeQ);
	Record_Init(rec, RT_BEGIN_INCLUDE);
	rec->data.beginInclude.lineNo = lineNo;
	rec->data.beginInclude.fName = fNameCopy;

	pthread_mutex_unlock(&mutex);
	pthread_cond_signal(&recorderNotified);
}

void
Profile_EndInclude(void)
{
	Record *rec;

	if (!opts.profile)
		return;

	pthread_mutex_lock(&mutex);

	rec = Deque_PushBack(&writeQ);
	Record_Init(rec, RT_END_INCLUDE);

	pthread_mutex_unlock(&mutex);
	pthread_cond_signal(&recorderNotified);
}

void
Profile_BeginAssignment(unsigned lineNo, const char *varName)
{
	if (!opts.profile)
		return;

	/* Assert that there is no assignment going on at the moment. */
	assert(lastAssignment.data.varAssignment.lineNo == 0);

	Record_Init(&lastAssignment, RT_VAR_ASSIGNMENT);
	lastAssignment.data.varAssignment.lineNo = lineNo;
	lastAssignment.data.varAssignment.varName = bmake_strdup(varName);
}

void
Profile_EndAssignment(void)
{
	Record *rec;

	if (!opts.profile)
		return;

	/* Assert that an assignment is going on. */
	assert(lastAssignment.data.varAssignment.lineNo != 0);

	lastAssignment.data.varAssignment.duration =
	    Record_MeasureDuration(&lastAssignment);

	pthread_mutex_lock(&mutex);

	rec = Deque_PushBack(&writeQ);
	memcpy(rec, &lastAssignment, sizeof(Record));

	pthread_mutex_unlock(&mutex);
	pthread_cond_signal(&recorderNotified);

	/* The assignment is over. */
	lastAssignment.data.varAssignment.lineNo = 0;
	lastAssignment.data.varAssignment.varName = NULL;
}

void
Profile_BeginExpansion(const char *fName, unsigned lineNo)
{
	if (!opts.profile)
		return;

	/* Assert that there is no expansion going on at the moment. */
	assert(lastExpansion.data.varExpansion.lineNo == 0);

	Record_Init(&lastExpansion, RT_VAR_EXPANSION);
	lastExpansion.data.varExpansion.fName  = fName ? bmake_strdup(fName) : NULL;
	lastExpansion.data.varExpansion.lineNo = lineNo;
}

void
Profile_EndExpansion(void)
{
	Record *rec;

	if (!opts.profile)
		return;

	/* Assert that an expansion is going on. */
	assert(lastExpansion.data.varExpansion.lineNo != 0);

	lastExpansion.data.varExpansion.duration =
	    Record_MeasureDuration(&lastExpansion);

	pthread_mutex_lock(&mutex);

	rec = Deque_PushBack(&writeQ);
	memcpy(rec, &lastExpansion, sizeof(Record));

	pthread_mutex_unlock(&mutex);
	pthread_cond_signal(&recorderNotified);

	/* The expansion is over. */
	lastExpansion.data.varExpansion.lineNo = 0;
}

void
Profile_UnusedVariable(const char *fName, unsigned lineNo, const char *varName)
{
	char *fNameCopy;
	char *varNameCopy;
	Record *rec;

	if (!opts.profile)
		return;

	fNameCopy = bmake_strdup(fName);
	varNameCopy = bmake_strdup(varName);
	pthread_mutex_lock(&mutex);

	rec = Deque_PushBack(&writeQ);
	Record_Init(rec, RT_UNUSED_VARIABLE);
	rec->data.unusedVar.fName = fNameCopy;
	rec->data.unusedVar.lineNo = lineNo;
	rec->data.unusedVar.varName = varNameCopy;

	pthread_mutex_unlock(&mutex);
	pthread_cond_signal(&recorderNotified);
}

static void*
Recorder_Main(void*)
{
	HashTable strings;
	HashTable_Init(&strings);

	pthread_mutex_lock(&mutex);
	while (true) {
		Record rec;

		while (!shouldStop && Deque_Size(&writeQ) == 0)
			pthread_cond_wait(&recorderNotified, &mutex);

		/* We must not stop, even if we're asked to, until the
		 * queue is completely drained.
		 */
		if (shouldStop && Deque_Size(&writeQ) == 0)
			break;

		/* We can't hold the lock while writing the record to the
		 * file. If we held it, then what's the point of having a
		 * separate thread? So move the record out of the queue and
		 * release the lock immediately.
		 */
		memcpy(&rec, Deque_PopFront(&writeQ), sizeof(Record));
		pthread_mutex_unlock(&mutex);

		flock(fileno(profOut), LOCK_EX);
		Record_WriteAndDestroy(profOut, &strings, &rec);
		fflush(profOut);
		flock(fileno(profOut), LOCK_UN);

		pthread_mutex_lock(&mutex);
	}
	pthread_mutex_unlock(&mutex);

	HashTable_Done(&strings);
	return NULL;
}

static void
Record_WriteAndDestroy(FILE *out, HashTable *strings, Record *rec)
{
	Buffer buf;
	Buf_Init(&buf);

	Record_WriteCommonHeader(&buf, rec);
	switch (rec->type) {
	case RT_DEFINE_STRING:
		Punt("RT_DEFINE_STRING cannot be directly sent to the recorder thread");
		break;

	case RT_BEGIN_FILE:
		Record_WriteStringID(out, &buf, strings, rec->data.beginFile.fName);
		free(rec->data.beginFile.fName);
		break;

	case RT_END_FILE:
		break;

	case RT_BEGIN_INCLUDE:
		Record_WriteVarUInt(&buf, rec->data.beginInclude.lineNo);
		Record_WriteStringID(out, &buf, strings, rec->data.beginInclude.fName);
		free(rec->data.beginInclude.fName);
		break;

	case RT_END_INCLUDE:
		break;

	case RT_VAR_ASSIGNMENT:
		Record_WriteVarUInt(&buf, rec->data.varAssignment.lineNo);
		Record_WriteStringID(out, &buf, strings, rec->data.varAssignment.varName);
		free(rec->data.varAssignment.varName);
		Record_WriteTimespec(&buf, rec->data.varAssignment.duration);
		break;

	case RT_VAR_EXPANSION:
		if (rec->data.varExpansion.fName) {
			Record_WriteStringID(out, &buf, strings, rec->data.varExpansion.fName);
			free(rec->data.varExpansion.fName);
		}
		else {
			Record_WriteStringID(out, &buf, strings, "");
		}
		Record_WriteVarUInt(&buf, rec->data.varExpansion.lineNo);
		Record_WriteTimespec(&buf, rec->data.varExpansion.duration);
		break;

	case RT_UNUSED_VARIABLE:
		Record_WriteStringID(out, &buf, strings, rec->data.unusedVar.fName);
		free(rec->data.unusedVar.fName);
		Record_WriteVarUInt(&buf, rec->data.unusedVar.lineNo);
		Record_WriteStringID(out, &buf, strings, rec->data.unusedVar.varName);
		free(rec->data.unusedVar.varName);
		break;

	default:
		Punt("Unknown record type: %d", rec->type);
	}

	fwrite(buf.data, 1, buf.len, out);
	Buf_Done(&buf);
}

static void
Header_Write(FILE *out, Header *hd)
{
	fprintf(out, "bmake-prof%c", hd->version);
}

static void
Header_Read(FILE *in, const char *fName, Header *hd)
{
	if (fscanf(in, "bmake-prof%c", &hd->version) < 1)
		Punt("File `%s' does not have a valid header", fName);
}

static void
Record_WriteCommonHeader(Buffer *buf, Record *rec)
{
	Buf_AddByte(buf, (char)rec->type);
	Record_WriteVarUInt(buf, process);
	Record_WriteTimespec(buf, diff_timespec(epoch, rec->time));
}

static void
Record_WriteString(Buffer *buf, const char *str) {
	Record_WriteVarUInt(buf, strlen(str));
	Buf_AddStr(buf, str);
}

static void
Record_WriteStringID(FILE *out, Buffer *buf, HashTable *strings, const char *str) {
	if (str[0] == '\0') {
		Record_WriteVarUInt(buf, 0);
	}
	else {
		void *id = HashTable_FindValue(strings, str);

		if (id == NULL) {
			Buffer tmp;

			id = (void *)((uintptr_t)strings->numEntries + 1);
			HashTable_Set(strings, str, id);

			Buf_Init(&tmp);
			Buf_AddByte(&tmp, (char)RT_DEFINE_STRING);
			Record_WriteVarUInt(&tmp, process);
			Record_WriteVarUInt(&tmp, (uintptr_t)id);
			Record_WriteString(&tmp, str);
			fwrite(tmp.data, 1, tmp.len, out);
			Buf_Done(&tmp);
		}

		Record_WriteVarUInt(buf, (uintptr_t)id);
	}
}

static void
Record_WriteTimespec(Buffer *buf, struct timespec ts)
{
	Record_WriteVarUInt(buf, (uintmax_t)ts.tv_sec);
	Record_WriteVarUInt(buf, (uintmax_t)ts.tv_nsec);
}

static void
Record_WriteVarUInt(Buffer *buf, uintmax_t n)
{
	while (n > 0x7F) {
		Buf_AddByte(buf, (char)(0x80 | (n & 0x7F)));
		n >>= 7;
	}
	Buf_AddByte(buf, (char)n);
}

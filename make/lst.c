/* $NetBSD: lst.c,v 1.108 2024/04/27 17:33:46 rillig Exp $ */

/*
 * Copyright (c) 1988, 1989, 1990, 1993
 *	The Regents of the University of California.  All rights reserved.
 *
 * This code is derived from software contributed to Berkeley by
 * Adam de Boor.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include "make.h"

MAKE_RCSID("$NetBSD: lst.c,v 1.108 2024/04/27 17:33:46 rillig Exp $");

static ListNode *
LstNodeNew(ListNode *prev, ListNode *next, void *datum)
{
	ListNode *ln = bmake_malloc(sizeof *ln);

	ln->prev = prev;
	ln->next = next;
	ln->datum = datum;

	return ln;
}

void
Lst_Done(List *list)
{
	ListNode *ln, *next;

	for (ln = list->first; ln != NULL; ln = next) {
		next = ln->next;
		free(ln);
	}
}

void
Lst_DoneFree(List *list)
{
	ListNode *ln, *next;

	for (ln = list->first; ln != NULL; ln = next) {
		next = ln->next;
		free(ln->datum);
		free(ln);
	}
}

/* Insert a new node with the datum before the given node. */
void
Lst_InsertBefore(List *list, ListNode *ln, void *datum)
{
	ListNode *newNode;

	assert(datum != NULL);

	newNode = LstNodeNew(ln->prev, ln, datum);

	if (ln->prev != NULL)
		ln->prev->next = newNode;
	ln->prev = newNode;

	if (ln == list->first)
		list->first = newNode;
}

/* Add a piece of data at the start of the given list. */
void
Lst_Prepend(List *list, void *datum)
{
	ListNode *ln;

	assert(datum != NULL);

	ln = LstNodeNew(NULL, list->first, datum);

	if (list->first == NULL) {
		list->first = ln;
		list->last = ln;
	} else {
		list->first->prev = ln;
		list->first = ln;
	}
}

/* Add a piece of data at the end of the given list. */
void
Lst_Append(List *list, void *datum)
{
	ListNode *ln;

	assert(datum != NULL);

	ln = LstNodeNew(list->last, NULL, datum);

	if (list->last == NULL) {
		list->first = ln;
		list->last = ln;
	} else {
		list->last->next = ln;
		list->last = ln;
	}
}

/*
 * Remove the given node from the given list.
 * The datum stored in the node must be freed by the caller, if necessary.
 */
void
Lst_Remove(List *list, ListNode *ln)
{
	/* unlink it from its neighbors */
	if (ln->next != NULL)
		ln->next->prev = ln->prev;
	if (ln->prev != NULL)
		ln->prev->next = ln->next;

	/* unlink it from the list */
	if (list->first == ln)
		list->first = ln->next;
	if (list->last == ln)
		list->last = ln->prev;

	free(ln);
}

/* Replace the datum in the given node with the new datum. */
void
LstNode_Set(ListNode *ln, void *datum)
{
	assert(datum != NULL);

	ln->datum = datum;
}

/*
 * Replace the datum in the given node with NULL.
 * Having NULL values in a list is unusual though.
 */
void
LstNode_SetNull(ListNode *ln)
{
	ln->datum = NULL;
}

/*
 * Return the first node that contains the given datum, or NULL.
 *
 * Time complexity: O(length(list))
 */
ListNode *
Lst_FindDatum(List *list, const void *datum)
{
	ListNode *ln;

	assert(datum != NULL);

	for (ln = list->first; ln != NULL; ln = ln->next)
		if (ln->datum == datum)
			return ln;

	return NULL;
}

/*
 * Move all nodes from src to the end of dst.
 * The source list becomes indeterminate.
 */
void
Lst_MoveAll(List *dst, List *src)
{
	if (src->first != NULL) {
		src->first->prev = dst->last;
		if (dst->last != NULL)
			dst->last->next = src->first;
		else
			dst->first = src->first;

		dst->last = src->last;
	}
#ifdef CLEANUP
	src->first = NULL;
	src->last = NULL;
#endif
}

/* Copy the element data from src to the start of dst. */
void
Lst_PrependAll(List *dst, List *src)
{
	ListNode *ln;

	for (ln = src->last; ln != NULL; ln = ln->prev)
		Lst_Prepend(dst, ln->datum);
}

/* Copy the element data from src to the end of dst. */
void
Lst_AppendAll(List *dst, List *src)
{
	ListNode *ln;

	for (ln = src->first; ln != NULL; ln = ln->next)
		Lst_Append(dst, ln->datum);
}

/* Remove and return the datum at the head of the given list. */
void *
Lst_Dequeue(List *list)
{
	void *datum = list->first->datum;
	Lst_Remove(list, list->first);
	assert(datum != NULL);	/* since NULL would mean end of the list */
	return datum;
}

void
Vector_Init(Vector *v, size_t itemSize)
{
	v->len = 0;
	v->cap = 10;
	v->itemSize = itemSize;
	v->items = bmake_malloc(v->cap * v->itemSize);
}

/*
 * Add space for a new item to the vector and return a pointer to that space.
 * The returned data is valid until the next modifying operation.
 */
void *
Vector_Push(Vector *v)
{
	if (v->len >= v->cap) {
		v->cap *= 2;
		v->items = bmake_realloc(v->items, v->cap * v->itemSize);
	}
	v->len++;
	return Vector_Get(v, v->len - 1);
}

/*
 * Remove the last item from the vector, return the pointer to it.
 * The returned data is valid until the next modifying operation.
 */
void *
Vector_Pop(Vector *v)
{
	assert(v->len > 0);
	v->len--;
	return Vector_Get(v, v->len);
}

#define DEQUE_INITIAL_CAPACITY 8
void
Deque_Init(Deque* d, size_t itemSize)
{
	d->itemSize = itemSize;
	d->cap = DEQUE_INITIAL_CAPACITY;
	d->len = 0;
	d->front = 0;
	d->back = 0;
	d->items = bmake_malloc(d->cap * d->itemSize);
}

static void *
Deque_Extend(Deque* d)
{
	size_t newCap;
	unsigned char *newRing;
	unsigned char *oldRing;

	if (d->len < d->cap)
		return d->items;

	newCap = d->cap * 2;
	newRing = bmake_malloc(newCap * d->itemSize);
	oldRing = d->items;
	/* Copy [front, cap) */
	memcpy(newRing,
	    oldRing + d->front * d->itemSize,
	    (d->cap - d->front) * d->itemSize);
	/* Copy [0, back) */
	memcpy(newRing + (d->cap - d->front) * d->itemSize,
	    oldRing,
	    d->back * d->itemSize);

	free(oldRing);
	d->cap = newCap;
	d->front = 0;
	d->back = d->len;
	d->items = newRing;
	return d->items;
}

/*
 * Add space for a new item to the front of the deque and return a pointer
 * to that space. The returned data is valid until the next modifying
 * operation.
 */
void *
Deque_PushFront(Deque* d)
{
	unsigned char *items = Deque_Extend(d);
	d->len++;
	d->front = d->front > 1 ? d->front - 1 : d->cap - 1;
	return items + d->front * d->itemSize;
}

/*
 * Add space for a new item to the back of the deque and return a pointer
 * to that space. The returned data is valid until the next modifying
 * operation.
 */
void *
Deque_PushBack(Deque* d)
{
	unsigned char *items;
	void *item;

	items = Deque_Extend(d);
	item = items + d->back * d->itemSize;
	d->len++;
	d->back = (d->back + 1) % d->cap;
	return item;
}

static void *
Deque_Shrink(Deque* d)
{
	size_t newCap;
	unsigned char *newRing;
	unsigned char *oldRing;

	if (d->len >= d->cap / 4)
		return d->items;

	newCap = d->cap / 2;
	if (newCap < DEQUE_INITIAL_CAPACITY)
		newCap = DEQUE_INITIAL_CAPACITY;
	if (d->cap <= newCap)
		return d->items;

	newRing = bmake_malloc(newCap * d->itemSize);
	oldRing = d->items;
	if (d->front <= d->back) {
		/* Copy [front, back) */
		memcpy(newRing,
		    oldRing + d->front * d->itemSize,
		    (d->back - d->front) * d->itemSize);
	}
	else {
		/* Copy [front, cap) */
		memcpy(newRing,
		    oldRing + d->front * d->itemSize,
		    (d->cap - d->front) * d->itemSize);
		/* Copy [0, back) */
		memcpy(newRing + (d->cap - d->front) * d->itemSize,
		    oldRing,
		    d->back * d->itemSize);
	}

	free(oldRing);
	d->cap = newCap;
	d->front = 0;
	d->back = d->len;
	d->items = newRing;
	return d->items;
}

/*
 * Remove an item from the front of the deque and return a pointer to that
 * space. The returned data is valid until the next modifying operation.
 */
void *
Deque_PopFront(Deque* d)
{
	unsigned char *items;
	void *item;

	assert(d->len > 0);

	items = Deque_Shrink(d);
	item = items + d->front * d->itemSize;
	d->len--;
	d->front = (d->front + 1) % d->cap;
	return item;
}

/*
 * Remove an item from the back of the deque and return a pointer to that
 * space. The returned data is valid until the next modifying operation.
 */
void *
Deque_PopBack(Deque* d)
{
	unsigned char *items;

	assert(d->len > 0);

	items = Deque_Shrink(d);
	d->len--;
	d->back = d->back > 1 ? d->back - 1 : d->cap - 1;
	return items + d->back * d->itemSize;
}

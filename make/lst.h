/*	$NetBSD: lst.h,v 1.105 2024/04/27 17:33:46 rillig Exp $	*/

/*
 * Copyright (c) 1988, 1989, 1990 The Regents of the University of California.
 * All rights reserved.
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
 *
 *	from: @(#)lst.h	8.1 (Berkeley) 6/6/93
 */

/*
 * Copyright (c) 1988, 1989 by Adam de Boor
 * Copyright (c) 1989 by Berkeley Softworks
 * All rights reserved.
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
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgement:
 *	This product includes software developed by the University of
 *	California, Berkeley and its contributors.
 * 4. Neither the name of the University nor the names of its contributors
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
 *
 *	from: @(#)lst.h	8.1 (Berkeley) 6/6/93
 */

/* Doubly-linked lists of arbitrary pointers. */

#ifndef MAKE_LST_H
#define MAKE_LST_H

#include <assert.h>
#include <sys/param.h>
#include <stdint.h>
#include <stdlib.h>

/* A doubly-linked list of pointers. */
typedef struct List List;
/* A single node in the doubly-linked list. */
typedef struct ListNode ListNode;

struct ListNode {
	ListNode *prev;		/* previous node in list, or NULL */
	ListNode *next;		/* next node in list, or NULL */
	void *datum;		/* datum associated with this element */
};

struct List {
	ListNode *first;
	ListNode *last;
};

/* Free the list nodes. */
void Lst_Done(List *);
/* Free the list nodes, as well as each node's datum. */
void Lst_DoneFree(List *);

#define LST_INIT { NULL, NULL }

/* Initialize a list, without memory allocation. */
MAKE_INLINE void
Lst_Init(List *list)
{
	list->first = NULL;
	list->last = NULL;
}

/* Get information about a list */

MAKE_INLINE bool MAKE_ATTR_USE
Lst_IsEmpty(List *list)
{
	return list->first == NULL;
}

/* Find the first node that contains the given datum, or NULL. */
ListNode *Lst_FindDatum(List *, const void *) MAKE_ATTR_USE;

/* Modify a list */

/* Insert a datum before the given node. */
void Lst_InsertBefore(List *, ListNode *, void *);
/* Add a datum at the head of the list. */
void Lst_Prepend(List *, void *);
/* Add a datum at the tail of the list. */
void Lst_Append(List *, void *);
/* Remove the node from the list. */
void Lst_Remove(List *, ListNode *);
void Lst_PrependAll(List *, List *);
void Lst_AppendAll(List *, List *);
void Lst_MoveAll(List *, List *);

/* Node-specific functions */

/* Replace the value of the node. */
void LstNode_Set(ListNode *, void *);
/* Set the value of the node to NULL. Having NULL in a list is unusual. */
void LstNode_SetNull(ListNode *);

/* Using the list as a queue */

/* Add a datum at the tail of the queue. */
MAKE_INLINE void
Lst_Enqueue(List *list, void *datum)
{
	Lst_Append(list, datum);
}

/* Remove the head node of the queue and return its datum. */
void *Lst_Dequeue(List *) MAKE_ATTR_USE;

/*
 * A vector is an ordered collection of items, allowing for fast indexed
 * access.
 */
typedef struct Vector {
	void *items;		/* memory holding the items */
	size_t itemSize;	/* size of a single item */
	size_t len;		/* number of actually usable elements */
	size_t cap;		/* capacity */
} Vector;

void Vector_Init(Vector *, size_t);

/*
 * Return the pointer to the given item in the vector.
 * The returned data is valid until the next modifying operation.
 */
MAKE_INLINE void * MAKE_ATTR_USE
Vector_Get(Vector *v, size_t i)
{
	unsigned char *items = v->items;
	return items + i * v->itemSize;
}

void *Vector_Push(Vector *);
void *Vector_Pop(Vector *);

MAKE_INLINE void
Vector_Done(Vector *v)
{
	free(v->items);
}

/*
 * Similar to vector but also supports inserting and removing elements at
 * front.
 */
typedef struct Deque {
	size_t itemSize;	/* size of a single item */
	size_t cap;		/* capacity */
	size_t len;		/* number of actually usable elements */
	size_t front;		/* index of the front */
	size_t back;		/* index of the back */
	void *items;		/* memory holding the items */
} Deque;

void Deque_Init(Deque *, size_t);

/*
 * Return the number of items in the deque.
 */
MAKE_INLINE size_t MAKE_ATTR_USE
Deque_Size(Deque *d)
{
	return d->len;
}

/*
 * Return the pointer to the front of the deque.
 * The returned data is valid until the next modifying operation.
 */
MAKE_INLINE void * MAKE_ATTR_USE
Deque_Front(Deque *d)
{
	unsigned char *items = d->items;
	size_t idx = d->front;
	assert(d->len > 0);
	return items + idx * d->itemSize;
}

/*
 * Return the pointer to the back of the deque.
 * The returned data is valid until the next modifying operation.
 */
MAKE_INLINE void * MAKE_ATTR_USE
Deque_Back(Deque *d)
{
	unsigned char *items = d->items;
	size_t idx = d->back > 1 ? d->back - 1 : d->cap - 1;
	assert(d->len > 0);
	return items + idx * d->itemSize;
}

void *Deque_PushFront(Deque *);
void *Deque_PushBack(Deque *);
void *Deque_PopFront(Deque *);
void *Deque_PopBack(Deque *);

MAKE_INLINE void
Deque_Done(Deque *d)
{
	free(d->items);
}

#endif

/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include <stdlib.h>  /* strtod (range() endpoint parsing) */
#include <stdio.h>   /* snprintf (range() float step formatting) */
/*
 * Section:
 *    The array_* builtin function family (everything but the sort family,
 *    which lives in hashmap_sort.c). The core hashmap engine and the
 *    aHashmapFunc[] registration table stay in hashmap.c.
 * Status:
 *    Stable.
 */
/* Relink the last-inserted node into iteration order (array_unshift/array_splice);
 * defined with the splice helpers further down. */
/*
 * bool shuffle(array &$array)
 *  shuffles (randomizes the order of the elements in) an array.
 * Parameters
 *  $array
 *   The input array.
 * Return
 *  TRUE on success or FALSE on failure.
 *
 */
PH7_PRIVATE int ph7_hashmap_shuffle(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap *pMap;
	/* Make sure we are dealing with a valid hashmap */
	if( nArg < 1 || !ph7_value_is_array(apArg[0]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the internal representation of the input hashmap */
	PH7_HashmapCowSeparate(pCtx->pVm, apArg[0]);
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	if( pMap->nEntry > 1 ){
		/* php's Fisher-Yates over the buckets, drawn from the same generator in
		 * the same order, so a seeded shuffle answers php's permutation. */
		if( PH7_HashmapShuffle(pMap) != SXRET_OK ){
			return PH7_VmMemoryError(pCtx->pVm);
		}
	}
	if( pMap->nEntry > 0 ){
		/* php REINDEXES: the values keep their new order under the keys 0..n-1,
		 * and a string key does not survive a shuffle. */
		HashmapSortRehash(pMap);
	}
	/* All done,return TRUE */
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * int count(array $var [, int $mode = COUNT_NORMAL ])
 *   Count all elements in an array, or something in an object.
 * Parameters
 *  $var
 *   The array or the object.
 * $mode
 *  If the optional mode parameter is set to COUNT_RECURSIVE (or 1), count()
 *  will recursively count the array. This is particularly useful for counting
 *  all the elements of a multidimensional array.
 * Return
 *  Returns the number of elements in the array.
 */
PH7_PRIVATE int ph7_hashmap_count(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	int bRecursive = FALSE;
	int bCycleDetected = FALSE;
	sxi64 iCount;
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"count() expects at least 1 argument, 0 given"
			);
	}
	if( nArg > 2 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"count() expects at most 2 arguments, %d given",
			nArg
			);
	}
	/* PHP validates $mode right after parsing, before the type dispatch, so
	 * an invalid mode raises ValueError whether $value is an array or a
	 * Countable object (the mode is then ignored for the Countable path). */
	if( nArg > 1 ){
		sxi32 iMode = PH7_ValueToIntSat(apArg[1]);
		if( iMode != 0 /* COUNT_NORMAL */ && iMode != 1 /* COUNT_RECURSIVE */ ){
			/* php words a diagnostic with the name the call was WRITTEN with, so
			 * `sizeof([1],3)` says "sizeof():". The literal here named count() for
			 * both. */
			return PH7_VmThrowException(pCtx,
				"ValueError",
				"%s(): Argument #2 ($mode) must be either COUNT_NORMAL or COUNT_RECURSIVE",
				ph7_function_name(pCtx)
				);
		}
		bRecursive = iMode == 1;
	}
	if( !ph7_value_is_array(apArg[0]) ){
		/* Countable object: dispatch to ->count() */
		if( apArg[0]->iFlags & MEMOBJ_OBJ ){
			ph7_class_instance *pInst = (ph7_class_instance *)apArg[0]->x.pOther;
			ph7_class *pCountable = pCtx->pVm->pCountableClass;
			if( pCountable && PH7_VmInstanceOf(pInst->pClass,pCountable) ){
				ph7_class_method *pMeth = PH7_ClassExtractMethod(pInst->pClass,
					"count",sizeof("count")-1);
				if( pMeth ){
					ph7_value sResult;
					PH7_MemObjInit(pCtx->pVm,&sResult);
					PH7_VmCallClassMethod(pCtx->pVm,pInst,pMeth,&sResult,0,0);
					ph7_result_int64(pCtx,ph7_value_to_int64(&sResult));
					PH7_MemObjRelease(&sResult);
					return PH7_OK;
				}
			}
		}
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"%s(): Argument #1 ($value) must be of type Countable|array, %s given",
			ph7_function_name(pCtx),VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	/* Count */
	iCount = HashmapCount((ph7_hashmap *)apArg[0]->x.pOther,bRecursive,&bCycleDetected);
	if( bCycleDetected < 0 ){
		return PH7_VmThrowStackSizeError(pCtx->pVm);
	}
	if( bCycleDetected > 0 ){
		/* Named as written, like the refusal above: `sizeof(): Recursion detected`.
		 * php warns at EVERY array it meets again, and stops at the first warning
		 * an error handler turns into a throw. */
		char zMsg[64];
		SyBufferFormat(zMsg,sizeof(zMsg),"%s(): Recursion detected",ph7_function_name(pCtx));
		for( ; bCycleDetected > 0 ; bCycleDetected-- ){
			sxi32 rc = PH7_VmThrowError(pCtx->pVm,0,PH7_CTX_WARNING,zMsg);
			if( !PH7_CALLBACK_UNWOUND(rc) && PH7_CALLBACK_UNWOUND(pCtx->pVm->nBoundaryRc) ){
				rc = pCtx->pVm->nBoundaryRc;   /* a handler's throw is parked */
			}
			if( PH7_CALLBACK_UNWOUND(rc) ){
				return rc;
			}
		}
	}
	ph7_result_int64(pCtx,iCount);
	return PH7_OK;
}
/*
 * bool array_key_exists(value $key,array $search)
 * bool key_exists(value $key,array $search)
 *  Checks if the given key or index exists in the array.
 * Parameters
 * $key
 *   Value to check. Follows php's ARRAY-OFFSET rules, not a `string|int` ZPP row
 *   (PH7_VmArrayKeyArg): the key this builtin looks up is the key `$search[$key]`
 *   would look up, down to the diagnostics.
 * $search
 *  An array with keys to check.
 * Return
 *  TRUE on success or FALSE on failure.
 */
PH7_PRIVATE int ph7_hashmap_key_exists(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	const char *zName = ph7_function_name(pCtx);
	/* php words the illegal-key rejection differently in the ALIAS than in
	 * array_key_exists() itself; the two names share this routine, so match the
	 * whole name rather than a leading byte. */
	int bAlias = zName && SyStrlen(zName) == sizeof("key_exists")-1
		&& SyMemcmp(zName,"key_exists",sizeof("key_exists")-1) == 0;
	ph7_value sKey;
	sxi32 rc;
	if( nArg != 2 ){
		/* PHP requires exactly two arguments */
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"%s() expects exactly 2 arguments, %d given",
			zName,nArg
			);
	}
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[1]) ){
		/* Type mismatch -> TypeError */
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"%s(): Argument #2 ($array) must be of type array, %s given",
			zName,VmValueGivenName(apArg[1],zGiven,sizeof(zGiven))
			);
	}
	/* Normalize the key on a PRIVATE copy — a resource key is rewritten to its id
	 * and the caller's own variable must not change. */
	PH7_MemObjInit(pCtx->pVm,&sKey);
	PH7_MemObjStore(apArg[0],&sKey);
	rc = PH7_VmArrayKeyArg(pCtx,&sKey,
		(bAlias || (pCtx->iFlags & PH7_CTX_CALL_FOLDED) == 0) ? PH7_ARRAYKEY_ZPP : PH7_ARRAYKEY_AKE);
	if( rc != SXRET_OK ){
		PH7_MemObjRelease(&sKey);
		return rc;
	}
	/* Perform the lookup */
	rc = PH7_HashmapLookup((ph7_hashmap *)apArg[1]->x.pOther,&sKey,0);
	PH7_MemObjRelease(&sKey);
	/* lookup result */
	ph7_result_bool(pCtx,rc == SXRET_OK ? 1 : 0);
	return PH7_OK;
}
/*
 * value array_pop(array $array)
 *   POP the last inserted element from the array.
 * Parameter
 *  The array to get the value from.
 * Return
 *  Poped value or NULL on failure.
 */
PH7_PRIVATE int ph7_hashmap_pop(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap *pMap;
	/* PHP requires exactly one argument and it must be passed by reference */
	if( nArg != 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_pop() expects exactly 1 argument, %d given",
			nArg
			);
	}
	/* php refuses a non-variable at the CALL, not here: the refusal is the call
	 * site's to raise (PH7_VmScreenByRefArgShapes), because only the compiler can
	 * tell a literal — which php refuses — from the result of a CALL, which php
	 * accepts with a notice and operates on. Testing `nIdx == SXU32_HIGH` here
	 * conflated the two, and it also fired for the copy call_user_func() is
	 * supposed to hand a by-ref parameter. */
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_pop(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	PH7_HashmapCowSeparate(pCtx->pVm, apArg[0]);
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	if( pMap->nEntry < 1 ){
		/* Nothing to pop,return NULL */
		ph7_result_null(pCtx);
	}else{
		ph7_hashmap_node *pLast = pMap->pLast;
		ph7_value *pObj;
		/* php's array_pop GIVES THE INDEX BACK: when the popped element carries the
		 * highest auto-assigned int key, nNextFreeElement steps down with it, so the
		 * next `$a[] =` reuses the slot just vacated. Without it a push/pop stack --
		 * `$stack[] = $n` on the way in, `array_pop($stack)` on the way out -- grows a
		 * hole on every cycle: after one pop, `$stack[count($stack)-1]` reads a key
		 * that is not there any more (nikic/php-parser's ParentConnectingVisitor is
		 * exactly that stack, and every traversal warned). Only the top index is
		 * given back, and only when it IS the top: `unset($a[2])` leaves the counter
		 * alone in php too. */
		pObj = HashmapExtractNodeValue(pLast);
		if( pObj ){
			/* Node value */
			ph7_result_value(pCtx,pObj);
			if( pLast->iType == HASHMAP_INT_NODE
			 && pLast->xKey.iKey == pMap->iNextIdx - 1 ){
				pMap->iNextIdx--;
			}
			/* Unlink the node */
			PH7_HashmapUnlinkNode(pLast,TRUE);
		}else{
			ph7_result_null(pCtx);
		}
		/* Reset the cursor */
		pMap->pCur = pMap->pFirst;
	}
	return PH7_OK;
}
/*
 * int array_push($array,$var,...)
 *   Push one or more elements onto the end of array. (Stack insertion)
 * Parameters
 *  array
 *    The input array.
 *  var
 *   On or more value to push.
 * Return
 *  New array count (including old items).
 */
PH7_PRIVATE int ph7_hashmap_push(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap *pMap;
	sxi32 rc;
	int i;
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_push() expects at least 1 argument, %d given",
			nArg
			);
	}
	/* No by-reference refusal here: it belongs to the CALL (see ph7_hashmap_pop). */
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_push(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	/* Point to the internal representation of the input hashmap */
	PH7_HashmapCowSeparate(pCtx->pVm, apArg[0]);
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Start pushing given values */
	for( i = 1 ; i < nArg ; ++i ){
		rc = PH7_HashmapInsert(pMap,0,apArg[i]);
		if( rc != SXRET_OK ){
			if( rc == PH7_EXCEPTION || rc == PH7_ABORT ){
				/* Saturated-append Error (php: array_push throws, no result) */
				return rc;
			}
			break;
		}
	}
	/* Return the new count */
	ph7_result_int64(pCtx,(sxi64)pMap->nEntry);
	return PH7_OK;
}
/*
 * value array_shift(array $array)
 *   Shift an element off the beginning of array.
 * Parameter
 *  The array to get the value from.
 * Return
 *  Shifted value or NULL on failure.
 */
PH7_PRIVATE int ph7_hashmap_shift(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap *pMap;
	/* PHP requires exactly one argument and it must be passed by reference */
	if( nArg != 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_shift() expects exactly 1 argument, %d given",
			nArg
			);
	}
	/* No by-reference refusal here: it belongs to the CALL (see ph7_hashmap_pop). */
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_shift(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	/* Point to the internal representation of the hashmap */
	PH7_HashmapCowSeparate(pCtx->pVm, apArg[0]);
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	if( pMap->nEntry < 1 ){
		/* Empty hashmap,return NULL */
		ph7_result_null(pCtx);
	}else{
		ph7_hashmap_node *pEntry = pMap->pFirst;
		ph7_value *pObj;
		sxu32 n;
		pObj = HashmapExtractNodeValue(pEntry);
		if( pObj ){
			/* Node value */
			ph7_result_value(pCtx,pObj);
			/* Unlink the first node */
			PH7_HashmapUnlinkNode(pEntry,TRUE);
		}else{
			ph7_result_null(pCtx);
		}
		/* Rehash all int keys */
		n = pMap->nEntry;
		pEntry = pMap->pFirst;
		pMap->iNextIdx = 0;
	pMap->bIntKeySeen = 0; /* Reset the automatic index */
		for(;;){
			if( n < 1 ){
				break;
			}
			if( pEntry->iType == HASHMAP_INT_NODE ){
				HashmapRehashIntNode(pEntry);
			}
			/* Point to the next entry */
			pEntry = pEntry->pPrev; /* Reverse link */
			n--;
		}
		/* Reset the cursor */
		pMap->pCur = pMap->pFirst;
	}
	return PH7_OK;
}
/*
 * int array_unshift(array &$array,mixed ...$values)
 *  Prepend one or more elements to the beginning of an array.
 * Parameters
 *  $array
 *   The input array, modified in place.
 *  $values
 *   The values to prepend, in the order they are written.
 * Return
 *  The new number of elements.
 * Note
 *  php renumbers every INTEGER key afterwards (string keys keep theirs), on
 *  every call -- including one that prepends nothing.
 */
PH7_PRIVATE int ph7_hashmap_unshift(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap_node *pEntry;
	ph7_hashmap *pMap;
	sxu32 n;
	int i;
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_unshift() expects at least 1 argument, %d given",
			nArg
			);
	}
	/* No by-reference refusal here: it belongs to the CALL (see ph7_hashmap_pop). */
	if( !ph7_value_is_array(apArg[0]) ){
		char zBuf[64];
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_unshift(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zBuf,sizeof(zBuf))
			);
	}
	PH7_HashmapCowSeparate(pCtx->pVm, apArg[0]);
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Prepend by inserting at the END and relinking to the front, LAST value
	 * first so the arguments end up in the order they were written. */
	for( i = nArg - 1 ; i >= 1 ; --i ){
		if( HashmapInsert(pMap,0,apArg[i]) != SXRET_OK ){
			return PH7_ContextMemoryError(pCtx);
		}
		PH7_HashmapMoveLastAfter(pMap,0 /* the very beginning */);
	}
	/* Renumber the integer keys in iteration order; a string key keeps its own. */
	pMap->iNextIdx = 0;
	pMap->bIntKeySeen = 0;
	pEntry = pMap->pFirst;
	for( n = pMap->nEntry ; n > 0 ; --n ){
		if( pEntry->iType == HASHMAP_INT_NODE ){
			HashmapRehashIntNode(pEntry);
		}
		pEntry = pEntry->pPrev; /* Reverse link */
	}
	pMap->pCur = pMap->pFirst;
	ph7_result_int64(pCtx,(sxi64)pMap->nEntry);
	return PH7_OK;
}
/*
 * One level of array_merge_recursive()'s walk. php marks the destination
 * hashtable it is about to descend into (GC_TRY_PROTECT_RECURSION) so a
 * container that is its own ancestor stops rather than recursing forever; PHL
 * carries the same set on the C stack instead of a mark bit, so nothing is left
 * dirty if a throw unwinds. The pointer recorded is the destination's table
 * BEFORE it is separated for writing — which is the table shared with the
 * source, and the one php's own mark lands on.
 */
typedef struct merge_rec_frame merge_rec_frame;
struct merge_rec_frame {
	const void *pWalked;
	const merge_rec_frame *pParent;
};
/*
 * php has no fixed nesting limit here -- it recurses until its stack guard
 * fires, with the catchable "Maximum call stack size of N bytes" Error. PHL
 * walks the same tree on the same C stack and asks the same question of it
 * (PH7_VmCStackExhausted), so a 30000-deep tree php merges is merged here too.
 */
static int MergeRecIsAncestor(const merge_rec_frame *pFrame,const void *pWalked)
{
	while( pFrame ){
		if( pFrame->pWalked == pWalked ){
			return 1;
		}
		pFrame = pFrame->pParent;
	}
	return 0;
}
static sxi32 MergeRecWalk(ph7_context *pCtx,ph7_hashmap *pDest,ph7_hashmap *pSrc,
	int nDepth,const merge_rec_frame *pParent);
/*
 * Merge one SOURCE value into the destination slot a string key already holds.
 * php's rule: the destination becomes an ARRAY (a null one becomes `[null]`),
 * an OBJECT source is read as its property array, and then either the two
 * arrays merge or the scalar source is appended.
 */
static sxi32 MergeRecValue(ph7_context *pCtx,ph7_value *pDestVal,ph7_value *pSrcVal,
	int nDepth,const merge_rec_frame *pParent)
{
	merge_rec_frame sFrame;
	const void *pWalked;
	ph7_hashmap *pDestMap;
	ph7_value sSrc;
	sxi32 rc;
	int bNull = ph7_value_is_null(pDestVal);
	/* The table the destination and the source still share, before the write
	 * separates them: php protects exactly this one. */
	pWalked = (pDestVal->iFlags & MEMOBJ_HASHMAP) ? pDestVal->x.pOther : 0;
	if( pWalked && MergeRecIsAncestor(pParent,pWalked) ){
		return PH7_VmThrowException(pCtx,"Error","Recursion detected");
	}
	if( PH7_VmCStackExhausted(pCtx->pVm,PH7_WALK_STACK_SLACK) ){
		return PH7_VmThrowStackSizeError(pCtx->pVm);
	}
	/* Snapshot the SOURCE first. A referenced element (`$a['k']['self'] = &$a`)
	 * reaches this function as ONE slot playing both parts, so converting or
	 * separating the destination would change the source under the walk -- and
	 * the two would then look like the same array, which reads as "nothing to
	 * merge" instead of as the cycle it is.
	 * An OBJECT source merges as its property array, and it is this copy that is
	 * converted: the caller's object is untouched. */
	PH7_MemObjInit(pCtx->pVm,&sSrc);
	PH7_MemObjStore(pSrcVal,&sSrc);
	if( ph7_value_is_object(&sSrc) ){
		PH7_MemObjToHashmap(&sSrc);
	}
	if( PH7_MemObjToHashmap(pDestVal) != SXRET_OK ){
		PH7_MemObjRelease(&sSrc);
		return PH7_ContextMemoryError(pCtx);
	}
	/* The destination array may still be shared with the source (values are
	 * stored by reference count); separate it before writing through it. */
	pDestMap = PH7_HashmapCowSeparate(pCtx->pVm,pDestVal);
	if( bNull ){
		/* php: convert_to_array() of a null gives the EMPTY array, and the merge
		 * then puts an explicit null in it — so ['k' => null] merged with
		 * ['k' => 2] is [null, 2], not [2]. */
		ph7_value sNull;
		PH7_MemObjInit(pCtx->pVm,&sNull);
		PH7_HashmapInsert(pDestMap,0,&sNull);
		PH7_MemObjRelease(&sNull);
	}
	if( ph7_value_is_array(&sSrc) ){
		sFrame.pWalked = pWalked;
		sFrame.pParent = pParent;
		rc = MergeRecWalk(pCtx,pDestMap,(ph7_hashmap *)sSrc.x.pOther,nDepth + 1,
			pWalked ? &sFrame : pParent);
	}else{
		rc = PH7_HashmapInsert(pDestMap,0 /* automatic index */,&sSrc);
		if( rc != SXRET_OK && rc != PH7_EXCEPTION && rc != PH7_ABORT ){
			/* (a full index is php's own Error, already thrown: it comes back as is) */
			rc = PH7_ContextMemoryError(pCtx);
		}
	}
	PH7_MemObjRelease(&sSrc);
	return rc;
}
/* php_array_merge_recursive(): every INTEGER key appends, every STRING key
 * either lands in a free slot or merges with what is already there. */
static sxi32 MergeRecWalk(ph7_context *pCtx,ph7_hashmap *pDest,ph7_hashmap *pSrc,
	int nDepth,const merge_rec_frame *pParent)
{
	ph7_hashmap_node *pEntry;
	sxu32 n;
	if( pSrc == pDest ){
		/* Merging a map into itself would walk the nodes it is appending. php
		 * cannot reach this (its source is a separate copy by then); PHL shares
		 * maps by reference count, so guard it the way HashmapMerge does. */
		return SXRET_OK;
	}
	pEntry = pSrc->pFirst;
	for( n = pSrc->nEntry ; n > 0 ; --n, pEntry = pEntry->pPrev /* Reverse link */ ){
		ph7_hashmap_node *pDup = 0;
		ph7_value *pVal;
		sxi32 rc;
		if( pEntry->iType == HASHMAP_BLOB_NODE
		 && HashmapLookupBlobKey(pDest,SyBlobData(&pEntry->xKey.sKey),
			SyBlobLength(&pEntry->xKey.sKey),&pDup) == SXRET_OK && pDup ){
			/* Separate FIRST. This was because separating grew (and moved) the
			 * pool both value pointers live in; P1's fixed segments retired that,
			 * but the order still matters -- HashmapNodeUnbind is what gives
			 * the destination node a value of its own to be read. */
			ph7_value *pDestVal = HashmapNodeUnbind(pCtx->pVm,pDup);
			pVal = HashmapExtractNodeValue(pEntry);
			if( pDestVal == 0 || pVal == 0 ){
				continue;
			}
			rc = MergeRecValue(pCtx,pDestVal,pVal,nDepth,pParent);
		}else{
			pVal = HashmapExtractNodeValue(pEntry);
			if( pVal == 0 ){
				continue;
			}
			/* A free string key keeps its key; an integer key appends. Going
			 * through HashmapInsertNode is what carries a REFERENCED element
			 * across as a reference, the way php's zval copy does. */
			rc = HashmapInsertNode(pDest,pEntry,pEntry->iType == HASHMAP_BLOB_NODE);
		}
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	return SXRET_OK;
}
/*
 * array array_merge_recursive(array ...$arrays)
 *  Merge arrays, descending into the values two arrays share a STRING key for
 *  rather than overwriting them.
 * Return
 *  The merged array. Integer keys are renumbered; a string key present in more
 *  than one argument collects every value under it.
 */
PH7_PRIVATE int ph7_hashmap_merge_recursive(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pArray;
	ph7_hashmap *pDest;
	int i;
	/* php screens EVERY argument before it merges anything. */
	for( i = 0 ; i < nArg ; ++i ){
		if( !ph7_value_is_array(apArg[i]) ){
			char zBuf[64];
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_merge_recursive(): Argument #%d must be of type array, %s given",
				i + 1,
				VmValueGivenName(apArg[i],zBuf,sizeof(zBuf))
				);
		}
	}
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	pDest = (ph7_hashmap *)pArray->x.pOther;
	if( nArg > 0 ){
		/* The first array is COPIED (php never merges it into itself), then each
		 * of the others is merged in. */
		sxi32 rc = HashmapMerge((ph7_hashmap *)apArg[0]->x.pOther,pDest);
		for( i = 1 ; rc == SXRET_OK && i < nArg ; ++i ){
			rc = MergeRecWalk(pCtx,pDest,(ph7_hashmap *)apArg[i]->x.pOther,0,0);
		}
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * Extract the node cursor value.
 */
static sxi32 HashmapCurrentValue(ph7_context *pCtx,ph7_hashmap *pMap,int iDirection)
{
	ph7_hashmap_node *pCur = pMap->pCur;
	ph7_value *pVal;
	if( pCur == 0 ){
		/* Cursor does not point to anything,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( iDirection != 0 ){
		if( iDirection > 0 ){
			/* Point to the next entry */
			pMap->pCur = pCur->pPrev; /* Reverse link */
			pCur = pMap->pCur;
		}else{
			/* Point to the previous entry */
			pMap->pCur = pCur->pNext; /* Reverse link */
			pCur = pMap->pCur;
		}
		if( pCur == 0 ){
			/* End of input reached,return FALSE (bCurOff: an append lands here) */
			pMap->bCurOff = 1;
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	/* Point to the desired element */
	pVal = HashmapExtractNodeValue(pCur);
	if( pVal ){
		ph7_result_value(pCtx,pVal);
	}else{
		ph7_result_bool(pCtx,0);
	}
	return PH7_OK;
}
/*
 * value current(array $array)
 *  Return the current element in an array.
 * Parameter
 *  $input: The input array.
 * Return
 *  The current() function simply returns the value of the array element that's currently
 *  being pointed to by the internal pointer. It does not move the pointer in any way.
 *  If the internal pointer points beyond the end of the elements list or the array
 *  is empty, current() returns FALSE.
 */
PH7_PRIVATE int ph7_hashmap_current(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[0]) ){
		/* Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	HashmapCurrentValue(&(*pCtx),(ph7_hashmap *)apArg[0]->x.pOther,0);
	return PH7_OK;
}
/*
 * value next(array $input)
 *  Advance the internal array pointer of an array.
 * Parameter
 *  $input: The input array.
 * Return
 *  next() behaves like current(), with one difference. It advances the internal array
 *  pointer one place forward before returning the element value. That means it returns
 *  the next array value and advances the internal array pointer by one.
 */
PH7_PRIVATE int ph7_hashmap_next(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[0]) ){
		/* Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* The pointer belongs to THIS array: a copy that still shares the storage is
	 * separated first, as any write separates it (php's by-reference argument). */
	HashmapCurrentValue(&(*pCtx),PH7_HashmapCowSeparate(pCtx->pVm,apArg[0]),1);
	return PH7_OK;
}
/*
 * value prev(array $input)
 *  Rewind the internal array pointer.
 * Parameter
 *  $input: The input array.
 * Return
 *  Returns the array value in the previous place that's pointed
 *  to by the internal array pointer, or FALSE if there are no more
 *  elements.
 */
PH7_PRIVATE int ph7_hashmap_prev(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[0]) ){
		/* Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	HashmapCurrentValue(&(*pCtx),PH7_HashmapCowSeparate(pCtx->pVm,apArg[0]),-1);
	return PH7_OK;
}
/*
 * value end(array $input)
 *  Set the internal pointer of an array to its last element.
 * Parameter
 *  $input: The input array.
 * Return
 *  Returns the value of the last element or FALSE for empty array.
 */
PH7_PRIVATE int ph7_hashmap_end(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap *pMap;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[0]) ){
		/* Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the internal representation of the input hashmap (separated: see next()) */
	pMap = PH7_HashmapCowSeparate(pCtx->pVm,apArg[0]);
	/* Point to the last node */
	pMap->pCur = pMap->pLast;
	pMap->bCurOff = 0;
	/* Return the last node value */
	HashmapCurrentValue(&(*pCtx),pMap,0);
	return PH7_OK;
}
/*
 * value reset(array $array )
 *  Set the internal pointer of an array to its first element.
 * Parameter
 *  $input: The input array.
 * Return
 *  Returns the value of the first array element,or FALSE if the array is empty.
 */
PH7_PRIVATE int ph7_hashmap_reset(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap *pMap;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[0]) ){
		/* Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the internal representation of the input hashmap (separated: see next()) */
	pMap = PH7_HashmapCowSeparate(pCtx->pVm,apArg[0]);
	/* Point to the first node */
	pMap->pCur = pMap->pFirst;
	pMap->bCurOff = 0;
	/* Return the last node value if available */
	HashmapCurrentValue(&(*pCtx),pMap,0);
	return PH7_OK;
}
/*
 * Emit a node's key (integer or blob) as the call result — shared by key(),
 * array_key_first() and array_key_last().
 */
static void HashmapResultNodeKey(ph7_context *pCtx,ph7_hashmap_node *pNode)
{
	if( pNode->iType == HASHMAP_INT_NODE ){
		/* Key is integer */
		ph7_result_int64(pCtx,pNode->xKey.iKey);
	}else{
		/* Key is blob */
		ph7_result_string(pCtx,
			(const char *)SyBlobData(&pNode->xKey.sKey),(int)SyBlobLength(&pNode->xKey.sKey));
	}
}
/*
 * value key(array $array)
 *   Fetch a key from an array
 * Parameter
 *  $input
 *   The input array.
 * Return
 *  The key() function simply returns the key of the array element that's currently
 *  being pointed to by the internal pointer. It does not move the pointer in any way.
 *  If the internal pointer points beyond the end of the elements list or the array
 *  is empty, key() returns NULL.
 */
PH7_PRIVATE int ph7_hashmap_simple_key(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap_node *pCur;
	ph7_hashmap *pMap;
	if( nArg < 1 ){
		/* Missing arguments,return NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[0]) ){
		/* Invalid argument,return NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	pCur = pMap->pCur;
	if( pCur == 0 ){
		/* Cursor does not point to anything,return NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	HashmapResultNodeKey(pCtx,pCur);
	return PH7_OK;
}
/*
 * array each(array $input)
 *  Return the current key and value pair from an array and advance the array cursor.
 * Parameter
 *  $input
 *    The input array.
 * Return
 *  Returns the current key and value pair from the array array. This pair is returned
 *  in a four-element array, with the keys 0, 1, key, and value. Elements 0 and key
 *  contain the key name of the array element, and 1 and value contain the data.
 *  If the internal pointer for the array points past the end of the array contents
 *  each() returns FALSE.
 */
PH7_PRIVATE int ph7_hashmap_each(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap_node *pCur;
	ph7_hashmap *pMap;
	ph7_value *pArray;
	ph7_value *pVal;
	ph7_value sKey;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[0]) ){
		/* Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the internal representation that describe the input hashmap */
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	if( pMap->pCur == 0 ){
		/* Cursor does not point to anything,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pCur = pMap->pCur;
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pVal = HashmapExtractNodeValue(pCur);
	/* Insert the current value */
	ph7_array_add_intkey_elem(pArray,1,pVal);
	ph7_array_add_strkey_elem(pArray,"value",pVal);
	/* Make the key */
	if( pCur->iType == HASHMAP_INT_NODE ){
		PH7_MemObjInitFromInt(pMap->pVm,&sKey,pCur->xKey.iKey);
	}else{
		PH7_MemObjInitFromString(pMap->pVm,&sKey,0);
		PH7_MemObjStringAppend(&sKey,(const char *)SyBlobData(&pCur->xKey.sKey),SyBlobLength(&pCur->xKey.sKey));
	}
	/* Insert the current key */
	ph7_array_add_intkey_elem(pArray,0,&sKey);
	ph7_array_add_strkey_elem(pArray,"key",&sKey);
	PH7_MemObjRelease(&sKey);
	/* Advance the cursor */
	pMap->pCur = pCur->pPrev; /* Reverse link */
	/* Return the current entry */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * range() — a faithful port of php 8.5's ext/standard/array.c implementation
 * (php_range_process_input + PHP_FUNCTION(range)), so the value semantics,
 * diagnostics, and their ordering are byte-exact: decreasing ranges, float
 * ranges, character ranges, the step/endpoint ValueErrors, the ZPP TypeErrors
 * and null deprecations, and the string-endpoint warnings.
 */
#define PH7_RANGE_HT_MAX_SIZE 1073741824 /* php's HT_MAX_SIZE (2^30 entries) */
/*
 * Endpoint classification, mirroring php_range_process_input's return
 * contract. php returns zval type tags whose ORDER encodes the logic
 * (IS_LONG < IS_DOUBLE < IS_STRING < IS_ARRAY); the >=/< comparisons in
 * ph7_hashmap_range depend on the same ordering here.
 *   RANGE_IN_LONG/DOUBLE : only interpretable as int / float
 *   RANGE_IN_STRING      : only interpretable as a (char-range) string
 *   RANGE_IN_DIGIT       : single-byte numeric string — valid as both a char
 *                          and a number (php returns IS_ARRAY for this)
 * The RANGE_IN_* codes and RangeStrToNumber are declared in ph7int.h so the
 * stage-2 ZPP domain-error sweep can reuse the classifier.
 */
/* IEEE special-value tests: the engine-wide bit-pattern macros from
 * sxtypes.h (via ph7int.h) — same ones the printf/serialize paths use. */
/*
 * The type name php's ZPP prints after "must be of type ..., X given":
 * the concrete class name for objects, the usual type name otherwise.
 */
static const char * RangeArgTypeName(ph7_value *pVal,char *zBuf,sxu32 nBufLen)
{
	if( pVal->iFlags & MEMOBJ_OBJ ){
		ph7_class_instance *pThis = (ph7_class_instance *)pVal->x.pOther;
		sxu32 n = SXMIN(pThis->pClass->sName.nByte,nBufLen - 1);
		SyMemcpy((const void *)pThis->pClass->sName.zString,zBuf,n);
		zBuf[n] = 0;
		return zBuf;
	}
	return ph7_type_name(pVal);
}
/*
 * Classify a string with php's is_numeric_string() grammar:
 *   [ws] [sign] ( D+ [ . D* ] | . D+ ) [ (e|E) [sign] D+ ] [ws]
 * — the whole string must be consumed; hex/binary/"INF"/"NAN" are NOT
 * numeric. Returns RANGE_IN_LONG with *pLong set, RANGE_IN_DOUBLE with
 * *pDouble set (a fractional/exponent form, or an integer too wide for an
 * sxi64 — php reclassifies those as float), or RANGE_IN_ERROR when the
 * string is not numeric. The float value comes from libc strtod, like
 * php's zend_strtod (byte-exact-floats rule). zIn must be NUL-terminated
 * at zIn[nLen] — ph7_value_to_string guarantees this (SyBlobNullAppend) —
 * so strtod can parse it in place once the grammar has validated it.
 */
PH7_PRIVATE sxu8 RangeStrToNumber(const char *zIn,sxu32 nLen,sxi64 *pLong,double *pDouble)
{
	const char *z = zIn,*zEnd = &zIn[nLen];
	sxu64 uVal = 0;
	int bNeg = 0,bDigit = 0,bReal = 0,bOverflow = 0;
	while( z < zEnd && (unsigned char)z[0] < 0xc0 && SyisSpace(z[0]) ){ z++; }
	if( z < zEnd && (z[0] == '+' || z[0] == '-') ){
		bNeg = (z[0] == '-');
		z++;
	}
	while( z < zEnd && (unsigned char)z[0] < 0xc0 && SyisDigit(z[0]) ){
		int d = z[0] - '0';
		/* Track overflow past 2^63, the widest magnitude an sxi64 can carry
		 * (as LONG_MIN); overflowing integers become floats like in php. */
		if( uVal > 922337203685477580ULL || (uVal == 922337203685477580ULL && d > 8) ){
			bOverflow = 1;
		}else{
			uVal = uVal * 10 + (sxu64)d;
		}
		bDigit = 1;
		z++;
	}
	if( z < zEnd && z[0] == '.' ){
		bReal = 1;
		z++;
		while( z < zEnd && (unsigned char)z[0] < 0xc0 && SyisDigit(z[0]) ){
			bDigit = 1;
			z++;
		}
	}
	/* At least one mantissa digit required (rejects "", ".", "+", "e5"). */
	if( !bDigit ){
		return RANGE_IN_ERROR;
	}
	/* Optional exponent — needs at least one digit (rejects "1e", "1e+"). */
	if( z < zEnd && (z[0] == 'e' || z[0] == 'E') ){
		z++;
		if( z < zEnd && (z[0] == '+' || z[0] == '-') ){ z++; }
		if( z >= zEnd || (unsigned char)z[0] >= 0xc0 || !SyisDigit(z[0]) ){
			return RANGE_IN_ERROR;
		}
		bReal = 1;
		while( z < zEnd && (unsigned char)z[0] < 0xc0 && SyisDigit(z[0]) ){ z++; }
	}
	/* Trailing whitespace allowed; anything else means not numeric. */
	while( z < zEnd && (unsigned char)z[0] < 0xc0 && SyisSpace(z[0]) ){ z++; }
	if( z != zEnd ){
		return RANGE_IN_ERROR;
	}
	if( bOverflow || (!bNeg && uVal > (sxu64)LARGEST_INT64)
	 || (bNeg && uVal > (sxu64)LARGEST_INT64 + 1) ){
		bReal = 1;
	}
	if( bReal ){
		*pDouble = strtod(zIn,0);
		return RANGE_IN_DOUBLE;
	}
	/* Negate in unsigned space so 2^63 lands on LONG_MIN without overflow. */
	*pLong = bNeg ? (sxi64)((sxu64)0 - uVal) : (sxi64)uVal;
	return RANGE_IN_LONG;
}
/*
 * ZPP emulation for $start/$end (php's Z_PARAM_NUMBER_OR_STR, weak mode):
 * reject array/object/resource with php's TypeError, deprecate null (the
 * value then reads as int 0 — *pbNullCoerced). php runs this for all
 * arguments BEFORE any value/domain check, hence the split from
 * RangeProcessInput below. Returns FALSE after throwing (*pRc set).
 */
static int RangeEndpointZpp(ph7_context *pCtx,ph7_value *pIn,int iArg,const char *zName,int *pbNullCoerced,sxi32 *pRc)
{
	SXUNUSED(pbNullCoerced); /* php coerces null to 0 with a deprecation; PHL rejects it */
	*pRc = PH7_OK;
	if( (pIn->iFlags & MEMOBJ_OBJ) && !PH7_MemObjIsNotStringable(pIn) ){
		/* weak mode: a Stringable object is the union's string (`range(1, $s)`) */
		sxi32 rcS = PH7_MemObjToStringUV(pIn);
		if( rcS != SXRET_OK ){
			*pRc = rcS;
			return FALSE;
		}
		return TRUE;
	}
	if( pIn->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES) ){
		char zType[80];
		*pRc = PH7_VmThrowException(pCtx,"TypeError",
			"range(): Argument #%d ($%s) must be of type string|int|float, %s given",
			iArg,zName,RangeArgTypeName(pIn,zType,sizeof(zType)));
		return FALSE;
	}
	if( pIn->iFlags & MEMOBJ_NULL ){
		/* php only DEPRECATES null here; PHL rejects it. */
		*pRc = PH7_VmThrowException(pCtx,"TypeError",
			"range(): Argument #%d ($%s) must be of type string|int|float, null given",
			iArg,zName);
		return FALSE;
	}
	return TRUE;
}
/*
 * ZPP emulation for $step (php's Z_PARAM_NUMBER, weak mode): int/float pass
 * through, bool coerces to int, null deprecates to int 0 (which then trips
 * the "cannot be 0" ValueError like php), a numeric string coerces to its
 * number, anything else is a TypeError. Returns RANGE_IN_LONG/DOUBLE, or
 * RANGE_IN_ERROR after throwing (*pRc set).
 */
static sxu8 RangeStepInput(ph7_context *pCtx,ph7_value *pIn,sxi64 *pLong,double *pDouble,sxi32 *pRc)
{
	*pRc = PH7_OK;
	if( pIn->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES) ){
		char zType[80];
		*pRc = PH7_VmThrowException(pCtx,"TypeError",
			"range(): Argument #3 ($step) must be of type int|float, %s given",
			RangeArgTypeName(pIn,zType,sizeof(zType)));
		return RANGE_IN_ERROR;
	}
	if( pIn->iFlags & MEMOBJ_NULL ){
		/* php only DEPRECATES null here; PHL rejects it. */
		*pRc = PH7_VmThrowException(pCtx,"TypeError",
			"range(): Argument #3 ($step) must be of type int|float, null given");
		return RANGE_IN_ERROR;
	}
	if( pIn->iFlags & MEMOBJ_REAL ){
		*pDouble = ph7_value_to_double(pIn);
		return RANGE_IN_DOUBLE;
	}
	if( pIn->iFlags & MEMOBJ_STRING ){
		const char *zStr;
		int nLen;
		sxu8 iKind;
		zStr = ph7_value_to_string(pIn,&nLen);
		iKind = RangeStrToNumber(zStr,(sxu32)nLen,pLong,pDouble);
		if( iKind == RANGE_IN_ERROR ){
			*pRc = PH7_VmThrowException(pCtx,"TypeError",
				"range(): Argument #3 ($step) must be of type int|float, string given");
		}
		return iKind;
	}
	/* int / bool */
	*pLong = ph7_value_to_int64(pIn);
	return RANGE_IN_LONG;
}
/*
 * php_range_process_input port: resolve $start/$end into a number and/or a
 * char-range byte, emitting php's exact warnings (empty string, multi-byte
 * string) and ValueErrors (INF/NAN). Returns a RANGE_IN_* code, or
 * RANGE_IN_ERROR after throwing (*pRc set).
 */
static sxu8 RangeProcessInput(ph7_context *pCtx,ph7_value *pIn,int iArg,const char *zName,
	int bNullCoerced,sxi64 *pLong,double *pDouble,unsigned char *pChar,sxi32 *pRc)
{
	char zMsg[160];
	double r;
	*pRc = PH7_OK;
	if( bNullCoerced ){
		/* ZPP already deprecated the null; it reads as int 0. */
		*pLong = 0;
		*pDouble = 0.0;
		return RANGE_IN_LONG;
	}
	if( pIn->iFlags & MEMOBJ_REAL ){
		r = ph7_value_to_double(pIn);
check_dval:
		if( PH7_IS_INF(r) ){
			*pRc = PH7_VmThrowException(pCtx,"ValueError",
				"range(): Argument #%d ($%s) must be a finite number, INF provided",iArg,zName);
			return RANGE_IN_ERROR;
		}
		if( PH7_IS_NAN(r) ){
			*pRc = PH7_VmThrowException(pCtx,"ValueError",
				"range(): Argument #%d ($%s) must be a finite number, NAN provided",iArg,zName);
			return RANGE_IN_ERROR;
		}
		*pDouble = r;
		return RANGE_IN_DOUBLE;
	}
	if( pIn->iFlags & MEMOBJ_STRING ){
		const char *zStr;
		int nLen;
		sxu8 iKind;
		zStr = ph7_value_to_string(pIn,&nLen);
		if( nLen == 0 ){
			SyBufferFormat(zMsg,sizeof(zMsg),
				"range(): Argument #%d ($%s) must not be empty, casted to 0",iArg,zName);
			PH7_VmThrowError(pCtx->pVm,0,PH7_CTX_WARNING,zMsg);
			*pLong = 0;
			*pDouble = 0.0;
			return RANGE_IN_LONG;
		}
		iKind = RangeStrToNumber(zStr,(sxu32)nLen,pLong,pDouble);
		if( iKind == RANGE_IN_DOUBLE ){
			r = *pDouble;
			goto check_dval;
		}
		if( iKind == RANGE_IN_LONG ){
			*pDouble = (double)*pLong;
			if( nLen == 1 ){
				/* A single numeric digit works as both a char and a number. */
				*pChar = (unsigned char)zStr[0];
				return RANGE_IN_DIGIT;
			}
			return RANGE_IN_LONG;
		}
		if( nLen != 1 ){
			SyBufferFormat(zMsg,sizeof(zMsg),
				"range(): Argument #%d ($%s) must be a single byte, subsequent bytes are ignored",iArg,zName);
			PH7_VmThrowError(pCtx->pVm,0,PH7_CTX_WARNING,zMsg);
		}
		*pChar = (unsigned char)zStr[0];
		/* Fall-back numeric value in case the other argument is not a string. */
		*pLong = 0;
		*pDouble = 0.0;
		return RANGE_IN_STRING;
	}
	/* int / bool */
	*pLong = ph7_value_to_int64(pIn);
	*pDouble = (double)*pLong;
	return RANGE_IN_LONG;
}
/*
 * The two "supplied range exceeds the maximum array size" ValueErrors.
 * Both php messages print the macro's (start,end) parameters, which its
 * callers pass SWAPPED for a decreasing range — a php quirk kept for
 * byte-parity (callers below pass the values to *print*). The int and
 * float variants differ in wording ("Maximum size: N." vs "Max size: N")
 * exactly like php's two macros.
 */
static sxi32 RangeLongSizeError(ph7_context *pCtx,sxu64 nCalc,sxi64 iStart,sxi64 iEnd,sxi64 iStep)
{
	return PH7_VmThrowException(pCtx,"ValueError",
		"The supplied range exceeds the maximum array size by %qu elements: "
		"start=%qd, end=%qd, step=%qd. Calculated size: %qu. Maximum size: %qu.",
		nCalc - (sxu64)(PH7_RANGE_HT_MAX_SIZE - 1),iStart,iEnd,iStep,
		nCalc,(sxu64)PH7_RANGE_HT_MAX_SIZE);
}
static sxi32 RangeDoubleSizeError(ph7_context *pCtx,double rCalc,double rStart,double rEnd,double rStep)
{
	/* Four %.1f doubles can reach ~313 bytes each near DBL_MAX, so format on
	 * the VM heap (auto-released with the call context) rather than parking
	 * ~1.5 KB on the native stack of a small-stack embedded port. */
	const unsigned int nBuf = 1500;
	char *zMsg = (char *)ph7_context_alloc_chunk(pCtx,nBuf,FALSE,TRUE/* Auto-release */);
	if( zMsg == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	snprintf(zMsg,nBuf,
		"The supplied range exceeds the maximum array size by %.1f elements: "
		"start=%.1f, end=%.1f, step=%.1f. Max size: 1073741824",
		rCalc - (double)PH7_RANGE_HT_MAX_SIZE,rStart,rEnd,rStep);
	return PH7_VmThrowException(pCtx,"ValueError","%s",zMsg);
}
/*
 * Set the element container to the next range element and append it to the
 * result array, surfacing allocation failure as the OOM fatal (never a
 * silently-truncated array). One helper per element type so the fill loops
 * below stay one line per iteration.
 */
static sxi32 RangeAppendInt(ph7_context *pCtx,ph7_value *pArray,ph7_value *pValue,sxi64 iVal)
{
	ph7_value_int64(pValue,iVal);
	if( ph7_array_add_elem(pArray,0/* Automatic index assign*/,pValue) != SXRET_OK ){
		return PH7_ContextMemoryError(pCtx);
	}
	return PH7_OK;
}
static sxi32 RangeAppendDouble(ph7_context *pCtx,ph7_value *pArray,ph7_value *pValue,double rVal)
{
	ph7_value_double(pValue,rVal);
	if( ph7_array_add_elem(pArray,0,pValue) != SXRET_OK ){
		return PH7_ContextMemoryError(pCtx);
	}
	return PH7_OK;
}
static sxi32 RangeAppendChar(ph7_context *pCtx,ph7_value *pArray,ph7_value *pValue,char c)
{
	ph7_value_string(pValue,&c,1);
	if( ph7_array_add_elem(pArray,0,pValue) != SXRET_OK ){
		return PH7_ContextMemoryError(pCtx);
	}
	ph7_value_reset_string_cursor(pValue);
	return PH7_OK;
}
/*
 * array range(string|int|float $start,string|int|float $end,int|float $step = 1)
 *  Create an array containing a range of elements.
 * Return
 *  An array of elements from start to end, inclusive; int, float, or
 *  single-character string elements depending on the inputs, like php 8.
 */
PH7_PRIVATE int ph7_hashmap_range(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pValue,*pArray;
	sxi32 rc = PH7_OK;
	int is_step_double = 0,is_step_negative = 0;
	double step_double = 1.0;
	sxi64 step = 1;
	sxu8 start_type,end_type;
	sxi64 start_long = 0,end_long = 0;
	double start_double = 0.0,end_double = 0.0;
	unsigned char cStart = 0,cEnd = 0;
	int bStartNull = FALSE,bEndNull = FALSE;
	sxu32 i,size;

	/* php ZPP arity: at least 2 (enforced centrally, aBuiltinArity), at most 3. */
	if( nArg > 3 ){
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"range() expects at most 3 arguments, %d given",nArg);
	}
	if( nArg < 2 ){
		/* Defensive only: the central arity table throws before we run. */
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"range() expects at least 2 arguments, %d given",nArg);
	}
	/* ZPP pass in argument order: type errors and null deprecations fire
	 * before any value/domain check, like php's zend_parse_parameters. */
	if( !RangeEndpointZpp(pCtx,apArg[0],1,"start",&bStartNull,&rc) ){
		return rc;
	}
	if( !RangeEndpointZpp(pCtx,apArg[1],2,"end",&bEndNull,&rc) ){
		return rc;
	}
	if( nArg > 2 ){
		sxu8 iStepKind = RangeStepInput(pCtx,apArg[2],&step,&step_double,&rc);
		if( iStepKind == RANGE_IN_ERROR ){
			return rc;
		}
		if( iStepKind == RANGE_IN_DOUBLE ){
			if( PH7_IS_INF(step_double) ){
				return PH7_VmThrowException(pCtx,"ValueError",
					"range(): Argument #3 ($step) must be a finite number, INF provided");
			}
			if( PH7_IS_NAN(step_double) ){
				return PH7_VmThrowException(pCtx,"ValueError",
					"range(): Argument #3 ($step) must be a finite number, NAN provided");
			}
			/* We only want positive step values. */
			if( step_double < 0.0 ){
				is_step_negative = 1;
				step_double *= -1;
			}
			/* zend_dval_to_lval_silent + zend_is_long_compatible: an integral
			 * in-sxi64-range float step behaves as an int (char ranges accept
			 * it, int endpoints stay int); anything else is a float step. */
			if( PH7_RealFitsInt64(step_double) ){
				step = (sxi64)step_double;
				if( (double)step != step_double ){
					is_step_double = 1;
				}
			}else{
				/* Casting out-of-range would be UB; `step` stays unread —
				 * every reader is gated behind !is_step_double. */
				is_step_double = 1;
			}
		}else{
			/* We only want positive step values. */
			if( step < 0 ){
				if( step == SMALLEST_INT64 ){
					/* -step would overflow */
					return PH7_VmThrowException(pCtx,"ValueError",
						"range(): Argument #3 ($step) must be greater than %qd",step);
				}
				is_step_negative = 1;
				step = -step;
			}
			step_double = (double)step;
		}
		if( step_double == 0.0 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"range(): Argument #3 ($step) cannot be 0");
		}
	}
	start_type = RangeProcessInput(pCtx,apArg[0],1,"start",bStartNull,&start_long,&start_double,&cStart,&rc);
	if( start_type == RANGE_IN_ERROR ){
		return rc;
	}
	end_type = RangeProcessInput(pCtx,apArg[1],2,"end",bEndNull,&end_long,&end_double,&cEnd,&rc);
	if( end_type == RANGE_IN_ERROR ){
		return rc;
	}
	/* Element container + result array */
	pValue = ph7_context_new_scalar(pCtx);
	pArray = ph7_context_new_array(pCtx);
	if( pValue == 0 || pArray == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	/* If the range is given as strings, generate an array of characters. */
	if( start_type >= RANGE_IN_STRING || end_type >= RANGE_IN_STRING ){
		if( start_type < RANGE_IN_STRING || end_type < RANGE_IN_STRING ){
			/* Only one side is a string: the char side converts to 0 (with a
			 * warning unless the numeric side is an ambiguous single digit)
			 * and the range is numeric. */
			if( start_type < RANGE_IN_STRING ){
				if( end_type != RANGE_IN_DIGIT ){
					PH7_VmThrowError(pCtx->pVm,0,PH7_CTX_WARNING,
						"range(): Argument #1 ($start) must be a single byte string if"
						" argument #2 ($end) is a single byte string, argument #2 ($end) converted to 0");
				}
				end_type = RANGE_IN_LONG;
			}else{
				if( start_type != RANGE_IN_DIGIT ){
					PH7_VmThrowError(pCtx->pVm,0,PH7_CTX_WARNING,
						"range(): Argument #2 ($end) must be a single byte string if"
						" argument #1 ($start) is a single byte string, argument #1 ($start) converted to 0");
				}
				start_type = RANGE_IN_LONG;
			}
			goto handle_numeric_inputs;
		}
		if( is_step_double ){
			/* Only emit the warning if one of the inputs is not a numeric digit. */
			if( start_type == RANGE_IN_STRING || end_type == RANGE_IN_STRING ){
				PH7_VmThrowError(pCtx->pVm,0,PH7_CTX_WARNING,
					"range(): Argument #3 ($step) must be of type int when generating an array"
					" of characters, inputs converted to 0");
			}
			start_type = RANGE_IN_LONG;
			end_type = RANGE_IN_LONG;
			goto handle_numeric_inputs;
		}
		/* Generate an array of characters */
		if( cStart > cEnd ){
			/* Decreasing char range */
			int iCur;
			if( (sxi64)(cStart - cEnd) < step ){
				goto boundary_error;
			}
			for( iCur = (int)cStart ; iCur >= (int)cEnd ; iCur -= (int)step ){
				if( (rc = RangeAppendChar(pCtx,pArray,pValue,(char)iCur)) != PH7_OK ){
					return rc;
				}
			}
		}else if( cEnd > cStart ){
			/* Increasing char range */
			int iCur;
			if( is_step_negative ){
				goto negative_step_error;
			}
			if( (sxi64)(cEnd - cStart) < step ){
				goto boundary_error;
			}
			for( iCur = (int)cStart ; iCur <= (int)cEnd ; iCur += (int)step ){
				if( (rc = RangeAppendChar(pCtx,pArray,pValue,(char)iCur)) != PH7_OK ){
					return rc;
				}
			}
		}else{
			if( (rc = RangeAppendChar(pCtx,pArray,pValue,(char)cStart)) != PH7_OK ){
				return rc;
			}
		}
		ph7_result_value(pCtx,pArray);
		return PH7_OK;
	}
handle_numeric_inputs:
	if( start_type == RANGE_IN_DOUBLE || end_type == RANGE_IN_DOUBLE || is_step_double ){
		/* Float range */
		double elem,calc;
		if( start_double > end_double ){
			/* Decreasing float range */
			if( start_double - end_double < step_double ){
				goto boundary_error;
			}
			calc = ((start_double - end_double) / step_double) + 1;
			if( calc >= (double)PH7_RANGE_HT_MAX_SIZE ){
				/* php prints start/end swapped here (see RangeDoubleSizeError). */
				return RangeDoubleSizeError(pCtx,calc,end_double,start_double,step_double);
			}
			size = (sxu32)(calc + 0.5); /* _php_math_round(...,0,HALF_UP) */
			for( i = 0,elem = start_double ; i < size && elem >= end_double ; ++i,elem = start_double - ((double)i * step_double) ){
				if( (rc = RangeAppendDouble(pCtx,pArray,pValue,elem)) != PH7_OK ){
					return rc;
				}
			}
		}else if( end_double > start_double ){
			/* Increasing float range */
			if( is_step_negative ){
				goto negative_step_error;
			}
			if( end_double - start_double < step_double ){
				goto boundary_error;
			}
			calc = ((end_double - start_double) / step_double) + 1;
			if( calc >= (double)PH7_RANGE_HT_MAX_SIZE ){
				return RangeDoubleSizeError(pCtx,calc,start_double,end_double,step_double);
			}
			size = (sxu32)(calc + 0.5);
			for( i = 0,elem = start_double ; i < size && elem <= end_double ; ++i,elem = start_double + ((double)i * step_double) ){
				if( (rc = RangeAppendDouble(pCtx,pArray,pValue,elem)) != PH7_OK ){
					return rc;
				}
			}
		}else{
			if( (rc = RangeAppendDouble(pCtx,pArray,pValue,start_double)) != PH7_OK ){
				return rc;
			}
		}
	}else{
		/* Int range. All arithmetic in unsigned space so a span wider than
		 * LARGEST_INT64 (e.g. -PHP_INT_MAX..PHP_INT_MAX) wraps correctly
		 * instead of overflowing, exactly like php's zend_ulong math. */
		sxu64 ustep = (sxu64)step;
		sxu64 calc;
		if( start_long > end_long ){
			/* Decreasing int range */
			if( (sxu64)start_long - (sxu64)end_long < ustep ){
				goto boundary_error;
			}
			calc = ((sxu64)start_long - (sxu64)end_long) / ustep;
			if( calc >= (sxu64)(PH7_RANGE_HT_MAX_SIZE - 1) ){
				/* php prints start/end swapped here (see RangeLongSizeError). */
				return RangeLongSizeError(pCtx,calc,end_long,start_long,step);
			}
			size = (sxu32)(calc + 1);
			for( i = 0 ; i < size ; ++i ){
				if( (rc = RangeAppendInt(pCtx,pArray,pValue,(sxi64)((sxu64)start_long - (sxu64)i * ustep))) != PH7_OK ){
					return rc;
				}
			}
		}else if( end_long > start_long ){
			/* Increasing int range */
			if( is_step_negative ){
				goto negative_step_error;
			}
			if( (sxu64)end_long - (sxu64)start_long < ustep ){
				goto boundary_error;
			}
			calc = ((sxu64)end_long - (sxu64)start_long) / ustep;
			if( calc >= (sxu64)(PH7_RANGE_HT_MAX_SIZE - 1) ){
				return RangeLongSizeError(pCtx,calc,start_long,end_long,step);
			}
			size = (sxu32)(calc + 1);
			for( i = 0 ; i < size ; ++i ){
				if( (rc = RangeAppendInt(pCtx,pArray,pValue,(sxi64)((sxu64)start_long + (sxu64)i * ustep))) != PH7_OK ){
					return rc;
				}
			}
		}else{
			if( (rc = RangeAppendInt(pCtx,pArray,pValue,start_long)) != PH7_OK ){
				return rc;
			}
		}
	}
	/* Return the new array. 'pValue' is released automatically by the
	 * virtual machine as soon as we return from this foreign function. */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
negative_step_error:
	return PH7_VmThrowException(pCtx,"ValueError",
		"range(): Argument #3 ($step) must be greater than 0 for increasing ranges");
boundary_error:
	return PH7_VmThrowException(pCtx,"ValueError",
		"range(): Argument #3 ($step) must be less than the range spanned by argument #1 ($start) and argument #2 ($end)");
}
/*
 * array array_values(array $array)
 *  Return all the values of an array, indexed numerically.
 * Parameters
 *  $array
 *   The input array.
 * Return
 *  An indexed array of values or NULL on allocation failure.
 */
PH7_PRIVATE int ph7_hashmap_values(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap_node *pNode;
	ph7_hashmap *pMap;
	ph7_value *pArray;
	ph7_value *pObj;
	sxu32 n;
	if( nArg != 1 ){
		/* Wrong argument count, throw ArgumentCountError */
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_values() expects exactly 1 argument, %d given",
			nArg
			);
	}
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[0]) ){
		/* Type mismatch, throw TypeError */
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_values(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	/* Point to the internal representation that describe the input hashmap */
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Perform the requested operation */
	pNode = pMap->pFirst;
	for( n = 0 ; n < pMap->nEntry ; ++n ){
		pObj = HashmapExtractNodeValue(pNode);
		if( pObj ){
			/* perform the insertion, a reference staying one */
			PH7_HashmapCopyElem((ph7_hashmap *)pArray->x.pOther,0/* Automatic index assign */,pNode);
		}
		/* Point to the next entry */
		pNode = pNode->pPrev; /* Reverse link */
	}
	/* return the new array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array array_keys(array $input [, val $search_value [, bool $strict = false ]] )
 *  Return all the keys or a subset of the keys of an array.
 * Parameters
 *  $input
 *   An array containing keys to return.
 * $search_value
 *   If specified, then only keys containing these values are returned.
 * $strict
 *   Determines if strict comparison (===) should be used during the search.
 * Return
 *  An array of all the keys in input or NULL on failure.
 */
PH7_PRIVATE int ph7_hashmap_keys(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap_node *pNode;
	ph7_hashmap *pMap;
	ph7_value *pArray;
	ph7_value sObj;
	ph7_value sVal;
	SyString sKey;
	int bStrict;
	sxi32 rc;
	sxu32 n;
	if( nArg < 1 ){
		/* Missing argument,throw ArgumentCountError */
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_keys() expects at least 1 argument, 0 given"
			);
	}
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[0]) ){
		/* haystack must be an array,throw TypeError */
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_keys(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	/* Point to the internal representation of the input hashmap */
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	bStrict = FALSE;
	if( nArg > 2 ){
		/* In PHP, non-scalar values for a bool-hinted parameter raise TypeError */
		if( ph7_value_is_array(apArg[2]) || ph7_value_is_object(apArg[2]) || ph7_value_is_resource(apArg[2]) ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_keys(): Argument #3 ($strict) must be of type bool, %s given",
				VmValueGivenName(apArg[2],zGiven,sizeof(zGiven))
				);
		}
		bStrict = ph7_value_to_bool(apArg[2]);
	}
	/* Perform the requested operation */
	pNode = pMap->pFirst;
	PH7_MemObjInit(pMap->pVm,&sVal);
	for( n = 0 ; n < pMap->nEntry ; ++n ){
		if( pNode->iType == HASHMAP_INT_NODE ){
			PH7_MemObjInitFromInt(pMap->pVm,&sObj,pNode->xKey.iKey);
		}else{
			SyStringInitFromBuf(&sKey,SyBlobData(&pNode->xKey.sKey),SyBlobLength(&pNode->xKey.sKey));
			PH7_MemObjInitFromString(pMap->pVm,&sObj,&sKey);
		}
		rc = 0;
		if( nArg > 1 ){
			ph7_value *pValue = HashmapExtractNodeValue(pNode);
			if( pValue ){
				ph7_value sNeedle;
				PH7_MemObjInit(pMap->pVm,&sNeedle);
				PH7_MemObjLoad(pValue,&sVal);
				/* Filter key — compare on duplicates of BOTH sides:
				 * PH7_MemObjCmp converts its operands in place, and a needle
				 * mutated on the first element (e.g. null coerced) would
				 * corrupt every later comparison. */
				PH7_MemObjLoad(apArg[1],&sNeedle);
				rc = ph7_value_compare(&sVal,&sNeedle,bStrict);
				PH7_MemObjRelease(&sNeedle);
				PH7_MemObjRelease(&sVal);
			}
		}
		if( rc == 0 ){
			/* Perform the insertion */
			ph7_array_add_elem(pArray,0,&sObj);
		}
		PH7_MemObjRelease(&sObj);
		/* Point to the next entry */
		pNode = pNode->pPrev; /* Reverse link */
	}
	/* return the new array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * bool array_same(array $arr1,array $arr2)
 *  Return TRUE if the given arrays are the same instance.
 *  This function is useful under PH7 since arrays are passed
 *  by reference unlike the zend engine which use pass by values.
 * Parameters
 *  $arr1
 *   First array
 *  $arr2
 *   Second array
 * Return
 *  TRUE if the arrays are the same instance.FALSE otherwise.
 * Note
 *  This function is a symisc eXtension.
 */
PH7_PRIVATE int ph7_hashmap_same(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap *p1,*p2;
	int rc;
	if( nArg < 2 || !ph7_value_is_array(apArg[0]) || !ph7_value_is_array(apArg[1]) ){
		/* Missing or invalid arguments,return FALSE*/
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the hashmaps */
	p1 = (ph7_hashmap *)apArg[0]->x.pOther;
	p2 = (ph7_hashmap *)apArg[1]->x.pOther;
	rc = (p1 == p2);
	/* Same instance? */
	ph7_result_bool(pCtx,rc);
	return PH7_OK;
}
/*
 * array array_merge(array ...$arrays)
 *  Merge one or more arrays.
 * Parameters
 *  ...$arrays
 *   Variable list of arrays to merge. Each argument must be an array;
 *   passing a non-array argument throws a TypeError.
 * Return
 *  The resulting merged array. Returns an empty array when called
 *  with no arguments.
 */
PH7_PRIVATE int ph7_hashmap_merge(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap *pMap,*pSrc;
	ph7_value *pArray;
	sxu64 nTotal = 0;
	int i;
	/* php screens every argument and sums their sizes BEFORE merging: a
	 * non-array is the TypeError, and a total php's hash table cannot hold
	 * (HT_MAX_SIZE, 2^30 entries) is refused rather than built */
	for( i = 0 ; i < nArg ; i++ ){
		if( !ph7_value_is_array(apArg[i]) ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_merge(): Argument #%d must be of type array, %s given",
				i + 1,
				VmValueGivenName(apArg[i],zGiven,sizeof(zGiven))
				);
		}
		nTotal += ((ph7_hashmap *)apArg[i]->x.pOther)->nEntry;
	}
	if( nTotal >= 0x40000000 ){
		return PH7_VmThrowException(pCtx,"Error",
			"The total number of elements must be lower than %u",0x40000000u);
	}
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Point to the internal representation of the hashmap */
	pMap = (ph7_hashmap *)pArray->x.pOther;
	for( i = 0 ; i < nArg ; i++ ){
		pSrc = (ph7_hashmap *)apArg[i]->x.pOther;
		HashmapMerge(pSrc,pMap);
	}
	/* Return the freshly created array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array array_copy(array $source)
 *  Make a blind copy of the target array.
 * Parameters
 *  $source
 *   Target array
 * Return
 *  Copy of the target array on success.NULL otherwise.
 * Note
 *  This function is a symisc eXtension.
 */
PH7_PRIVATE int ph7_hashmap_copy(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap *pMap;
	ph7_value *pArray;
	if( nArg < 1 ){
		/* Missing arguments,return NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Point to the internal representation of the hashmap */
	pMap = (ph7_hashmap *)pArray->x.pOther;
	if( ph7_value_is_array(apArg[0])){
		/* Point to the internal representation of the source */
		ph7_hashmap *pSrc = (ph7_hashmap *)apArg[0]->x.pOther;
		/* Perform the copy */
		PH7_HashmapDup(pSrc,pMap);
	}else{
		/* Simple insertion */
		PH7_HashmapInsert(pMap,0/* Automatic index assign*/,apArg[0]);
	}
	/* Return the duplicated array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * bool array_erase(array $source)
 *  Remove all elements from a given array.
 * Parameters
 *  $source
 *   Target array
 * Return
 *  TRUE on success.FALSE otherwise.
 * Note
 *  This function is a symisc eXtension.
 */
PH7_PRIVATE int ph7_hashmap_erase(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap *pMap;
	if( nArg < 1 ){
		/* Missing arguments */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the target hashmap */
	PH7_HashmapCowSeparate(pCtx->pVm, apArg[0]);
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Erase */
	PH7_HashmapRelease(pMap,FALSE);
	return PH7_OK;
}
/*
 * array array_slice(array $array, int $offset [, ?int $length = null [, bool $preserve_keys = false ]])
 *  Extract a slice of the array.
 * Parameters
 *  $array
 *    The input array.
 * $offset
 *    If offset is non-negative, the sequence will start at that offset in the array.
 *    If offset is negative, the sequence will start that far from the end of the array.
 * $length (optional, nullable)
 *    If length is given and is positive, then the sequence will have that many elements
 *    in it. If length is given and is negative then the sequence will stop that many
 *    elements from the end of the array. If it is omitted or NULL, then the sequence
 *    will have everything from offset up until the end of the array.
 * $preserve_keys (optional)
 *    Note that array_slice() will reorder and reset the array indices by default.
 *    You can change this behaviour by setting preserve_keys to TRUE.
 * Return
 *   The new slice.
 */
PH7_PRIVATE int ph7_hashmap_slice(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap *pMap,*pSrc;
	ph7_hashmap_node *pCur;
	ph7_value *pArray;
	int iLength,iOfft;
	sxi64 iOff64,iLen64;
	int bPreserve;
	sxi32 rc;
	if( nArg < 2 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_slice() expects at least 2 arguments, %d given",
			nArg
			);
	}
	if( nArg > 4 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_slice() expects at most 4 arguments, %d given",
			nArg
			);
	}
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_slice(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	/* Validate $offset type: reject array, object, resource. NOT a string —
	 * php coerces a numeric one (`array_slice([1,2,3],"1")` is [2,3]), and the
	 * aBuiltinSig[] `int` screen refuses the rest before this routine runs. */
	if( ph7_value_is_array(apArg[1]) ||
		ph7_value_is_object(apArg[1]) || ph7_value_is_resource(apArg[1]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_slice(): Argument #2 ($offset) must be of type int, %s given",
			VmValueGivenName(apArg[1],zGiven,sizeof(zGiven))
			);
	}
	/* Validate $length type if provided: nullable int */
	if( nArg > 2 && !ph7_value_is_null(apArg[2]) ){
		if( ph7_value_is_array(apArg[2]) ||
			ph7_value_is_object(apArg[2]) || ph7_value_is_resource(apArg[2]) ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_slice(): Argument #3 ($length) must be of type ?int, %s given",
				VmValueGivenName(apArg[2],zGiven,sizeof(zGiven))
				);
		}
	}
	/* Validate $preserve_keys type if provided: reject array, object, resource */
	if( nArg > 3 ){
		if( ph7_value_is_array(apArg[3]) || ph7_value_is_object(apArg[3]) ||
			ph7_value_is_resource(apArg[3]) ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_slice(): Argument #4 ($preserve_keys) must be of type bool, %s given",
				VmValueGivenName(apArg[3],zGiven,sizeof(zGiven))
				);
		}
	}
	/* Point the internal representation of the target array */
	pSrc = (ph7_hashmap *)apArg[0]->x.pOther;
	bPreserve = FALSE;
	/* Get the offset */
	{
		sxi64 iTmp = 0;
		sxi32 rcArg = PH7_IntArgResolve(pCtx,apArg[1],"array_slice",2,"$offset","int",&iTmp);
		if( rcArg != PH7_OK ){
			return rcArg;
		}
		iOff64 = iTmp;
	}
	/* php's bounds, in its zend_long: the offset and the length are never cut down
	 * to an int (2 + 2147483646 wrapped past the clamp and read off the end) */
	if( iOff64 < 0 ){
		iOff64 = (sxi64)pSrc->nEntry + iOff64;
		if( iOff64 < 0 ){
			iOff64 = 0;
		}
	}
	if( iOff64 >= (sxi64)pSrc->nEntry ){
		/* Offset past end of array, return empty array */
		pArray = ph7_context_new_array(pCtx);
		if( pArray == 0 ){
			ph7_result_null(pCtx);
			return PH7_OK;
		}
		ph7_result_value(pCtx,pArray);
		return PH7_OK;
	}
	/* Get the length: NULL means "all remaining" (same as omitting) */
	iLen64 = (sxi64)pSrc->nEntry - iOff64;
	if( nArg > 2 && !ph7_value_is_null(apArg[2]) ){
		iLen64 = ph7_value_to_int64(apArg[2]);
		if( iLen64 < 0 ){
			iLen64 = ((sxi64)pSrc->nEntry + iLen64) - iOff64;
		}
		if( iLen64 < 0 ){
			iLen64 = 0;
		}
		if( (sxu64)iOff64 + (sxu64)iLen64 > (sxu64)pSrc->nEntry ){
			iLen64 = (sxi64)pSrc->nEntry - iOff64;
		}
	}
	iOfft = (int)iOff64;
	iLength = (int)iLen64;
	if( nArg > 3 ){
		bPreserve = ph7_value_to_bool(apArg[3]);
	}
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	if( iLength < 1 ){
		/* Don't bother processing,return the empty array */
		ph7_result_value(pCtx,pArray);
		return PH7_OK;
	}
	/* Point to the desired entry */
	pCur = pSrc->pFirst;
	for(;;){
		if( iOfft < 1 ){
			break;
		}
		/* Point to the next entry */
		pCur = pCur->pPrev; /* Reverse link */
		iOfft--;
	}
	/* Point to the internal representation of the hashmap */
	pMap = (ph7_hashmap *)pArray->x.pOther;
	for(;;){
		if( iLength < 1 ){
			break;
		}
		/* String keys are always preserved; preserve_keys only affects int keys */
		{
			int bKeep = (pCur->iType == HASHMAP_INT_NODE) ? bPreserve : TRUE;
			rc = HashmapInsertNode(pMap,pCur,bKeep);
		}
		if( rc != SXRET_OK ){
			break;
		}
		/* Point to the next entry */
		pCur = pCur->pPrev; /* Reverse link */
		iLength--;
	}
	/* Return the freshly created array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * Move the last node in the hashmap linked list to immediately after pAfter
 * in iteration order.  If pAfter is NULL the node is moved to the very
 * beginning (becomes the new pFirst).
 */
PH7_PRIVATE void PH7_HashmapMoveLastAfter(ph7_hashmap *pMap,ph7_hashmap_node *pAfter)
{
	ph7_hashmap_node *pNode;
	ph7_hashmap_node *pOldNext;
	pNode = pMap->pLast;
	if( pNode == 0 ){
		return;
	}
	if( pNode->pNext == 0 ){
		/* Only node in the list, nothing to move */
		return;
	}
	if( pAfter != 0 && pAfter->pPrev == pNode ){
		/* Already in the correct position */
		return;
	}
	/* Unlink pNode from the end of the list */
	pMap->pLast = pNode->pNext;
	pMap->pLast->pPrev = 0;
	if( pMap->pActiveSteps ){
		/* The append re-armed a by-reference walk parked past the end onto this
		 * node (the worklist rule); moved in ahead of the element that walk stands
		 * on, it is behind it now -- php advances its iterators past what was
		 * prepended -- so the walk goes back to the end. */
		ph7_foreach_step *pStep;
		for( pStep = pMap->pActiveSteps ; pStep ; pStep = pStep->pNextActive ){
			if( pStep->pCursor == pNode ){
				pStep->pCursor = 0;
			}
		}
	}
	/* Insert pNode after pAfter in iteration order */
	if( pAfter == 0 ){
		/* Insert at the very beginning, before pFirst */
		pNode->pNext = 0;
		pNode->pPrev = pMap->pFirst;
		if( pMap->pFirst ){
			pMap->pFirst->pNext = pNode;
		}
		pMap->pFirst = pNode;
	}else{
		pOldNext = pAfter->pPrev;
		pNode->pPrev = pOldNext;
		pNode->pNext = pAfter;
		pAfter->pPrev = pNode;
		if( pOldNext ){
			pOldNext->pNext = pNode;
		}else{
			pMap->pLast = pNode;
		}
	}
}
/*
 * array array_splice(array $array, int $offset [, int $length [, value $replacement]])
 *  Remove a portion of the array and replace it with something else.
 * Parameters
 *  $array
 *    The input array.
 *  $offset
 *    If offset is positive then the start of removed portion is at that offset
 *    from the beginning of the input array.  If offset is negative then it
 *    starts that far from the end of the input array.  If the absolute value of
 *    a negative offset exceeds the array length, offset is clamped to 0.  If a
 *    positive offset exceeds the array length, offset is clamped to the array
 *    length (i.e. nothing is removed, but replacement is appended).
 *  $length (optional)
 *    If length is omitted, removes everything from offset to the end of the
 *    array.  If length is specified and is positive, then that many elements
 *    will be removed.  If length is specified and is negative then the end of
 *    the removed portion will be that many elements from the end of the array.
 *    If the resulting length is negative it is clamped to 0.
 *  $replacement (optional)
 *    If replacement array is specified, then the removed elements are replaced
 *    with elements from this array.
 *    If offset and length are such that nothing is removed, then the elements
 *    from the replacement array are inserted in the place specified by the
 *    offset.
 *    Note that keys in replacement array are not preserved.
 *    If replacement is just one element it is not necessary to put array()
 *    around it, unless the element is an array itself, an object or NULL.
 * Return
 *   A new array consisting of the extracted elements.
 */
static void SpliceRenumber(ph7_hashmap *pSrc)
{
	ph7_hashmap_node *pEntry = pSrc->pFirst;
	sxu32 n = pSrc->nEntry;
	pSrc->iNextIdx = 0;
	while( n > 0 ){
		if( pEntry->iType == HASHMAP_INT_NODE ){
			HashmapRehashIntNode(pEntry);
		}
		pEntry = pEntry->pPrev; /* Reverse link */
		n--;
	}
	pSrc->pCur = pSrc->pFirst;
}
PH7_PRIVATE int ph7_hashmap_splice(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap_node *pCur,*pPrev,*pRnode,*pInsertAfter,*pNewNode;
	ph7_value *pArray,*pRvalue;
	ph7_hashmap *pMap,*pSrc,*pRep;
	int iLength,iOfft,i,bDrop;
	sxu32 nFenceIn = 0;
	ph7_class_instance *pExcIn = 0;
	ph7_class_instance *pThrown = 0; /* what the dropped elements' destructors threw, newest */
	sxi32 rc;
	if( nArg < 2 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_splice() expects at least 2 arguments, %d given",
			nArg
			);
	}
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_splice(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	/* Point to the internal representation of the target array */
	PH7_HashmapCowSeparate(pCtx->pVm, apArg[0]);
	pSrc = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Get the offset and the length and clamp them, in php's own 64-bit
	 * arithmetic: a 32-bit read turned PHP_INT_MAX into -1 (one element from
	 * the end) and PHP_INT_MIN into 0. NULL length means "all remaining". */
	{
		sxi64 nIn = (sxi64)pSrc->nEntry;
		sxi64 iOff64 = ph7_value_to_int64(apArg[1]);
		sxi64 iLen64;
		if( iOff64 < 0 ){
			iOff64 = nIn + iOff64;
			if( iOff64 < 0 ){
				iOff64 = 0;
			}
		}else if( iOff64 > nIn ){
			iOff64 = nIn;
		}
		iLen64 = nIn - iOff64;
		if( nArg > 2 && !ph7_value_is_null(apArg[2]) ){
			iLen64 = ph7_value_to_int64(apArg[2]);
			if( iLen64 < 0 ){
				iLen64 = nIn - iOff64 + iLen64;
				if( iLen64 < 0 ){
					iLen64 = 0;
				}
			}else if( (sxu64)iOff64 + (sxu64)iLen64 > (sxu64)nIn ){
				iLen64 = nIn - iOff64;
			}
		}
		iOfft = (int)iOff64;
		iLength = (int)iLen64;
	}
	/* Create the result array for removed elements */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Get replacement array if provided */
	pRep = 0;
	if( nArg > 3 ){
		if( !ph7_value_is_array(apArg[3]) ){
			/* Perform an array cast */
			PH7_MemObjToHashmap(apArg[3]);
			if( ph7_value_is_array(apArg[3]) ){
				pRep = (ph7_hashmap *)apArg[3]->x.pOther;
			}
		}else{
			pRep = (ph7_hashmap *)apArg[3]->x.pOther;
		}
		if( pRep ){
			/* Reset the loop cursor */
			pRep->pCur = pRep->pFirst;
		}
	}
	/* No early return for the nothing-to-do case: php reindexes the input
	 * array's integer keys on EVERY splice, even a no-op one. */
	/* Navigate to the offset position */
	pCur = pSrc->pFirst;
	for( i = 0 ; i < iOfft && pCur ; i++ ){
		pCur = pCur->pPrev; /* Reverse link */
	}
	/* Save the node just before the splice range as the insertion anchor.
	 * pCur->pNext is the backward link (previous node in iteration order).
	 * If pCur is NULL (offset == nEntry), the anchor is the last node. */
	pInsertAfter = (pCur != 0) ? pCur->pNext : pSrc->pLast;
	/* Remove nodes in the splice range and copy them to the result array: a
	 * string key goes with its element, an integer one is renumbered from 0
	 * (php's array_splice(["x"=>1,5=>2],0,2) answers ["x"=>1,0=>2]) */
	pMap = (ph7_hashmap *)pArray->x.pOther;
	/* php builds no answer when nothing reads it, so it drops each removed
	 * element AS it deletes it: a destructor runs mid-splice and sees the array
	 * as it stands (the elements before it gone, the keys not yet renumbered).
	 * php holds the array meanwhile, so a destructor writing to it SEPARATES the
	 * variable -- and an array its variable no longer holds once the range is
	 * gone is php's Error, the splice abandoned. The hold is also what keeps
	 * this walk's nodes where they are while user code runs. */
	bDrop = pCtx->pVm->bHostDiscard && iLength > 0 && pSrc != pCtx->pVm->pGlobal;
	if( bDrop ){
		ph7_vm *pVm = pCtx->pVm;
		pSrc->iRef++;
		/* Each dropped element's destructor runs with the throw before it
		 * pending, and its own takes that one as previous: every element goes
		 * (zend_objects_destroy_object), and the newest throw leaves the call.
		 * The fence keeps a throw from running an outer catch mid-splice. */
		nFenceIn = pVm->nThrowFence;
		pExcIn = pVm->pFencedExc;
		pVm->pFencedExc = 0;
		pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
	}
	for( i = 0 ; i < iLength && pCur ; i++ ){
		pPrev = pCur->pPrev;
		rc = HashmapInsertNode(pMap,pCur,pCur->iType != HASHMAP_INT_NODE);
		PH7_HashmapUnlinkNode(pCur,TRUE);
		if( rc != SXRET_OK ){
			break;
		}
		if( bDrop ){
			ph7_vm *pVm = pCtx->pVm;
			PH7_HashmapUnlinkNode(pMap->pLast,TRUE);
			if( pVm->pFencedExc ){
				ph7_class_instance *pNew = pVm->pFencedExc;
				pVm->pFencedExc = 0;
				if( pThrown ){
					PH7_VmExceptionChainPrevious(pNew,pThrown);
					PH7_ClassInstanceUnref(pThrown);
				}
				pThrown = pNew;
			}
		}
		pCur = pPrev; /* Reverse link */
	}
	if( bDrop ){
		ph7_vm *pVm = pCtx->pVm;
		sxu32 nSrcIdx = apArg[0]->nIdx;
		ph7_value *pVar;
		int bLost;
		pVm->nThrowFence = nFenceIn;
		pVm->pFencedExc = pExcIn;
		if( pThrown ){
			/* the newest destructor throw leaves the call -- once php's C body has
			 * finished with the array, so it is parked for the executor */
			VmBoundaryPark(pVm,VmThrowException(pVm,pThrown));
			PH7_ClassInstanceUnref(pThrown);
		}
		pVar = nSrcIdx != SXU32_HIGH ? (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nSrcIdx) : apArg[0];
		bLost = pVar == 0 || (pVar->iFlags & MEMOBJ_HASHMAP) == 0
			|| (ph7_hashmap *)pVar->x.pOther != pSrc;
		PH7_HashmapUnref(pSrc);
		if( bLost ){
			return PH7_VmThrowException(pCtx,"Error","Array was modified during array_splice operation");
		}
	}
	/* Insert replacement elements at the correct position */
	if( pRep ){
		ph7_value sSafeVal;
		/* php builds a NEW table, so the elements never meet the input's own next
		 * index: renumber first, or an input holding PHP_INT_MAX would refuse the
		 * appends below as a full index */
		SpliceRenumber(pSrc);
		while( (pRnode = PH7_HashmapGetNextEntry(pRep)) != 0 ){
			pRvalue = HashmapExtractNodeValue(pRnode);
			if( pRvalue ){
				if( PH7_HashmapNodeIsRef(pRnode) ){
					/* php copies the replacement's zvals, reference wrappers
					 * included: a referenced element goes in as the same
					 * reference, under the next integer key. */
					rc = HashmapInsertNode(pSrc,pRnode,FALSE);
				}else{
					/* Make a stack copy before inserting.  HashmapInsert() may
					 * grow the VM memobj pool, which would invalidate pRvalue
					 * since it points into that same pool. */
					sSafeVal = *pRvalue;
					rc = HashmapInsert(pSrc,0,&sSafeVal);
				}
				if( rc == SXRET_OK && pSrc->pLast != 0 ){
					pNewNode = pSrc->pLast;
					PH7_HashmapMoveLastAfter(pSrc,pInsertAfter);
					pInsertAfter = pNewNode;
				}
			}
		}
	}
	/* php renumbers ALL integer keys of the input array in iteration order
	 * (string keys preserved) — same pass as array_shift. Pre-fix the spliced
	 * array kept its old keys, so inserts landed with out-of-sequence keys
	 * and removals left gaps. */
	SpliceRenumber(pSrc);
	/* Return the freshly created array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * bool in_array(value $needle,array $haystack[,bool $strict = FALSE ])
 *  Checks if a value exists in an array.
 * Parameters
 *  $needle
 *   The searched value.
 *   Note:
 *    If needle is a string, the comparison is done in a case-sensitive manner.
 * $haystack
 *  The target array.
 * $strict
 *  If the third parameter strict is set to TRUE then the in_array() function
 *  will also check the types of the needle in the haystack.
 */
PH7_PRIVATE int ph7_hashmap_in_array(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pNeedle;
	int bStrict;
	int rc;
	if( nArg < 2 ){
		/* Missing argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pNeedle = apArg[0];
	bStrict = 0;
	if( !ph7_value_is_array(apArg[1]) ){
		/* haystack must be an array,throw TypeError (matches array_search) */
		char zBuf[64];
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"in_array(): Argument #2 ($haystack) must be of type array, %s given",
			VmValueGivenName(apArg[1],zBuf,sizeof(zBuf))
			);
	}
	if( nArg > 2 ){
		bStrict = ph7_value_to_bool(apArg[2]);
	}
	/* Perform the lookup */
	rc = HashmapFindValue((ph7_hashmap *)apArg[1]->x.pOther,pNeedle,0,bStrict);
	/* Lookup result */
	ph7_result_bool(pCtx,rc == SXRET_OK);
	return PH7_OK;
}
/*
 * value array_search(value $needle,array $haystack[,bool $strict = false ])
 *  Searches the array for a given value and returns the corresponding key if successful.
 * Parameters
 * $needle
 *   The searched value.
 * $haystack
 *   The array.
 * $strict
 *  If the third parameter strict is set to TRUE then the array_search() function
 *  will search for identical elements in the haystack. This means it will also check
 *  the types of the needle in the haystack, and objects must be the same instance.
 * Return
 *  Returns the key for needle if it is found in the array, FALSE otherwise.
 */
PH7_PRIVATE int ph7_hashmap_search(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap_node *pEntry;
	ph7_value *pVal,sNeedle;
	ph7_hashmap *pMap;
	ph7_value sVal;
	int bStrict;
	sxu32 n;
	int rc;
	if( nArg < 2 ){
		/* Missing argument,throw ArgumentCountError */
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_search() expects at least 2 arguments, %d given",
			nArg
			);
	}
	bStrict = FALSE;
	if( !ph7_value_is_array(apArg[1]) ){
		/* haystack must be an array,throw TypeError. VmValueGivenName gives php's
		 * ZPP value-name (true/false for bools, not ph7_type_name's "bool") */
		char zBuf[64];
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_search(): Argument #2 ($haystack) must be of type array, %s given",
			VmValueGivenName(apArg[1],zBuf,sizeof(zBuf))
			);
	}
	if( nArg > 2 ){
		/* In PHP, non-scalar values for a bool-hinted parameter raise TypeError */
		if( ph7_value_is_array(apArg[2]) || ph7_value_is_object(apArg[2]) || ph7_value_is_resource(apArg[2]) ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_search(): Argument #3 ($strict) must be of type bool, %s given",
				VmValueGivenName(apArg[2],zGiven,sizeof(zGiven))
				);
		}
		bStrict = ph7_value_to_bool(apArg[2]);
	}
	/* Point to the internal representation of the internal hashmap */
	pMap = (ph7_hashmap *)apArg[1]->x.pOther;
	/* Perform a linear search since we cannot sort the hashmap based on values */
	PH7_MemObjInit(pMap->pVm,&sVal);
	PH7_MemObjInit(pMap->pVm,&sNeedle);
	pEntry = pMap->pFirst;
	n = pMap->nEntry;
	for(;;){
		if( !n ){
			break;
		}
		/* Extract node value */
		pVal = HashmapExtractNodeValue(pEntry);
		if( pVal ){
			/* Make a copy of the vuurent values since the comparison routine
			 * can change their type.
			 */
			PH7_MemObjLoad(pVal,&sVal);
			PH7_MemObjLoad(apArg[0],&sNeedle);
			rc = PH7_MemObjCmp(&sNeedle,&sVal,bStrict,0);
			PH7_MemObjRelease(&sVal);
			PH7_MemObjRelease(&sNeedle);
			if( rc == 0 ){
				/* Match found,return key */
				if( pEntry->iType == HASHMAP_INT_NODE){
					/* INT key */
					ph7_result_int64(pCtx,pEntry->xKey.iKey);
				}else{
					SyBlob *pKey = &pEntry->xKey.sKey;
					/* Blob key */
					ph7_result_string(pCtx,(const char *)SyBlobData(pKey),(int)SyBlobLength(pKey));
				}
				return PH7_OK;
			}
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
		n--;
	}
	/* No such value,return FALSE */
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * array array_diff(array $array1,array $array2,...)
 *  Computes the difference of arrays.
 * Parameters
 *  $array1
 *    The array to compare from
 *  $array2
 *    An array to compare against
 *  $...
 *   More arrays to compare against
 * Return
 *  Returns an array containing all the entries from array1 that
 *  are not present in any of the other arrays.
 */
/* php's zval_get_tmp_string, user-visibly (an array warns, a __toString()
 * runs, a not-stringable object throws), on a COPY: these are live elements. */
static sxi32 HashmapDiffRender(ph7_value *pVal,ph7_value *pOut)
{
	PH7_MemObjInit(pVal->pVm,pOut);
	PH7_MemObjLoad(pVal,pOut);
	if( (pOut->iFlags & MEMOBJ_STRING) == 0 ){
		return PH7_MemObjToStringUV(pOut);
	}
	return SXRET_OK;
}
static int HashmapDiffNotArray(ph7_context *pCtx,int i,ph7_value *pArg)
{
	char zGiven[64];
	if( i == 0 ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"array_diff(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(pArg,zGiven,sizeof(zGiven)));
	}
	return PH7_VmThrowException(pCtx,"TypeError",
		"array_diff(): Argument #%d must be of type array, %s given",
		i + 1,VmValueGivenName(pArg,zGiven,sizeof(zGiven)));
}
/*
 * php's own array_diff(), which is none of the sort-and-merge members: each
 * value is rendered as a string exactly where php renders it, and that is
 * observable (an array element's warning, a __toString() call):
 *   - $array1 empty: nothing is rendered, the others are only type-checked;
 *   - $array1 of ONE value: it is rendered once, then the others' values in
 *     order until one equals it -- the first match stops the rendering;
 *   - otherwise: with nothing in the others, $array1 comes back untouched and
 *     nothing is rendered; else every value of the others, in order, goes into
 *     an exclusion set, and then each value of $array1 is rendered and looked
 *     up.
 */
PH7_PRIVATE int ph7_hashmap_diff(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_hashmap_node *pEntry;
	ph7_hashmap *pSrc;
	ph7_value *pArray,*pVal,sStr;
	sxu32 n,nTotal;
	sxi32 rc;
	int i;
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_diff() expects at least 1 argument, %d given",
			nArg
			);
	}
	if( !ph7_value_is_array(apArg[0]) ){
		return HashmapDiffNotArray(pCtx,0,apArg[0]);
	}
	pSrc = (ph7_hashmap *)apArg[0]->x.pOther;
	if( pSrc->nEntry <= 1 ){
		ph7_value sSearch;
		int bFound = 0;
		PH7_MemObjInit(pCtx->pVm,&sSearch);   /* seeded: cl proves no write through the render below */
		pVal = pSrc->nEntry ? HashmapExtractNodeValue(pSrc->pFirst) : 0;
		if( pVal ){
			rc = HashmapDiffRender(pVal,&sSearch);
			if( rc != SXRET_OK ){
				PH7_MemObjRelease(&sSearch);
				pCtx->nThrowRc = rc;
				return rc;
			}
		}
		for( i = 1 ; i < nArg ; i++ ){
			ph7_hashmap *pMap;
			if( !ph7_value_is_array(apArg[i]) ){
				if( pVal ){
					PH7_MemObjRelease(&sSearch);
				}
				return HashmapDiffNotArray(pCtx,i,apArg[i]);
			}
			if( pVal == 0 || bFound ){
				continue;
			}
			pMap = (ph7_hashmap *)apArg[i]->x.pOther;
			pEntry = pMap->pFirst;
			for( n = pMap->nEntry ; n > 0 && pEntry ; n-- , pEntry = pEntry->pPrev ){
				ph7_value *pOther = HashmapExtractNodeValue(pEntry);
				if( pOther == 0 ){
					continue;
				}
				rc = HashmapDiffRender(pOther,&sStr);
				if( rc != SXRET_OK ){
					PH7_MemObjRelease(&sStr);
					PH7_MemObjRelease(&sSearch);
					pCtx->nThrowRc = rc;
					return rc;
				}
				bFound = SyBlobLength(&sStr.sBlob) == SyBlobLength(&sSearch.sBlob)
				      && ( SyBlobLength(&sStr.sBlob) == 0
				        || SyMemcmp(SyBlobData(&sStr.sBlob),SyBlobData(&sSearch.sBlob),SyBlobLength(&sStr.sBlob)) == 0 );
				PH7_MemObjRelease(&sStr);
				if( bFound ){
					break;
				}
			}
		}
		if( pVal ){
			PH7_MemObjRelease(&sSearch);
		}
		if( pVal && !bFound ){
			ph7_result_value(pCtx,apArg[0]);
			return PH7_OK;
		}
		pArray = ph7_context_new_array(pCtx);
		if( pArray == 0 ){
			ph7_result_null(pCtx);
			return PH7_OK;
		}
		ph7_result_value(pCtx,pArray);
		return PH7_OK;
	}
	nTotal = 0;
	for( i = 1 ; i < nArg ; i++ ){
		if( !ph7_value_is_array(apArg[i]) ){
			return HashmapDiffNotArray(pCtx,i,apArg[i]);
		}
		nTotal += ((ph7_hashmap *)apArg[i]->x.pOther)->nEntry;
	}
	if( nTotal == 0 ){
		ph7_result_value(pCtx,apArg[0]);
		return PH7_OK;
	}
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	{
		/* The exclusion set: every rendering goes into one blob first and the
		 * set points into it once it has stopped growing (SyHash keeps the
		 * caller's key pointer). */
		SyBlob sKeys;
		SySet aSpan;
		SyHash hExclude;
		sxu32 aOne[2],*aAll,k;
		static const char zNone[] = "";
		SyBlobInit(&sKeys,&pVm->sAllocator);
		SySetInit(&aSpan,&pVm->sAllocator,sizeof(aOne));
		rc = SXRET_OK;
		for( i = 1 ; i < nArg && rc == SXRET_OK ; i++ ){
			ph7_hashmap *pMap = (ph7_hashmap *)apArg[i]->x.pOther;
			pEntry = pMap->pFirst;
			for( n = pMap->nEntry ; n > 0 && pEntry ; n-- , pEntry = pEntry->pPrev ){
				ph7_value *pOther = HashmapExtractNodeValue(pEntry);
				if( pOther == 0 ){
					continue;
				}
				rc = HashmapDiffRender(pOther,&sStr);
				if( rc == SXRET_OK ){
					aOne[0] = SyBlobLength(&sKeys);
					aOne[1] = SyBlobLength(&sStr.sBlob);
					if( aOne[1] > 0 ){
						SyBlobAppend(&sKeys,SyBlobData(&sStr.sBlob),aOne[1]);
					}
					SySetPut(&aSpan,(const void *)aOne);
				}
				PH7_MemObjRelease(&sStr);
				if( rc != SXRET_OK ){
					break;
				}
			}
		}
		if( rc != SXRET_OK ){
			SySetRelease(&aSpan);
			SyBlobRelease(&sKeys);
			pCtx->nThrowRc = rc;
			return rc;
		}
		SyHashInitSized(&hExclude,&pVm->sAllocator,0,0,SySetUsed(&aSpan));
		aAll = (sxu32 *)SySetBasePtr(&aSpan);
		for( k = 0 ; k < SySetUsed(&aSpan) ; k++ ){
			const char *zKey = aAll[2*k+1] ? (const char *)SyBlobData(&sKeys) + aAll[2*k] : zNone;
			if( SyHashGet(&hExclude,(const void *)zKey,aAll[2*k+1]) == 0 ){
				SyHashInsert(&hExclude,(const void *)zKey,aAll[2*k+1],0);
			}
		}
		pEntry = pSrc->pFirst;
		for( n = pSrc->nEntry ; n > 0 && pEntry ; n-- , pEntry = pEntry->pPrev ){
			pVal = HashmapExtractNodeValue(pEntry);
			if( pVal == 0 ){
				continue;
			}
			rc = HashmapDiffRender(pVal,&sStr);
			if( rc != SXRET_OK ){
				PH7_MemObjRelease(&sStr);
				break;
			}
			if( SyHashGet(&hExclude,SyBlobLength(&sStr.sBlob) ? SyBlobData(&sStr.sBlob) : (const void *)zNone,
			              SyBlobLength(&sStr.sBlob)) == 0 ){
				HashmapInsertNode((ph7_hashmap *)pArray->x.pOther,pEntry,TRUE);
			}
			PH7_MemObjRelease(&sStr);
		}
		SyHashRelease(&hExclude);
		SySetRelease(&aSpan);
		SyBlobRelease(&sKeys);
		if( rc != SXRET_OK ){
			pCtx->nThrowRc = rc;
			return rc;
		}
	}
	/* Return the freshly created array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * The callback-taking members of the diff/intersect family share one worker
 * (HashmapUVariant below). Each member is the same question asked with a
 * different pair of rules: how is an entry of $array MATCHED against another
 * array's entries — by KEY (php's own array-key identity, or a user key
 * callback, or not at all), and, for a key-matched candidate, by VALUE
 * (php's (string)$a === (string)$b, a user value callback, or not at all).
 * diff keeps the entries NO other array matches; intersect keeps the entries
 * EVERY other array matches.
 */
/* Key rule: how a source entry finds its candidate(s) in another array. */
#define HASHMAP_UVAR_KEY_ANY   0 /* keys ignored: every entry is a candidate (value-only compare) */
#define HASHMAP_UVAR_KEY_EXACT 1 /* same key, php's array-key identity (hash lookup) */
#define HASHMAP_UVAR_KEY_USER  2 /* keys equal when the user key callback answers 0 */
/* Value rule, applied to each key-matched candidate. */
#define HASHMAP_UVAR_VAL_NONE   0 /* values ignored (key-only compare) */
#define HASHMAP_UVAR_VAL_STRING 1 /* php's (string)$a === (string)$b (HashmapValueStrEq) */
#define HASHMAP_UVAR_VAL_USER   2 /* values equal when the user value callback answers 0 */
#define HASHMAP_UVAR_VAL_STRCMP 3 /* php's string ORDER (HashmapValueStrCmp): array_intersect() */
/* Initialize pOut from a node's key (int or string), for handing to a key callback. */
static void HashmapInitNodeKey(ph7_vm *pVm,ph7_hashmap_node *pNode,ph7_value *pOut)
{
	if( pNode->iType == HASHMAP_INT_NODE ){
		PH7_MemObjInitFromInt(pVm,pOut,pNode->xKey.iKey);
	}else{
		SyString sStr;
		SyStringInitFromBuf(&sStr,SyBlobData(&pNode->xKey.sKey),SyBlobLength(&pNode->xKey.sKey));
		PH7_MemObjInitFromString(pVm,pOut,&sStr);
	}
}
/*
 * Apply the VALUE rule to a key-matched candidate. Sets *pFound. A non-OK
 * return is an error to hand straight out of the builtin: PH7_EXCEPTION from a
 * throwing value callback, or HashmapValueStrEq's report (a not-stringable
 * object's Error), for which pCtx->nThrowRc is set the way the non-callback
 * members of the family do.
 */
static sxi32 HashmapUVarValueMatch(ph7_context *pCtx,ph7_hashmap_node *pEntry,ph7_hashmap_node *pCandidate,int iValRule,ph7_value *pValCb,int *pFound)
{
	ph7_value *pV1,*pV2;
	*pFound = 0;
	if( iValRule == HASHMAP_UVAR_VAL_NONE ){
		*pFound = 1;
		return SXRET_OK;
	}
	pV1 = HashmapExtractNodeValue(pEntry);
	pV2 = HashmapExtractNodeValue(pCandidate);
	if( pV1 == 0 || pV2 == 0 ){
		return SXRET_OK;
	}
	if( iValRule == HASHMAP_UVAR_VAL_STRING ){
		/* php compares LAZILY — only a key-matched pair coerces — and
		 * user-visibly: the "Array to string conversion" warning or a
		 * not-stringable object's Error surfaces here (HashmapValueStrEq
		 * works on copies; these are LIVE array elements). */
		sxi32 rcStr = SXRET_OK;
		int bEq = HashmapValueStrEq(pV1,pV2,/*bUserVisible*/1,&rcStr);
		if( rcStr != SXRET_OK ){
			pCtx->nThrowRc = rcStr;
			return rcStr;
		}
		*pFound = bEq;
		return SXRET_OK;
	}
	{
		int iCmp = 0;
		/* php's zval_user_compare(): no bool deprecation, no swapped retry */
		sxi32 rc = PH7_HashmapUserCmp(pCtx,pValCb,pV1,pV2,FALSE,&iCmp);
		if( rc != SXRET_OK ){
			return rc;
		}
		*pFound = (iCmp == 0) ? 1 : 0;
	}
	return SXRET_OK;
}
/*
 * Decide whether pMap holds an entry under pEntry's OWN key whose value matches.
 *
 * php answers array_udiff_assoc() and array_uintersect_assoc() through
 * php_array_diff_key()/php_array_intersect_key(), which sort nothing: they walk
 * $array1 in its own order and ask each other array's hash for that exact key,
 * calling the value callback only where the key was found. So the callback sees
 * $array1's insertion order, and an entry whose key is missing costs no
 * comparison at all -- both of which a counting callback can read.
 */
static sxi32 HashmapUVarFindByKey(ph7_context *pCtx,ph7_hashmap *pMap,ph7_hashmap_node *pEntry,int iValRule,ph7_value *pValCb,int *pFound)
{
	ph7_hashmap_node *pCandidate = 0;
	sxi32 rc;
	*pFound = 0;
	if( pEntry->iType == HASHMAP_INT_NODE ){
		rc = HashmapLookupIntKey(pMap,pEntry->xKey.iKey,&pCandidate);
	}else{
		rc = HashmapLookupBlobKey(pMap,SyBlobData(&pEntry->xKey.sKey),SyBlobLength(&pEntry->xKey.sKey),&pCandidate);
	}
	if( rc != SXRET_OK ){
		return SXRET_OK; /* no such key: no match, no error */
	}
	return HashmapUVarValueMatch(pCtx,pEntry,pCandidate,iValRule,pValCb,pFound);
}
/*
 * php answers the callback-taking members by SORTING a private list of every
 * argument array once with the comparison the member is defined over, and then
 * MERGING the sorted lists. PHL rescanned a whole comparand array for every
 * source entry instead. The two agree on the ANSWER for every consistent
 * comparator -- 1260 swept calls over ten members differed on no result at all
 * -- and disagree on how many times the callback is entered and on which pairs
 * it is handed: `array_udiff([1, 2, 3], [2, 3, 4], $f)` entered $f six times
 * here and nine times in php, and 701 of those 1260 calls spent a different
 * number. A comparator that counts, logs or throws is reading the engine's own
 * decisions, so the sequence is contract; the merge is also O(n log n) where
 * the rescan was O(n*m).
 *
 * The sorts use php's UNSTABLE comparators (php_array_user_compare_unstable and
 * its neighbours): equal entries of a list end up wherever the quicksort left
 * them, and nothing downstream asks which. Every entry still carries its
 * position in the source array, because the answer comes out in THAT order.
 *
 * The merge holds pointers into the operand arrays while user code runs between
 * comparisons, so each operand map is lent one reference for the duration: a
 * write the callback makes through the caller's variable then copy-on-write
 * separates a map of its own, and no node the merge is holding is relinked or
 * freed underneath it. php gets the same protection by copying the buckets out.
 */
/* One operand array, flattened into the vector the merge walks. */
typedef struct HashmapUVarList HashmapUVarList;
struct HashmapUVarList {
	ph7_hashmap *pMap;      /* Lent one reference for the duration, or 0 */
	HashmapSortEnt *aEnt;   /* Its entries, sorted */
	sxu32 nEntry;
	sxu32 iCur;             /* php's ptrs[i]; iCur == nEntry is its UNDEF sentinel */
};
/*
 * One of the two comparisons a member is defined over. php keeps the live one
 * in BG(user_compare_fci) and swaps it as the merge alternates between key and
 * data; PHL hands the merge whichever of the two structures it wants.
 */
typedef struct HashmapUVarCmp HashmapUVarCmp;
struct HashmapUVarCmp {
	ph7_context *pCtx;
	ph7_value *pCb;   /* The user callback, or 0 for php's own value comparison */
	int bKey;         /* Compare the entries' KEYS rather than their values */
	int bOrder;       /* php's own value comparison answers an ORDER, not just equality */
	sxi32 *pRc;       /* Shared latch: the first non-OK status either one raised */
};
/*
 * The merge's and the sorts' comparison. A latched refusal answers 0 for the
 * rest of the run without entering user code again, which is php's
 * zend_call_function refusing to dispatch with an exception pending; the
 * builtin is abandoned at the next safe point and answers the throw.
 */
static sxi32 HashmapUVarCmpNode(ph7_hashmap_node *pA,ph7_hashmap_node *pB,void *pData)
{
	HashmapUVarCmp *pCmp = (HashmapUVarCmp *)pData;
	sxi32 rc = SXRET_OK;
	int iCmp = 0;
	if( *pCmp->pRc != SXRET_OK ){
		return 0;
	}
	if( pCmp->bKey ){
		/* Only a member whose keys are decided by a CALLBACK reaches the merge
		 * on a key comparison: php answers the two whose keys are its own
		 * through the key-hash pair above, which sorts nothing. */
		ph7_value sK1,sK2;
		HashmapInitNodeKey(pCmp->pCtx->pVm,pA,&sK1);
		HashmapInitNodeKey(pCmp->pCtx->pVm,pB,&sK2);
		rc = PH7_HashmapUserCmp(pCmp->pCtx,pCmp->pCb,&sK1,&sK2,TRUE,&iCmp);
		PH7_MemObjRelease(&sK1);
		PH7_MemObjRelease(&sK2);
	}else{
		ph7_value *pV1 = HashmapExtractNodeValue(pA);
		ph7_value *pV2 = HashmapExtractNodeValue(pB);
		if( pV1 == 0 || pV2 == 0 ){
			return 0;
		}
		if( pCmp->pCb == 0 && pCmp->bOrder ){
			/* array_intersect(): php sorts and merges by string order */
			sxi32 rcStr = SXRET_OK;
			iCmp = (int)HashmapValueStrCmp(pV1,pV2,&rcStr);
			if( rcStr != SXRET_OK ){
				pCmp->pCtx->nThrowRc = rcStr;
				*pCmp->pRc = rcStr;
				return 0;
			}
			return (sxi32)iCmp;
		}
		if( pCmp->pCb == 0 ){
			/* php's (string)$a === (string)$b. Only the _assoc members reach
			 * this one, and only ever to ask whether a key-matched pair is
			 * EQUAL, so the non-zero answer's sign orders nothing. The coercion
			 * is user-visible: an ARRAY warns, an object with no __toString()
			 * raises php's catchable Error. */
			sxi32 rcStr = SXRET_OK;
			int bEq = HashmapValueStrEq(pV1,pV2,/*bUserVisible*/1,&rcStr);
			if( rcStr != SXRET_OK ){
				pCmp->pCtx->nThrowRc = rcStr;
				*pCmp->pRc = rcStr;
				return 0;
			}
			return bEq ? 0 : 1;
		}
		rc = PH7_HashmapUserCmp(pCmp->pCtx,pCmp->pCb,pV1,pV2,TRUE,&iCmp);
	}
	if( rc != SXRET_OK ){
		*pCmp->pRc = rc;
		return 0;
	}
	return (sxi32)iCmp;
}
/* Release the lent references and the vectors. */
static void HashmapUVarRelease(ph7_vm *pVm,HashmapUVarList *aList,int nList)
{
	int i;
	if( aList == 0 ){
		return;
	}
	for( i = 0 ; i < nList ; i++ ){
		if( aList[i].aEnt ){
			SyMemBackendFree(&pVm->sAllocator,(void *)aList[i].aEnt);
		}
		if( aList[i].pMap ){
			PH7_HashmapUnref(aList[i].pMap);
		}
	}
	SyMemBackendFree(&pVm->sAllocator,(void *)aList);
}
/* php's zend_argument_type_error for an operand that is not an array */
static int HashmapUVarNotArray(ph7_context *pCtx,const char *zFunc,int i,ph7_value *pArg)
{
	char zGiven[64];
	if( i == 0 ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #1 ($array) must be of type array, %s given",
			zFunc,VmValueGivenName(pArg,zGiven,sizeof(zGiven)));
	}
	return PH7_VmThrowException(pCtx,"TypeError",
		"%s(): Argument #%d must be of type array, %s given",
		zFunc,i + 1,VmValueGivenName(pArg,zGiven,sizeof(zGiven)));
}
/*
 * The shared worker: validation, the degenerate no-comparand shortcut, and the
 * keep/drop loop. php's validation ORDER, pinned by probe: the arity check,
 * then the trailing callback(s) — BEFORE any of the arrays, including
 * Argument #1 (array_diff_ukey(123,[1],456) names Argument #3), the value
 * callback (the lower position) ahead of the key callback — then Argument #1,
 * then the intermediary arrays left to right.
 */
static int HashmapUVariant(
	ph7_context *pCtx,int nArg,ph7_value **apArg,
	const char *zFunc,  /* php-facing function name, for diagnostics */
	int bIntersect,     /* TRUE: keep entries every other array matches; FALSE (diff): keep entries none matches */
	int iKeyRule,       /* HASHMAP_UVAR_KEY_* */
	int iValRule        /* HASHMAP_UVAR_VAL_* */
	)
{
	ph7_value *pKeyCb = 0,*pValCb = 0;
	ph7_value *pArray;
	int nCb,i;

	nCb = (iKeyRule == HASHMAP_UVAR_KEY_USER ? 1 : 0) + (iValRule == HASHMAP_UVAR_VAL_USER ? 1 : 0);
	if( nArg < 1 + nCb ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"%s() expects at least %d argument%s, %d given",
			zFunc,1 + nCb,nCb ? "s" : "",nArg
			);
	}
	if( iValRule == HASHMAP_UVAR_VAL_USER ){
		sxi32 rcCb;
		pValCb = apArg[nArg - nCb];
		rcCb = PH7_CheckCallbackArg(pCtx,pValCb,nArg - nCb + 1,0,FALSE);
		if( rcCb != PH7_OK ){ return rcCb; }
	}
	if( iKeyRule == HASHMAP_UVAR_KEY_USER ){
		sxi32 rcCb;
		pKeyCb = apArg[nArg - 1];
		rcCb = PH7_CheckCallbackArg(pCtx,pKeyCb,nArg,0,FALSE);
		if( rcCb != PH7_OK ){ return rcCb; }
	}
	if( iKeyRule == HASHMAP_UVAR_KEY_EXACT ){
		/* php's key-hash pair checks every array up front, and with nothing to
		 * compare against answers the first as it stands. The merge members
		 * below do neither: php sorts each operand as it type-checks it, so an
		 * earlier array is sorted (and converted, or called back on) before a
		 * later non-array is refused, and a lone array is still sorted and
		 * walked. */
		if( !ph7_value_is_array(apArg[0]) ){
			return HashmapUVarNotArray(pCtx,zFunc,0,apArg[0]);
		}
		for( i = 1 ; i < nArg - nCb ; i++ ){
			if( !ph7_value_is_array(apArg[i]) ){
				return HashmapUVarNotArray(pCtx,zFunc,i,apArg[i]);
			}
		}
		if( nArg == 1 + nCb ){
			ph7_result_value(pCtx,apArg[0]);
			return PH7_OK;
		}
	}
	/* Create the result array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	if( iKeyRule == HASHMAP_UVAR_KEY_EXACT ){
		/* php's key-hash pair: no list, no sort, $array1 in its own order. */
		ph7_hashmap *pSrc = (ph7_hashmap *)apArg[0]->x.pOther;
		ph7_hashmap_node *pEntry = pSrc->pFirst;
		sxu32 n = pSrc->nEntry;
		while( n > 0 && pEntry ){
			int bDrop = 0;
			for( i = 1 ; i < nArg - nCb ; i++ ){
				ph7_hashmap *pMap = (ph7_hashmap *)apArg[i]->x.pOther;
				int bFound = 0;
				sxi32 rc = HashmapUVarFindByKey(pCtx,pMap,pEntry,iValRule,pValCb,&bFound);
				if( rc != SXRET_OK ){
					/* A comparison raised (a throwing callback, a not-stringable
					 * value): abandon the builtin before any spurious insertion. */
					return rc;
				}
				if( bIntersect ){
					if( !bFound ){
						bDrop = 1;
						break;
					}
				}else if( bFound ){
					bDrop = 1;
					break;
				}
			}
			if( !bDrop ){
				HashmapInsertNode((ph7_hashmap *)pArray->x.pOther,pEntry,TRUE);
			}
			pEntry = pEntry->pPrev; /* Reverse link */
			n--;
		}
		ph7_result_value(pCtx,pArray);
		return PH7_OK;
	}
	{
		ph7_vm *pVm = pCtx->pVm;
		HashmapUVarList *aList;
		HashmapUVarCmp sKeyCmp,sDataCmp;
		sxi32 rcLatch = SXRET_OK;
		unsigned char *aKeep = 0;
		int nList = nArg - nCb;
		/* php's three behaviours in this family's vocabulary: NORMAL matches on
		 * the VALUE alone and sorts every list by it; ASSOC and KEY match on the
		 * KEY and sort by that, ASSOC then asking the VALUE of a key-matched
		 * pair and KEY not asking at all. */
		int bAssoc = ( iKeyRule != HASHMAP_UVAR_KEY_ANY );
		int bKeyOnly = ( iValRule == HASHMAP_UVAR_VAL_NONE );
		int iLast = 1,c = 1;
		sxu32 j;
		ph7_hashmap_node *pNode;
		/* php's compare_deprecation_thrown, cleared by the merge members only:
		 * the key-hash pair above never raises it (see PH7_HashmapUserCmp) */
		pVm->bCmpBoolRaised = 0;
		sKeyCmp.pCtx = pCtx;
		sKeyCmp.pCb = ( iKeyRule == HASHMAP_UVAR_KEY_USER ) ? pKeyCb : 0;
		sKeyCmp.bKey = 1;
		sKeyCmp.bOrder = 0;
		sKeyCmp.pRc = &rcLatch;
		sDataCmp.pCtx = pCtx;
		sDataCmp.pCb = ( iValRule == HASHMAP_UVAR_VAL_USER ) ? pValCb : 0;
		sDataCmp.bKey = 0;
		sDataCmp.bOrder = ( iValRule == HASHMAP_UVAR_VAL_STRCMP );
		sDataCmp.pRc = &rcLatch;
		aList = (HashmapUVarList *)SyMemBackendAlloc(&pVm->sAllocator,(sxu32)nList * sizeof(HashmapUVarList));
		if( aList == 0 ){
			ph7_result_value(pCtx,pArray);
			return PH7_OK;
		}
		SyZero(aList,(sxu32)nList * sizeof(HashmapUVarList));
		/* Flatten and sort every operand, php's "create and sort list with
		 * pointers to the hash buckets" pass. */
		for( i = 0 ; i < nList ; i++ ){
			ph7_hashmap *pMap;
			sxu32 n;
			if( !ph7_value_is_array(apArg[i]) ){
				HashmapUVarRelease(pVm,aList,nList);
				return HashmapUVarNotArray(pCtx,zFunc,i,apArg[i]);
			}
			pMap = (ph7_hashmap *)apArg[i]->x.pOther;
			n = pMap->nEntry;
			pMap->iRef++; /* Lent for the duration: see the note above */
			aList[i].pMap = pMap;
			if( n > 0 ){
				aList[i].aEnt = (HashmapSortEnt *)SyMemBackendAlloc(&pVm->sAllocator,n * sizeof(HashmapSortEnt));
				if( aList[i].aEnt == 0 ){
					HashmapUVarRelease(pVm,aList,nList);
					ph7_result_value(pCtx,pArray);
					return PH7_OK;
				}
				j = 0;
				for( pNode = pMap->pFirst ; pNode && j < n ; pNode = pNode->pPrev ){
					aList[i].aEnt[j].pNode = pNode;
					aList[i].aEnt[j].nOrd = j;
					j++;
				}
				aList[i].nEntry = j;
			}
			PH7_HashmapSortEntVector(aList[i].aEnt,aList[i].nEntry,HashmapUVarCmpNode,
				bAssoc ? (void *)&sKeyCmp : (void *)&sDataCmp);
			if( rcLatch != SXRET_OK ){
				goto uvar_done;
			}
		}
		/* Every entry of $array1 is kept until the merge drops it, which is
		 * php's "copy the argument array, then delete from it". */
		aKeep = (unsigned char *)SyMemBackendAlloc(&pVm->sAllocator,
			( aList[0].nEntry > 0 ? aList[0].nEntry : 1 ) * sizeof(unsigned char));
		if( aKeep == 0 ){
			HashmapUVarRelease(pVm,aList,nList);
			ph7_result_value(pCtx,pArray);
			return PH7_OK;
		}
		for( j = 0 ; j < aList[0].nEntry ; j++ ){
			aKeep[j] = 1;
		}
		if( !bIntersect ){
			/* php's php_array_diff() merge: walk $array1's sorted list and drop
			 * every entry one of the others holds. */
			while( aList[0].iCur < aList[0].nEntry ){
				sxu32 iScan = 0;
				c = 1;
				for( i = 1 ; i < nList ; i++ ){
					if( !bAssoc ){
						while( aList[i].iCur < aList[i].nEntry
						    && ( c = HashmapUVarCmpNode(aList[0].aEnt[aList[0].iCur].pNode,
						                                aList[i].aEnt[aList[i].iCur].pNode,&sDataCmp) ) > 0 ){
							aList[i].iCur++;
						}
					}else{
						/* php scans this one from the list's HEAD every time and
						 * never advances the cursor: the keys are unique, so the
						 * scan stops on the equal one or on nothing at all. */
						iScan = aList[i].iCur;
						while( iScan < aList[i].nEntry
						    && ( c = HashmapUVarCmpNode(aList[0].aEnt[aList[0].iCur].pNode,
						                                aList[i].aEnt[iScan].pNode,&sKeyCmp) ) != 0 ){
							iScan++;
						}
					}
					if( rcLatch != SXRET_OK ){
						goto uvar_done;
					}
					if( c == 0 ){
						if( !bAssoc ){
							if( aList[i].iCur < aList[i].nEntry ){
								aList[i].iCur++;
							}
							break;
						}else if( !bKeyOnly ){
							if( iScan < aList[i].nEntry ){
								sxi32 cData = HashmapUVarCmpNode(aList[0].aEnt[aList[0].iCur].pNode,
									aList[i].aEnt[iScan].pNode,&sDataCmp);
								if( rcLatch != SXRET_OK ){
									goto uvar_done;
								}
								if( cData != 0 ){
									c = -1; /* the key matched and the value did not */
								}else{
									break;
								}
							}
						}else{
							break; /* the key alone decides */
						}
					}
				}
				if( c == 0 ){
					/* In one of the others: drop it and the run the sort placed
					 * alongside it. */
					for(;;){
						aKeep[aList[0].aEnt[aList[0].iCur].nOrd] = 0;
						aList[0].iCur++;
						if( aList[0].iCur >= aList[0].nEntry ){
							goto uvar_done;
						}
						if( bAssoc ){
							break; /* keys are unique: there is no run */
						}else{
							sxi32 cRun = HashmapUVarCmpNode(aList[0].aEnt[aList[0].iCur - 1].pNode,
								aList[0].aEnt[aList[0].iCur].pNode,&sDataCmp);
							if( rcLatch != SXRET_OK ){
								goto uvar_done;
							}
							if( cRun ){
								break;
							}
						}
					}
				}else{
					/* In none of them: keep it, and skip its run. */
					for(;;){
						aList[0].iCur++;
						if( aList[0].iCur >= aList[0].nEntry ){
							goto uvar_done;
						}
						if( bAssoc ){
							break;
						}else{
							sxi32 cRun = HashmapUVarCmpNode(aList[0].aEnt[aList[0].iCur - 1].pNode,
								aList[0].aEnt[aList[0].iCur].pNode,&sDataCmp);
							if( rcLatch != SXRET_OK ){
								goto uvar_done;
							}
							if( cRun ){
								break;
							}
						}
					}
				}
			}
		}else{
			/* php's php_array_intersect() merge: every list advances in step and
			 * an entry survives only where all of them meet. Its `c` starts at 0
			 * and is carried across entries: a lone array is "in all of them". */
			c = 0;
			while( aList[0].iCur < aList[0].nEntry ){
				/* php holds ONE live comparison callback and swaps it as the
				 * merge alternates between key and value, restoring the key one
				 * only where the value comparison answered UNEQUAL. So after a
				 * key-and-value match, the NEXT operand's KEY comparison is made
				 * with the VALUE callback -- array_uintersect_uassoc() hands the
				 * value callback a pair of KEYS, and it is the only member that
				 * can: the diff side leaves the loop there and every other member
				 * has at most one user callback. Reproduced, not tidied: it is
				 * what php 8.5 does and a counting callback can see it. */
				if( iKeyRule == HASHMAP_UVAR_KEY_USER ){
					sKeyCmp.pCb = pKeyCb;
				}
				for( i = 1 ; i < nList ; i++ ){
					iLast = i;
					while( aList[i].iCur < aList[i].nEntry
					    && ( c = HashmapUVarCmpNode(aList[0].aEnt[aList[0].iCur].pNode,
					                                aList[i].aEnt[aList[i].iCur].pNode,
					                                bAssoc ? &sKeyCmp : &sDataCmp) ) > 0 ){
						aList[i].iCur++;
					}
					if( rcLatch != SXRET_OK ){
						goto uvar_done;
					}
					if( bAssoc && !bKeyOnly && c == 0 && aList[i].iCur < aList[i].nEntry ){
						sxi32 cData;
						if( iValRule == HASHMAP_UVAR_VAL_USER ){
							sKeyCmp.pCb = pValCb; /* php's live callback, see above */
						}
						cData = HashmapUVarCmpNode(aList[0].aEnt[aList[0].iCur].pNode,
							aList[i].aEnt[aList[i].iCur].pNode,&sDataCmp);
						if( rcLatch != SXRET_OK ){
							goto uvar_done;
						}
						if( cData != 0 ){
							c = 1; /* the key met and the value did not */
							if( iKeyRule == HASHMAP_UVAR_KEY_USER ){
								sKeyCmp.pCb = pKeyCb;
							}
						}
					}
					if( aList[i].iCur >= aList[i].nEntry ){
						/* This operand is spent: nothing left of $array1 can be
						 * in it, so none of the rest survives either. */
						while( aList[0].iCur < aList[0].nEntry ){
							aKeep[aList[0].aEnt[aList[0].iCur].nOrd] = 0;
							aList[0].iCur++;
						}
						goto uvar_done;
					}
					if( c ){
						break;
					}
					aList[i].iCur++;
				}
				if( c ){
					/* Not in all of them: drop it, and every entry that orders
					 * BELOW the one the operand stopped on. */
					for(;;){
						aKeep[aList[0].aEnt[aList[0].iCur].nOrd] = 0;
						aList[0].iCur++;
						if( aList[0].iCur >= aList[0].nEntry ){
							goto uvar_done;
						}
						if( bAssoc ){
							break;
						}else{
							sxi32 cRun = HashmapUVarCmpNode(aList[0].aEnt[aList[0].iCur].pNode,
								aList[iLast].aEnt[aList[iLast].iCur].pNode,&sDataCmp);
							if( rcLatch != SXRET_OK ){
								goto uvar_done;
							}
							if( cRun >= 0 ){
								break;
							}
						}
					}
				}else{
					/* In all of them: keep it, and skip its run. */
					for(;;){
						aList[0].iCur++;
						if( aList[0].iCur >= aList[0].nEntry ){
							goto uvar_done;
						}
						if( bAssoc ){
							break;
						}else{
							sxi32 cRun = HashmapUVarCmpNode(aList[0].aEnt[aList[0].iCur - 1].pNode,
								aList[0].aEnt[aList[0].iCur].pNode,&sDataCmp);
							if( rcLatch != SXRET_OK ){
								goto uvar_done;
							}
							if( cRun ){
								break;
							}
						}
					}
				}
			}
		}
uvar_done:
		if( rcLatch == SXRET_OK ){
			/* php answers in $array1's own order, which is the order the drop
			 * flags are indexed in. */
			j = 0;
			for( pNode = aList[0].pMap->pFirst ; pNode && j < aList[0].nEntry ; pNode = pNode->pPrev ){
				if( aKeep[j] ){
					HashmapInsertNode((ph7_hashmap *)pArray->x.pOther,pNode,TRUE);
				}
				j++;
			}
		}
		if( aKeep ){
			SyMemBackendFree(&pVm->sAllocator,(void *)aKeep);
		}
		HashmapUVarRelease(pVm,aList,nList);
		if( rcLatch != SXRET_OK ){
			return rcLatch;
		}
	}
	/* Return the freshly created array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array array_udiff(array $array1,array $array2,...,$callback)
 *  Computes the difference of arrays by using a callback function for data comparison.
 * Parameters
 *  $array1
 *    The array to compare from
 *  $array2
 *    An array to compare against
 *  $...
 *   More arrays to compare against.
 * $callback
 *  The callback comparison function.
 *  The comparison function must return an integer less than, equal to, or greater than zero
 *  if the first argument is considered to be respectively less than, equal to, or greater
 *  than the second.
 *     int callback ( mixed $a, mixed $b )
 * Return
 *  Returns an array containing all the entries from array1 that
 *  are not present in any of the other arrays.
 */
PH7_PRIVATE int ph7_hashmap_udiff(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return HashmapUVariant(pCtx,nArg,apArg,"array_udiff",FALSE,HASHMAP_UVAR_KEY_ANY,HASHMAP_UVAR_VAL_USER);
}
/*
 * array array_diff_assoc(array $array1,array $array2,...)
 *  Computes the difference of arrays with additional index check.
 * Parameters
 *  $array1
 *    The array to compare from
 *  $array2
 *    An array to compare against
 *  $...
 *   More arrays to compare against
 * Return
 *  Returns an array containing all the entries from array1 that
 *  are not present in any of the other arrays.
 */
PH7_PRIVATE int ph7_hashmap_diff_assoc(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap_node *pN1,*pN2,*pEntry;
	ph7_hashmap *pSrc,*pMap;
	ph7_value *pArray;
	ph7_value *pVal;
	sxi32 rc;
	sxu32 n;
	int i;
	/* Ensure the argument list is valid, emitting the same errors PHP
	 * would produce. This makes behaviour predictable and allows the
	 * accompanying integration tests to pass. */
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_diff_assoc() expects at least 1 argument, %d given",
			nArg
			);
	}
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_diff_assoc(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	for(i = 1 ; i < nArg ; i++){
		if( !ph7_value_is_array(apArg[i]) ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_diff_assoc(): Argument #%d must be of type array, %s given",
				i + 1,
				VmValueGivenName(apArg[i],zGiven,sizeof(zGiven))
				);
		}
	}
	if( nArg == 1 ){
		/* Return the first array since we cannot perform a diff */
		ph7_result_value(pCtx,apArg[0]);
		return PH7_OK;
	}
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Point to the internal representation of the source hashmap */
	pSrc = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Perform the diff */
	pEntry = pSrc->pFirst;
	n = pSrc->nEntry;
	pN1 = pN2 = 0;
	for(;;){
		int keep;
		if( n < 1 ){
			break;
		}
		/* assume the element should be kept until we find a match */
		keep = 1;
		for( i = 1 ; i < nArg ; i++ ){
			/* all arguments have been validated already, so cast directly */
			pMap = (ph7_hashmap *)apArg[i]->x.pOther;
			/* Perform a key lookup first */
			if( pEntry->iType == HASHMAP_INT_NODE ){
				rc = HashmapLookupIntKey(pMap,pEntry->xKey.iKey,&pN1);
			}else{
				rc = HashmapLookupBlobKey(pMap,SyBlobData(&pEntry->xKey.sKey),SyBlobLength(&pEntry->xKey.sKey),&pN1);
			}
			if( rc != SXRET_OK ){
				/* this array does not contain the key, continue checking others */
				continue;
			}
			/* key exists; check that value stored in the matching node is equal */
			pVal = HashmapExtractNodeValue(pEntry);
			if( pVal ){
				/* directly compare with value at pN1 rather than searching again */
				ph7_value *pVal2 = HashmapExtractNodeValue(pN1);
				if( pVal2 ){
					sxi32 rcStr;
					/* php compares the two values as (string)$a === (string)$b
					 * (HashmapValueStrEq, which works on copies — these are LIVE
					 * array elements). It converts LAZILY, only for a key that
					 * matched, so a not-stringable object under a key nobody else
					 * has never throws. */
					int bEq = HashmapValueStrEq(pVal,pVal2,/*bUserVisible*/1,&rcStr);
					if( rcStr != SXRET_OK ){
						pCtx->nThrowRc = rcStr;
						return rcStr;
					}
					if( bEq ){
						/* identical key+value found in one of the arrays => drop it */
						keep = 0;
						break;
					}
				}
			}
		}
		if( keep ){
			/* Perform the insertion */
			HashmapInsertNode((ph7_hashmap *)pArray->x.pOther,pEntry,TRUE);
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
		n--;
	}
	/* Return the freshly created array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array array_diff_uassoc(array $array1,array $array2,...,callback $key_compare_func)
 *  Computes the difference of arrays with additional index check which is performed
 *  by a user supplied callback function.
 * Parameters
 *  $array1
 *    The array to compare from
 *  $array2
 *    An array to compare against
 *  $...
 *   More arrays to compare against.
 *  $key_compare_func
 *   Callback function to use. The callback function must return an integer
 *   less than, equal to, or greater than zero if the first argument is considered
 *   to be respectively less than, equal to, or greater than the second.
 * Return
 *  Returns an array containing all the entries from array1 that
 *  are not present in any of the other arrays.
 */
PH7_PRIVATE int ph7_hashmap_diff_uassoc(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return HashmapUVariant(pCtx,nArg,apArg,"array_diff_uassoc",FALSE,HASHMAP_UVAR_KEY_USER,HASHMAP_UVAR_VAL_STRING);
}
/*
 * array array_diff_key(array $array1 ,array $array2,...)
 *  Computes the difference of arrays using keys for comparison.
 * Parameters
 *  $array1
 *    The array to compare from
 *  $array2
 *    An array to compare against
 *  $...
 *   More arrays to compare against
 * Return
 *  Returns an array containing all the entries from array1 whose keys are not present
 *  in any of the other arrays.
 * Note that NULL is returned on failure.
 */
PH7_PRIVATE int ph7_hashmap_diff_key(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap_node *pEntry;
	ph7_hashmap *pSrc,*pMap;
	ph7_value *pArray;
	sxi32 rc;
	sxu32 n;
	int i;
	/* Validate arguments to mirror PHP behaviour. Previously invalid inputs
	 * would quietly return NULL which is inconsistent with other hashmap
	 * helpers. */
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_diff_key() expects at least 1 argument, %d given",
			nArg
			);
	}
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_diff_key(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	for(i = 1 ; i < nArg ; i++){
		if( !ph7_value_is_array(apArg[i]) ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_diff_key(): Argument #%d must be of type array, %s given",
				i + 1,
				VmValueGivenName(apArg[i],zGiven,sizeof(zGiven))
				);
		}
	}
	if( nArg == 1 ){
		/* Return the first array since we cannot perform a diff */
		ph7_result_value(pCtx,apArg[0]);
		return PH7_OK;
	}
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Point to the internal representation of the main hashmap */
	pSrc = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Perfrom the diff */
	pEntry = pSrc->pFirst;
	n = pSrc->nEntry;
	for(;;){
		if( n < 1 ){
			break;
		}
		for( i = 1 ; i < nArg ; i++ ){
			if( !ph7_value_is_array(apArg[i])) {
				/* ignore */
				continue;
			}
			pMap = (ph7_hashmap *)apArg[i]->x.pOther;
			if( pEntry->iType == HASHMAP_BLOB_NODE ){
				SyBlob *pKey = &pEntry->xKey.sKey;
				/* Blob lookup */
				rc = HashmapLookupBlobKey(pMap,SyBlobData(pKey),SyBlobLength(pKey),0);
			}else{
				/* Int lookup */
				rc = HashmapLookupIntKey(pMap,pEntry->xKey.iKey,0);
			}
			if( rc == SXRET_OK ){
				/* Key exists,break immediately */
				break;
			}
		}
		if( i >= nArg ){
			/* Perform the insertion */
			HashmapInsertNode((ph7_hashmap *)pArray->x.pOther,pEntry,TRUE);
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
		n--;
	}
	/* Return the freshly created array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array array_intersect(array $array1 ,array $array2,...)
 *  Computes the intersection of arrays.
 * Parameters
 *  $array1
 *    The array to compare from
 *  $array2
 *    An array to compare against
 *  $...
 *   More arrays to compare against
 * Return
 *  Returns an array containing all of the values in array1 whose values exist
 *  in all of the parameters.
 * Throws ArgumentCountError if no arguments are given.
 * Throws TypeError if any argument is not an array.
 */
PH7_PRIVATE int ph7_hashmap_intersect(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	/* php's php_array_intersect(): every operand sorted by string order, then
	 * merged. Its comparison renders a non-string on EVERY call, so the
	 * number of "Array to string conversion" warnings, and of __toString()
	 * calls, is the sort's and the merge's comparison count -- the engine the
	 * callback members share reproduces both. */
	return HashmapUVariant(pCtx,nArg,apArg,"array_intersect",TRUE,
		HASHMAP_UVAR_KEY_ANY,HASHMAP_UVAR_VAL_STRCMP);
}
/*
 * array array_intersect_assoc(array $array1 ,array $array2,...)
 *  Computes the intersection of arrays with additional index check.
 * Parameters
 *  $array1
 *    The array to compare from
 *  $array2
 *    An array to compare against
 *  $...
 *   More arrays to compare against
 * Return
 *  Returns an array containing all the values of array1 that are present
 *  in all the arguments, with matching keys.
 */
PH7_PRIVATE int ph7_hashmap_intersect_assoc(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap_node *pEntry,*pN1,*pN2;
	ph7_hashmap *pSrc,*pMap;
	ph7_value *pArray;
	ph7_value *pVal;
	sxi32 rc;
	sxu32 n;
	int i;
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_intersect_assoc() expects at least 1 argument, %d given",
			nArg
			);
	}
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_intersect_assoc(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	for( i = 1 ; i < nArg ; i++ ){
		if( !ph7_value_is_array(apArg[i]) ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_intersect_assoc(): Argument #%d must be of type array, %s given",
				i + 1,
				VmValueGivenName(apArg[i],zGiven,sizeof(zGiven))
				);
		}
	}
	if( nArg == 1 ){
		/* Return the first array since we cannot perform an intersection */
		ph7_result_value(pCtx,apArg[0]);
		return PH7_OK;
	}
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Point to the internal representation of the source hashmap */
	pSrc = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Perform the intersection */
	pEntry = pSrc->pFirst;
	n = pSrc->nEntry;
	pN1 = pN2 = 0; /* cc warning */
	for(;;){
		if( n < 1 ){
			break;
		}
		/* Extract the node value */
		pVal = HashmapExtractNodeValue(pEntry);
		if( pVal ){
			for( i = 1 ; i < nArg ; i++ ){
				/* Point to the internal representation of the hashmap */
				pMap = (ph7_hashmap *)apArg[i]->x.pOther;
				/* Perform a key lookup first */
				if( pEntry->iType == HASHMAP_INT_NODE ){
					rc = HashmapLookupIntKey(pMap,pEntry->xKey.iKey,&pN1);
				}else{
					rc = HashmapLookupBlobKey(pMap,SyBlobData(&pEntry->xKey.sKey),SyBlobLength(&pEntry->xKey.sKey),&pN1);
				}
				if( rc != SXRET_OK ){
					/* No such key,break immediately */
					break;
				}
				/* The key matched, so compare THAT node's value — php compares
				 * (string)$a === (string)$b here (HashmapValueStrEq), and lazily:
				 * a key that matched nowhere never coerces anything. Scanning the
				 * whole map for an equal value and then demanding it be the
				 * key-matched node answered the same question the long way. */
				{
					ph7_value *pVal2 = HashmapExtractNodeValue(pN1);
					sxi32 rcStr = SXRET_OK;
					int bEq = pVal2 != 0 && HashmapValueStrEq(pVal,pVal2,/*bUserVisible*/1,&rcStr);
					if( rcStr != SXRET_OK ){
						pCtx->nThrowRc = rcStr;
						return rcStr;
					}
					if( !bEq ){
						/* Value does not exist */
						break;
					}
				}
			}
			if( i >= nArg ){
				/* Perform the insertion */
				HashmapInsertNode((ph7_hashmap *)pArray->x.pOther,pEntry,TRUE);
			}
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
		n--;
	}
	/* Return the freshly created array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array array_intersect_key(array $array1 ,...)
 *  Computes the intersection of arrays using keys for comparison.
 * Parameters
 *  $array1
 *    The array to compare from
 *  $...
 *   More arrays to compare against
 * Return
 *  Returns an associative array containing all the entries of array1 which
 *  have keys that are present in all arguments.
 * Note that NULL is returned on failure.
 */
PH7_PRIVATE int ph7_hashmap_intersect_key(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap_node *pEntry;
	ph7_hashmap *pSrc,*pMap;
	ph7_value *pArray;
	sxi32 rc;
	sxu32 n;
	int i;
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_intersect_key() expects at least 1 argument, %d given",
			nArg
			);
	}
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_intersect_key(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	for( i = 1 ; i < nArg ; i++ ){
		if( !ph7_value_is_array(apArg[i]) ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_intersect_key(): Argument #%d must be of type array, %s given",
				i + 1,
				VmValueGivenName(apArg[i],zGiven,sizeof(zGiven))
				);
		}
	}
	if( nArg == 1 ){
		/* Return the first array since we cannot perform an intersection */
		ph7_result_value(pCtx,apArg[0]);
		return PH7_OK;
	}
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Point to the internal representation of the main hashmap */
	pSrc = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Perform the intersection */
	pEntry = pSrc->pFirst;
	n = pSrc->nEntry;
	for(;;){
		if( n < 1 ){
			break;
		}
		for( i = 1 ; i < nArg ; i++ ){
			pMap = (ph7_hashmap *)apArg[i]->x.pOther;
			if( pEntry->iType == HASHMAP_BLOB_NODE ){
				SyBlob *pKey = &pEntry->xKey.sKey;
				/* Blob lookup */
				rc = HashmapLookupBlobKey(pMap,SyBlobData(pKey),SyBlobLength(pKey),0);
			}else{
				/* Int key */
				rc = HashmapLookupIntKey(pMap,pEntry->xKey.iKey,0);
			}
			if( rc != SXRET_OK ){
				/* Key does not exist, break immediately */
				break;
			}
		}
		if( i >= nArg ){
			/* Perform the insertion */
			HashmapInsertNode((ph7_hashmap *)pArray->x.pOther,pEntry,TRUE);
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
		n--;
	}
	/* Return the freshly created array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array array_uintersect(array $array1 ,array $array2,...,$callback)
 *  Computes the intersection of arrays.
 * Parameters
 *  $array1
 *    The array to compare from
 *  $array2
 *    An array to compare against
 *  $...
 *   More arrays to compare against
 * $callback
 *  The callback comparison function.
 *  The comparison function must return an integer less than, equal to, or greater than zero
 *  if the first argument is considered to be respectively less than, equal to, or greater
 *  than the second.
 *     int callback ( mixed $a, mixed $b )
 * Return
 *  Returns an array containing all of the values in array1 whose values exist
 *  in all of the parameters. .
 * Note that NULL is returned on failure.
 */
PH7_PRIVATE int ph7_hashmap_uintersect(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return HashmapUVariant(pCtx,nArg,apArg,"array_uintersect",TRUE,HASHMAP_UVAR_KEY_ANY,HASHMAP_UVAR_VAL_USER);
}
/*
 * array array_diff_ukey(array $array,array $array2,...,callable $key_compare_func)
 *  Computes the difference of arrays using a callback function on the keys
 *  for comparison. Values are not consulted.
 */
PH7_PRIVATE int ph7_hashmap_diff_ukey(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return HashmapUVariant(pCtx,nArg,apArg,"array_diff_ukey",FALSE,HASHMAP_UVAR_KEY_USER,HASHMAP_UVAR_VAL_NONE);
}
/*
 * array array_intersect_ukey(array $array,array $array2,...,callable $key_compare_func)
 *  Computes the intersection of arrays using a callback function on the keys
 *  for comparison. Values are not consulted.
 */
PH7_PRIVATE int ph7_hashmap_intersect_ukey(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return HashmapUVariant(pCtx,nArg,apArg,"array_intersect_ukey",TRUE,HASHMAP_UVAR_KEY_USER,HASHMAP_UVAR_VAL_NONE);
}
/*
 * array array_udiff_assoc(array $array,array $array2,...,callable $value_compare_func)
 *  Computes the difference of arrays with additional index check: the keys take
 *  php's array-key identity, the values the user callback.
 */
PH7_PRIVATE int ph7_hashmap_udiff_assoc(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return HashmapUVariant(pCtx,nArg,apArg,"array_udiff_assoc",FALSE,HASHMAP_UVAR_KEY_EXACT,HASHMAP_UVAR_VAL_USER);
}
/*
 * array array_uintersect_assoc(array $array,array $array2,...,callable $value_compare_func)
 *  Computes the intersection of arrays with additional index check: the keys
 *  take php's array-key identity, the values the user callback.
 */
PH7_PRIVATE int ph7_hashmap_uintersect_assoc(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return HashmapUVariant(pCtx,nArg,apArg,"array_uintersect_assoc",TRUE,HASHMAP_UVAR_KEY_EXACT,HASHMAP_UVAR_VAL_USER);
}
/*
 * array array_udiff_uassoc(array $array,array $array2,...,
 *                          callable $value_compare_func,callable $key_compare_func)
 *  Computes the difference of arrays with additional index check: keys AND
 *  values each take their own user callback.
 */
PH7_PRIVATE int ph7_hashmap_udiff_uassoc(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return HashmapUVariant(pCtx,nArg,apArg,"array_udiff_uassoc",FALSE,HASHMAP_UVAR_KEY_USER,HASHMAP_UVAR_VAL_USER);
}
/*
 * array array_uintersect_uassoc(array $array,array $array2,...,
 *                               callable $value_compare_func,callable $key_compare_func)
 *  Computes the intersection of arrays with additional index check: keys AND
 *  values each take their own user callback.
 */
PH7_PRIVATE int ph7_hashmap_uintersect_uassoc(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return HashmapUVariant(pCtx,nArg,apArg,"array_uintersect_uassoc",TRUE,HASHMAP_UVAR_KEY_USER,HASHMAP_UVAR_VAL_USER);
}
/*
 * array array_intersect_uassoc(array $array,array $array2,...,callable $key_compare_func)
 *  Computes the intersection of arrays with additional index check: the keys
 *  take the user callback, the values php's (string)$a === (string)$b.
 */
PH7_PRIVATE int ph7_hashmap_intersect_uassoc(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return HashmapUVariant(pCtx,nArg,apArg,"array_intersect_uassoc",TRUE,HASHMAP_UVAR_KEY_USER,HASHMAP_UVAR_VAL_STRING);
}
/*
 * array array_fill(int $start_index,int $num,var $value)
 *  Fill an array with values.
 * Parameters
 *  $start_index
 *    The first index of the returned array.
 *  $num
 *   Number of elements to insert.
 *  $value
 *    Value to use for filling.
 * Return
 *  The filled array or null on failure.
 */
PH7_PRIVATE int ph7_hashmap_fill(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_value *pArray;
	int i,nEntry;
	sxi64 iStart;

	/* PHP enforces argument count and type checks. */
	if( nArg != 3 ){
		/* wrong number of arguments -> ArgumentCountError */
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_fill() expects exactly 3 arguments, %d given",
			nArg
			);
	}

	/* Argument #1: start index must be convertible to int.  Accept booleans,
	 * floats, and numeric strings (including those with decimal point) by
	 * allowing them through the conversion.  Only arrays, objects, resources
	 * and NULLs are rejected outright. */
	if( ph7_value_is_array(apArg[0]) || ph7_value_is_object(apArg[0]) ||
		ph7_value_is_resource(apArg[0]) || ph7_value_is_null(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_fill(): Argument #1 ($start_index) must be of type int, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	if( ph7_value_is_string(apArg[0]) ){
		int len;
		sxu8 bReal = FALSE;
		const char *zStr = ph7_value_to_string(apArg[0], &len);
		if( SyStrIsNumeric(zStr, len, &bReal, 0) != SXRET_OK ){
			/* Non‑numeric string is an error. */
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_fill(): Argument #1 ($start_index) must be of type int, string given"
				);
		}
	}

	/* Argument #2: count must be convertible to non-negative int.  Allow booleans,
	 * floats and numeric strings; reject arrays, objects, resources and NULL. */
	if( ph7_value_is_array(apArg[1]) || ph7_value_is_object(apArg[1]) ||
		ph7_value_is_resource(apArg[1]) || ph7_value_is_null(apArg[1]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_fill(): Argument #2 ($count) must be of type int, %s given",
			VmValueGivenName(apArg[1],zGiven,sizeof(zGiven))
			);
	}
	if( ph7_value_is_string(apArg[1]) ){
		int len;
		sxu8 bReal = FALSE;
		const char *zStr = ph7_value_to_string(apArg[1], &len);
		if( SyStrIsNumeric(zStr, len, &bReal, 0) != SXRET_OK ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_fill(): Argument #2 ($count) must be of type int, string given"
				);
		}
	}
	/* Booleans and WHOLE floats are accepted and converted by ph7_value_to_int
	 * below; anything an int cannot hold — a fraction, an out-of-range magnitude,
	 * a float-string — is refused by the aBuiltinSig[] `int` screen before this
	 * routine runs (VmEnforceBuiltinArgTypes), in php's own ZPP wording. */

	/* Total number of entries to insert. Read as 64-bit FIRST: the old 32-bit
	 * read truncated array_fill(0, PHP_INT_MAX, x) to -1 and reported the
	 * negative-count message where php says "is too large". */
	sxi64 nEntry64 = ph7_value_to_int64(apArg[1]);
	/* Reject negative counts with a ValueError like PHP. */
	if( nEntry64 < 0 ){
		return PH7_VmThrowException(pCtx,
			"ValueError",
			"array_fill(): Argument #2 ($count) must be greater than or equal to 0"
			);
	}
	if( nEntry64 > 0x7fffffff ){
		/* php's threshold (probed 8.5.8): count > INT32_MAX is the distinct
		 * "is too large" ValueError; INT32_MAX itself proceeds to allocation
		 * (php then dies on the overflowing allocation, PHL OOMs gracefully). */
		return PH7_VmThrowException(pCtx,
			"ValueError",
			"array_fill(): Argument #2 ($count) is too large"
			);
	}
	nEntry = (int)nEntry64;

	/* If zero elements were requested, return an empty array without allocating */
	if( nEntry == 0 ){
		ph7_result_value(pCtx, ph7_context_new_array(pCtx));
		return PH7_OK;
	}

	/* php refuses up front a run that would pass PHP_INT_MAX (its "next element
	 * is already occupied" Error) rather than wrapping. */
	iStart = ph7_value_to_int64(apArg[0]);
	if( iStart > SXI64_HIGH - nEntry64 + 1 ){
		return PH7_VmThrowArrayNextIndexError(pCtx->pVm);
	}

	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}

	/* PHP 8 fills consecutive integer keys start_index, start_index+1, … even
	 * when start_index is negative (PHP 7 restarted the remaining keys from 0,
	 * so array_fill(-5,3) gave -5,0,1 instead of -5,-4,-3). Assign each key
	 * explicitly rather than relying on automatic (append) indexing. The start
	 * is 64-bit: a 32-bit read turned PHP_INT_MAX into -1. */
	for( i = 0 ; i < nEntry ; i++ ){
		ph7_value sKey;
		sxi32 rc;
		PH7_MemObjInitFromInt(pCtx->pVm,&sKey,iStart + i);
		rc = PH7_HashmapInsert((ph7_hashmap *)pArray->x.pOther,&sKey,apArg[2]);
		PH7_MemObjRelease(&sKey);
		if( rc != SXRET_OK ){
			/* Allocation failure: surface a fatal instead of a partial array */
			return PH7_ContextMemoryError(pCtx);
		}
	}
	/* Return the filled array */
	ph7_result_value(pCtx, pArray);
	return PH7_OK;
}
/*
 * array array_fill_keys(array $input,mixed $value)
 *  Fill an array with values, specifying keys.
 * Parameters
 *  $input
 *   Array of values that will be used as key.
 *  $value
 *    Value to use for filling.
 * Return
 *  The filled array.
 * Throws
 *  ValueError if $input is not an array.
 */
PH7_PRIVATE int ph7_hashmap_fill_keys(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap_node *pEntry;
	ph7_hashmap *pSrc;
	ph7_value *pArray;
	sxu32 n;
	/* PHP enforces exactly 2 arguments. */
	if( nArg != 2 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_fill_keys() expects exactly 2 arguments, %d given",
			nArg
			);
	}
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_fill_keys(): Argument #1 ($keys) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	/* Point to the internal representation of the input hashmap */
	pSrc = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Perform the requested operation. php has its own key rule here and it is
	 * NOT the generic subscript canonicalisation: an INT goes in as an index, and
	 * everything else takes the USER-VISIBLE (string) cast — so 1.5 becomes the
	 * string key "1.5" (PHL made it the index 1), null becomes "" (PHL made it 0),
	 * an array warns "Array to string conversion", and an object with no
	 * __toString() throws php's Error (PHL keyed it under the literal "Object").
	 * The resulting string then re-normalises the usual way, which is what turns
	 * `true` into the index 1. */
	pEntry = pSrc->pFirst;
	for( n = 0 ; n < pSrc->nEntry ; n++ ){
		ph7_value *pKey = HashmapExtractNodeValue(pEntry);
		if( pKey == 0 || (pKey->iFlags & (MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_STRING)) == MEMOBJ_INT
		 || (pKey->iFlags & MEMOBJ_STRING) != 0 ){
			ph7_array_add_elem(pArray,pKey,apArg[1]);
		}else{
			ph7_value sKey;
			sxi32 rcSv;
			/* Coerce a COPY: pKey is a live element of the caller's array. */
			PH7_MemObjInit(pCtx->pVm,&sKey);
			PH7_MemObjLoad(pKey,&sKey);
			rcSv = PH7_ValueToStringUV(pCtx,&sKey,0,0);
			if( rcSv != SXRET_OK ){
				PH7_MemObjRelease(&sKey);
				return rcSv;
			}
			ph7_array_add_elem(pArray,&sKey,apArg[1]);
			PH7_MemObjRelease(&sKey);
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
	}
	/* Return the filled array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array array_combine(array $keys,array $values)
 *  Creates an array by using one array for keys and another for its values.
 * Parameters
 *  $keys
 *    Array of keys to be used.
 * $values
 *   Array of values to be used.
 * Return
 *  Returns the combined array. Otherwise FALSE if the number of elements
 *  for each array isn't equal or if one of the given arguments is
 *  not an array.
 */
PH7_PRIVATE int ph7_hashmap_combine(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap_node *pKe,*pVe;
	ph7_hashmap *pKey,*pValue;
	ph7_value *pArray;
	sxu32 n;
	/* PHP enforces argument count and type checks. */
	if( nArg != 2 ){
		/* wrong number of arguments -> ArgumentCountError */
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_combine() expects exactly 2 arguments, %d given",
			nArg
			);
	}
	/* Validate argument types individually so we can report the correct
	 * argument index in the error message. */
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_combine(): Argument #1 ($keys) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	if( !ph7_value_is_array(apArg[1]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_combine(): Argument #2 ($values) must be of type array, %s given",
			VmValueGivenName(apArg[1],zGiven,sizeof(zGiven))
			);
	}
	/* Point to the internal representation of the input hashmaps */
	pKey   = (ph7_hashmap *)apArg[0]->x.pOther;
	pValue = (ph7_hashmap *)apArg[1]->x.pOther;
	if( pKey->nEntry != pValue->nEntry ){
		/* Length mismatch -> ValueError */
		return PH7_VmThrowException(pCtx,
			"ValueError",
			"array_combine(): Argument #1 ($keys) and argument #2 ($values) must have the same number of elements"
			);
	}
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	pKe = pKey->pFirst;
	pVe = pValue->pFirst;
	for( n = 0 ; n < pKey->nEntry ; n++ ){
		ph7_value *pKeyVal = HashmapExtractNodeValue(pKe);
		ph7_value *pValVal = HashmapExtractNodeValue(pVe);
		/* php's key rule here is array_fill_keys()'s, not the ordinary offset
		 * canonicalisation: an INT goes in as an index and everything else takes
		 * the USER-VISIBLE (string) cast. Floats were already handled that way
		 * (1.5 becomes the key "1.5", not the index 1); null now becomes "" rather
		 * than 0, an array warns "Array to string conversion", and an object with
		 * no __toString() throws php's Error instead of keying under the literal
		 * "Object". The copy matters: the caller's array must not be mutated. */
		ph7_value *pKeyCopy = pKeyVal;
		ph7_value sKeyTmp;
		int bKeyTmp = 0;
		if( pKeyVal && (pKeyVal->iFlags & (MEMOBJ_INT|MEMOBJ_STRING)) == 0 ){
			sxi32 rcSv;
			PH7_MemObjInit(pCtx->pVm,&sKeyTmp);
			PH7_MemObjLoad(pKeyVal,&sKeyTmp);
			bKeyTmp = 1;
			rcSv = PH7_ValueToStringUV(pCtx,&sKeyTmp,0,0);
			if( rcSv != SXRET_OK ){
				PH7_MemObjRelease(&sKeyTmp);
				return rcSv;
			}
			pKeyCopy = &sKeyTmp;
		}
		if( pValVal ){
			/* the VALUE side's element, a reference staying one */
			PH7_HashmapCopyElem((ph7_hashmap *)pArray->x.pOther,pKeyCopy,pVe);
		}
		if( bKeyTmp ){
			PH7_MemObjRelease(&sKeyTmp);
		}
		/* Point to the next entry */
		pKe = pKe->pPrev; /* Reverse link */
		pVe = pVe->pPrev;
	}
	/* Return the filled array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array array_reverse(array $array [,bool $preserve_keys = false ])
 *  Return an array with elements in reverse order.
 * Parameters
 *  $array
 *   The input array.
 *  $preserve_keys (optional)
 *   If set to TRUE keys are preserved.
 * Return
 *  The reversed array.
 */
PH7_PRIVATE int ph7_hashmap_reverse(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap_node *pEntry;
	ph7_hashmap *pSrc;
	ph7_value *pArray;
	int bPreserve;
	sxu32 n;
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_reverse() expects at least 1 argument, %d given",
			nArg
			);
	}
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_reverse(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	bPreserve = FALSE;
	if( nArg > 1 ){
		bPreserve = ph7_value_to_bool(apArg[1]);
	}
	/* Point to the internal representation of the input hashmap */
	pSrc = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Perform the requested operation */
	pEntry = pSrc->pLast;
	for( n = 0 ; n < pSrc->nEntry ; n++ ){
		/* String keys are always preserved; preserve_keys only affects int keys */
		int bKeep = (pEntry->iType == HASHMAP_INT_NODE) ? bPreserve : TRUE;
		HashmapInsertNode((ph7_hashmap *)pArray->x.pOther,pEntry,bKeep);
		/* Point to the previous entry */
		pEntry = pEntry->pNext; /* Reverse link */
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array array_unique(array $array, int $flags = SORT_STRING)
 *  Removes duplicate values from an array.
 * Parameters
 *  $array
 *   The input array.
 *  $flags
 *   The optional second parameter may be used to modify the comparison
 *   behavior using these values:
 *     SORT_REGULAR - compare items normally (don't change types)
 *     SORT_NUMERIC - compare items numerically
 *     SORT_STRING  - compare items as strings
 * Return
 *  The filtered array.
 */
PH7_PRIVATE int ph7_hashmap_unique(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap_node *pEntry;
	ph7_value *pNeedle;
	ph7_hashmap *pSrc;
	ph7_value *pArray;
	int iFlags;
	sxu32 n;
	if( nArg < 1 ){
		/* Missing arguments, throw ArgumentCountError */
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_unique() expects at least 1 argument, 0 given"
			);
	}
	if( nArg > 2 ){
		/* Too many arguments, throw ArgumentCountError */
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_unique() expects at most 2 arguments, %d given",
			nArg
			);
	}
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[0]) ){
		/* Type mismatch, throw TypeError */
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_unique(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	/* php's default is SORT_STRING (2): elements compare as strings. Explicit
	 * flags select numeric / natural / case-insensitive comparison. */
	iFlags = nArg > 1 ? ph7_value_to_int(apArg[1]) : 2 /* SORT_STRING */;
	/* Point to the internal representation of the input hashmap */
	pSrc = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* The string flags coerce their operands user-visibly, and a not-stringable
	 * object raises php's Error inside the comparison, which has no status
	 * channel: the coercion flags the VM (the rail the throwing user-callback
	 * sorts use), so clear it before the walk and report it after. Skipping the
	 * clear leaks the flag into the NEXT comparison-based call, which then calls
	 * every pair equal. */
	pCtx->pVm->iCmpCallbackExc = 0;
	if( iFlags == 2 /* SORT_STRING, php's default */ ){
		/* php's fast path: one pass over a set of the string forms seen so far,
		 * each element rendered ONCE; the first of each form is kept. */
		ph7_value *pSeen = ph7_context_new_array(pCtx);
		ph7_value sStr,sMark;
		if( pSeen == 0 ){
			ph7_result_null(pCtx);
			return PH7_OK;
		}
		PH7_MemObjInitFromBool(pCtx->pVm,&sMark,1);
		pEntry = pSrc->pFirst;
		for( n = 0 ; n < pSrc->nEntry ; n++ ){
			pNeedle = HashmapExtractNodeValue(pEntry);
			if( pNeedle ){
				ph7_hashmap_node *pHit = 0;
				PH7_HashmapFlagString(pCtx->pVm,pNeedle,&sStr);
				if( PH7_HashmapLookup((ph7_hashmap *)pSeen->x.pOther,&sStr,&pHit) != SXRET_OK ){
					ph7_array_add_elem(pSeen,&sStr,&sMark);
					HashmapInsertNode((ph7_hashmap *)pArray->x.pOther,pEntry,TRUE);
				}
				PH7_MemObjRelease(&sStr);
			}
			pEntry = pEntry->pPrev; /* Reverse link */
		}
	}else if( pSrc->nEntry > 0 ){
		/* Every other flag is php's sort-based path: the entries are sorted with
		 * the UNSTABLE comparison, then each run of equal neighbours is walked
		 * against the last one kept, dropping whichever came later in the
		 * source -- with a comparison that is not an ordering (mixed types under
		 * SORT_REGULAR), which neighbours meet is the sort's decision. */
		HashmapSortEnt *aEnt;
		unsigned char *aDrop;
		sxu32 k,iKept;
		sxi32 iCmpFlags = (sxi32)iFlags;
		aEnt = (HashmapSortEnt *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,
			(sxu32)(pSrc->nEntry * (sizeof(HashmapSortEnt) + 1)));
		if( aEnt == 0 ){
			return PH7_ContextMemoryError(pCtx);
		}
		aDrop = (unsigned char *)&aEnt[pSrc->nEntry];
		pEntry = pSrc->pFirst;
		for( n = 0 ; n < pSrc->nEntry ; n++ ){
			aEnt[n].pNode = pEntry;
			aEnt[n].nOrd = n;
			aDrop[n] = 0;
			pEntry = pEntry->pPrev; /* Reverse link */
		}
		PH7_HashmapSortEntVector(aEnt,pSrc->nEntry,PH7_HashmapFlagNodeCmp,&iCmpFlags);
		iKept = 0;
		for( k = 1 ; k < pSrc->nEntry ; k++ ){
			if( PH7_HashmapFlagNodeCmp(aEnt[iKept].pNode,aEnt[k].pNode,&iCmpFlags) != 0 ){
				iKept = k;
			}else if( aEnt[iKept].nOrd > aEnt[k].nOrd ){
				aDrop[aEnt[iKept].nOrd] = 1;
				iKept = k;
			}else{
				aDrop[aEnt[k].nOrd] = 1;
			}
		}
		pEntry = pSrc->pFirst;
		for( n = 0 ; n < pSrc->nEntry ; n++ ){
			if( !aDrop[n] ){
				HashmapInsertNode((ph7_hashmap *)pArray->x.pOther,pEntry,TRUE);
			}
			pEntry = pEntry->pPrev; /* Reverse link */
		}
		SyMemBackendFree(&pCtx->pVm->sAllocator,aEnt);
	}
	if( pCtx->pVm->iCmpCallbackExc ){
		/* A comparison did not return: answer its status, not an array. */
		sxi32 rcExc = pCtx->pVm->iCmpCallbackExc;
		pCtx->pVm->iCmpCallbackExc = 0;
		pCtx->nThrowRc = rcExc;
		return rcExc;
	}
	/* Return the freshly created array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array array_flip(array $input)
 *  Exchanges all keys with their associated values in an array.
 * Parameter
 *  $input
 *   Input array.
 * Return
 *   The flipped array on success or NULL on failure.
 */
PH7_PRIVATE int ph7_hashmap_flip(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap_node *pEntry;
	ph7_hashmap *pSrc;
	ph7_value *pArray;
	ph7_value *pKey;
	ph7_value sVal;
	sxu32 n;

	/* PHP requires exactly one argument */
	if( nArg != 1 ){
		/* Use ArgumentCountError like other array helpers */
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_flip() expects exactly 1 argument, %d given",
			nArg
			);
	}
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[0]) ){
		/* Type mismatch -> TypeError */
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_flip(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	/* Point to the internal representation of the input hashmap */
	pSrc = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Start processing */
	pEntry = pSrc->pFirst;
	for( n = 0 ; n < pSrc->nEntry ; n++ ){
		/* Extract the node value (will become a key in the result) */
		pKey = HashmapExtractNodeValue(pEntry);
		if( pKey ){
			/* NULL values are not valid keys either, PHP emits a warning */
			if( pKey->iFlags & MEMOBJ_NULL ){
				PH7_VmThrowError(pCtx->pVm,0,PH7_CTX_WARNING,
					"array_flip(): Can only flip string and integer values, entry skipped"
					);
			}else if( ((pKey->iFlags & MEMOBJ_INT) && (pKey->iFlags & (MEMOBJ_REAL|MEMOBJ_BOOL)) == 0)
			 || (pKey->iFlags & MEMOBJ_STRING) ){
				/* Only a string or an int becomes a key: a float -- even one
				 * carrying an integer representation, as 3400.0 does -- and a
				 * bool are skipped with the warning, as php skips them. */
				/* Prepare the value for insertion (original key) */
				if( pEntry->iType == HASHMAP_INT_NODE ){
					PH7_MemObjInitFromInt(pSrc->pVm,&sVal,pEntry->xKey.iKey);
				}else{
					SyString sStr;
					SyStringInitFromBuf(&sStr,SyBlobData(&pEntry->xKey.sKey),SyBlobLength(&pEntry->xKey.sKey));
					PH7_MemObjInitFromString(pSrc->pVm,&sVal,&sStr);
				}
				/* Perform the insertion */
				ph7_array_add_elem(pArray,pKey,&sVal);
				/* Safely release the value because each inserted entry
				 * has its own private copy of the value.
				 */
				PH7_MemObjRelease(&sVal);
			}else{
				/* Unsupported value type -> emit warning and skip the entry */
				PH7_VmThrowError(pCtx->pVm,0,PH7_CTX_WARNING,
					"array_flip(): Can only flip string and integer values, entry skipped"
					);
			}
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
	}
	/* Return the freshly created array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * number array_sum(array $array )
 *  Calculate the sum of values in an array.
 * Parameters
 *  $array: The input array.
 * Return
 *  Returns the sum of values as an integer or float.
 */
/*
 * array_sum() and array_product() are php's `+` and `*` FOLDED over the elements
 * from an int identity (0 / 1), and every answer they give follows from that:
 *
 *  - The accumulator promotes to float the moment the int result would not fit,
 *    exactly as the operator does. PH7's two-function split -- a first pass
 *    guessing int-vs-float, then a pure int64 or pure double fold -- had no way
 *    to express this, so the int fold WRAPPED: array_sum([PHP_INT_MAX, 1])
 *    answered PHP_INT_MIN and array_product([PHP_INT_MAX, PHP_INT_MAX, 2])
 *    answered 1.
 *  - Every element is classified on its own. array_product()'s guess looked only
 *    at the FIRST element, so array_product([1, 2.5]) truncated to int(2) and
 *    array_product(["2.5", 2]) to int(4) -- wrong answers on ordinary input.
 *  - A numeric string contributes the number the operator reads from it, through
 *    the engine's ONE string->number conversion (so an integer-shaped digit run
 *    past the int64 range contributes a float, like everywhere else). A
 *    LEADING-numeric string contributes its prefix behind php's unprefixed
 *    `A non-numeric value encountered` warning; array_sum() used to SKIP it, so
 *    array_sum(["3abc", 2]) answered 2 where php answers 5.
 *  - The operands the operator refuses report
 *    `array_sum(): Addition is not supported on type X` (php names the CLASS for
 *    an object). Of those, an array and an object are SKIPPED, while a resource
 *    contributes its id and a string with no numeric prefix at all contributes 0
 *    -- which is why array_product(["abc", 2]) is 0 and array_product([[1], 2])
 *    is 2. array_product() reported none of these at all.
 */
static void HashmapArithFold(ph7_context *pCtx,ph7_hashmap *pMap,int bProduct)
{
	const char *zOp = bProduct ? "Multiplication" : "Addition";
	ph7_hashmap_node *pEntry;
	ph7_value *pObj;
	sxi64 iAcc = bProduct ? 1 : 0;   /* the accumulator while bReal is clear */
	double dAcc = 0;                 /* ... and after it is set */
	int bReal = 0;
	sxu32 n;
	pEntry = pMap->pFirst;
	for( n = 0 ; n < pMap->nEntry ; n++, pEntry = pEntry->pPrev /* Reverse link */ ){
		sxi64 iVal = 0;
		double dVal = 0;
		int bValReal = 0;
		pObj = HashmapExtractNodeValue(pEntry);
		if( pObj == 0 ){
			continue;
		}
		if( pObj->iFlags & MEMOBJ_REAL ){
			dVal = (double)pObj->rVal;
			bValReal = 1;
		}else if( pObj->iFlags & (MEMOBJ_INT|MEMOBJ_BOOL) ){
			iVal = pObj->x.iVal;
		}else if( pObj->iFlags & MEMOBJ_NULL ){
			iVal = 0;  /* php folds null in as 0, in silence */
		}else if( pObj->iFlags & MEMOBJ_STRING ){
			const char *zTail = 0;
			if( !PH7_MemObjStringNumericPrefix(pObj,&zTail) ){
				/* No numeric prefix at all ("abc", ""): the refused operand, folded
				 * in as 0. */
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
					"%s is not supported on type string",zOp);
				iVal = 0;
			}else{
				ph7_value sNum;
				if( !PH7_MemObjStringIsNumeric(pObj) ){
					/* Leading-numeric: php's operator warning, then the prefix. */
					PH7_VmThrowError(pCtx->pVm,0,PH7_CTX_WARNING,
						"A non-numeric value encountered");
				}
				/* Convert a DUPLICATE: PH7_MemObjToNumeric converts in place, and the
				 * element belongs to the caller's array. */
				PH7_MemObjInit(pCtx->pVm,&sNum);
				PH7_MemObjLoad(pObj,&sNum);
				PH7_MemObjToNumeric(&sNum);
				if( sNum.iFlags & MEMOBJ_REAL ){
					dVal = (double)sNum.rVal;
					bValReal = 1;
				}else{
					iVal = sNum.x.iVal;
				}
				PH7_MemObjRelease(&sNum);
			}
		}else if( pObj->iFlags & MEMOBJ_HASHMAP ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
				"%s is not supported on type array",zOp);
			continue;
		}else if( pObj->iFlags & MEMOBJ_OBJ ){
			/* php names the CLASS here, not the literal word "object" */
			ph7_class_instance *pInst = (ph7_class_instance *)pObj->x.pOther;
			if( pInst && pInst->pClass ){
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
					"%s is not supported on type %z",zOp,&pInst->pClass->sDisp);
			}else{
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
					"%s is not supported on type object",zOp);
			}
			continue;
		}else if( pObj->iFlags & MEMOBJ_RES ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
				"%s is not supported on type resource",zOp);
			iVal = (sxi64)PH7_VmResourceId(pCtx->pVm,pObj->x.pOther);
		}else{
			continue;
		}
		/* Fold the contribution in */
		if( bReal || bValReal ){
			if( !bReal ){
				dAcc = (double)iAcc;
				bReal = 1;
			}
			if( !bValReal ){
				dVal = (double)iVal;
			}
			dAcc = bProduct ? dAcc * dVal : dAcc + dVal;
		}else{
			sxi64 iRes;
			int bOv = bProduct ? PH7_MUL_OVERFLOW64(iAcc,iVal,&iRes)
			                   : PH7_ADD_OVERFLOW64(iAcc,iVal,&iRes);
			if( bOv ){
#ifndef PH7_OMIT_FLOATING_POINT
				dAcc = bProduct ? (double)iAcc * (double)iVal : (double)iAcc + (double)iVal;
				bReal = 1;
#else
				/* The integer-only build has no float to promote to, so it wraps --
				 * the same choice OP_ADD's overflow arm makes there. */
				iAcc = iRes;
#endif
			}else{
				iAcc = iRes;
			}
		}
	}
	if( bReal ){
		ph7_result_double(pCtx,dAcc);
	}else{
		ph7_result_int64(pCtx,iAcc);
	}
}
/* number array_sum(array $array )
 * (See block-coment above)
 */
PH7_PRIVATE int ph7_hashmap_sum(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap *pMap;
	/* PHP requires exactly one argument */
	if( nArg != 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_sum() expects exactly 1 argument, %d given",
			nArg
			);
	}
	/* Make sure we are dealing with a valid hashmap */
	if( !ph7_value_is_array(apArg[0]) ){
		/* Type mismatch -> TypeError (php's true/false/class-name convention). */
		char zBuf[64];
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_sum(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zBuf,sizeof(zBuf))
			);
	}
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	if( pMap->nEntry < 1 ){
		/* Nothing to compute,return 0 */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	HashmapArithFold(pCtx,pMap,0);
	return PH7_OK;
}
/*
 * number array_product(array $array )
 *  Calculate the product of values in an array.
 * Parameters
 *  $array: The input array.
 * Return
 *  Returns the product of values as an integer or float.
 */
/* number array_product(array $array )
 * (See block-block comment above)
 */
PH7_PRIVATE int ph7_hashmap_product(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap *pMap;
	if( nArg < 1 ){
		/* Missing arguments (arity is enforced upstream; defensive). */
		ph7_result_int(pCtx,1);
		return PH7_OK;
	}
	/* PHP 8: a non-array $array is a catchable TypeError, not a silent 0. */
	if( !ph7_value_is_array(apArg[0]) ){
		char zBuf[64];
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_product(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zBuf,sizeof(zBuf))
			);
	}
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	if( pMap->nEntry < 1 ){
		/* The product of an empty array is the multiplicative identity 1 (PHP). */
		ph7_result_int(pCtx,1);
		return PH7_OK;
	}
	HashmapArithFold(pCtx,pMap,1);
	return PH7_OK;
}
/*
 * The comparison max()/min() run is php's zend_compare, which PH7_MemObjCmp
 * implements -- but that routine converts its operands IN PLACE, and max()
 * hands back one of the values it was given, so it works on private copies.
 */
static sxi32 HashmapMinMaxCmp(ph7_vm *pVm,ph7_value *pA,ph7_value *pB)
{
	ph7_value sA,sB;
	sxi32 rc;
	PH7_MemObjInit(pVm,&sA);
	PH7_MemObjInit(pVm,&sB);
	PH7_MemObjStore(pA,&sA);
	PH7_MemObjStore(pB,&sB);
	rc = PH7_MemObjCmp(&sA,&sB,FALSE,0);
	PH7_MemObjRelease(&sA);
	PH7_MemObjRelease(&sB);
	return rc;
}
/* A value that is an integer and nothing else: an integer-VALUED real caches its
 * integer in MEMOBJ_INT (see ph7_value_is_int), and a string that has been read
 * numerically keeps its own bytes, so both must be excluded here. */
#define MINMAX_OTHER (MEMOBJ_STRING|MEMOBJ_BOOL|MEMOBJ_NULL|MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES)
#define MINMAX_IS_INT(p)  ( ((p)->iFlags & (MEMOBJ_INT|MEMOBJ_REAL|MINMAX_OTHER)) == MEMOBJ_INT )
#define MINMAX_IS_REAL(p) ( ((p)->iFlags & MEMOBJ_REAL) != 0 && ((p)->iFlags & MINMAX_OTHER) == 0 )
#ifndef PH7_OMIT_FLOATING_POINT
/*
 * Does this integer survive the round trip through a double? php's two-argument
 * max()/min() take their float branch only when it does (zend_dval_to_lval_silent)
 * and fall back to the general comparison otherwise, so an integer past 2^53 is
 * NOT silently compared as a float.
 */
static int HashmapMinMaxLongExact(sxi64 iVal)
{
	double r = (double)iVal;
	if( !PH7_RealFitsInt64(r) ){
		return 0;
	}
	return (sxi64)r == iVal;
}
#endif /* PH7_OMIT_FLOATING_POINT */
/*
 * TWO arguments, which php answers with a different routine from every other
 * arity. php 8.4 compiles a direct `max($a,$b)` to a FRAMELESS call, and that
 * handler is `lhs >= rhs ? lhs : rhs` for max and `lhs < rhs ? lhs : rhs` for
 * min -- so min hands back the SECOND operand when the two compare equal (and
 * when they do not compare at all, as two objects of different classes do not),
 * where the general handler keeps whichever it saw first in both directions.
 * `min(1, 1.0)` is float(1) written in source and int(1) through
 * call_user_func(), in the same php build.
 *
 * PHL has no frameless call, so it applies this rule to every two-argument
 * call: that is the form php's compiler specializes and the form source code
 * actually contains. The dynamic-call divergence is recorded.
 */
static ph7_value * HashmapMinMaxPair(ph7_vm *pVm,ph7_value *pLhs,ph7_value *pRhs,int bMax)
{
	sxi32 rc;
#ifndef PH7_OMIT_FLOATING_POINT
	double rLhs = 0,rRhs = 0;
	int bReal = 0;
	if( MINMAX_IS_INT(pLhs) ){
		if( MINMAX_IS_INT(pRhs) ){
			return bMax ? (pLhs->x.iVal >= pRhs->x.iVal ? pLhs : pRhs)
			            : (pLhs->x.iVal <  pRhs->x.iVal ? pLhs : pRhs);
		}
		if( MINMAX_IS_REAL(pRhs) && HashmapMinMaxLongExact(pLhs->x.iVal) ){
			rLhs = (double)pLhs->x.iVal;
			rRhs = (double)pRhs->rVal;
			bReal = 1;
		}
	}else if( MINMAX_IS_REAL(pLhs) ){
		rLhs = (double)pLhs->rVal;
		if( MINMAX_IS_REAL(pRhs) ){
			rRhs = (double)pRhs->rVal;
			bReal = 1;
		}else if( MINMAX_IS_INT(pRhs) && HashmapMinMaxLongExact(pRhs->x.iVal) ){
			rRhs = (double)pRhs->x.iVal;
			bReal = 1;
		}
	}
	if( bReal ){
		/* NaN compares false both ways here, which is why max(NAN,1) is 1 and
		 * max(1,NAN) is NAN -- php's own answers. */
		return bMax ? (rLhs >= rRhs ? pLhs : pRhs)
		            : (rLhs <  rRhs ? pLhs : pRhs);
	}
#endif /* PH7_OMIT_FLOATING_POINT */
	rc = HashmapMinMaxCmp(pVm,pLhs,pRhs);
	return bMax ? (rc >= 0 ? pLhs : pRhs) : (rc < 0 ? pLhs : pRhs);
}
/*
 * mixed max(mixed $value,mixed ...$values)
 * mixed min(mixed $value,mixed ...$values)
 *  The highest (lowest) value in an array, or the highest (lowest) of several
 *  arguments.
 * Parameters
 *  $value
 *   An array, when it is the only argument; otherwise the first of the values
 *   to compare.
 *  $values
 *   Any further values to compare.
 * Return
 *  The value that compares highest (lowest). Values of EQUAL rank answer the
 *  first one seen, except through the two-argument min() described above.
 *  A single non-array argument is a TypeError and an empty array a ValueError.
 */
static int HashmapMinMax(ph7_context *pCtx,int nArg,ph7_value **apArg,int bMax)
{
	const char *zName = bMax ? "max" : "min";
	ph7_value *pBest;
	int i;
	if( nArg < 1 ){
		/* Arity is screened upstream; defensive. */
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"%s() expects at least 1 argument, %d given",
			zName,nArg
			);
	}
	if( nArg == 1 ){
		/* The ARRAY form. php's general comparison walks it in insertion order and
		 * keeps the first of an equal pair -- for max AND for min. */
		ph7_hashmap_node *pEntry;
		ph7_hashmap *pMap;
		sxu32 n;
		if( !ph7_value_is_array(apArg[0]) ){
			char zBuf[64];
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"%s(): Argument #1 ($value) must be of type array, %s given",
				zName,VmValueGivenName(apArg[0],zBuf,sizeof(zBuf))
				);
		}
		pMap = (ph7_hashmap *)apArg[0]->x.pOther;
		if( pMap->nEntry < 1 ){
			return PH7_VmThrowException(pCtx,
				"ValueError",
				"%s(): Argument #1 ($value) must contain at least one element",
				zName
				);
		}
		pEntry = pMap->pFirst;
		pBest = HashmapExtractNodeValue(pEntry);
		for( n = 1, pEntry = pEntry->pPrev /* Reverse link */ ;
		     n < pMap->nEntry ; n++, pEntry = pEntry->pPrev ){
			ph7_value *pVal = HashmapExtractNodeValue(pEntry);
			sxi32 rc;
			if( pVal == 0 ){
				continue;
			}
			if( pBest == 0 ){
				pBest = pVal;
				continue;
			}
			rc = HashmapMinMaxCmp(pCtx->pVm,pBest,pVal);
			if( bMax ? (rc < 0) : (rc > 0) ){
				pBest = pVal;
			}
		}
		if( pBest ){
			ph7_result_value(pCtx,pBest);
		}
		return PH7_OK;
	}
	if( nArg == 2 ){
		ph7_result_value(pCtx,HashmapMinMaxPair(pCtx->pVm,apArg[0],apArg[1],bMax));
		return PH7_OK;
	}
	pBest = apArg[0];
	for( i = 1 ; i < nArg ; ++i ){
		sxi32 rc = HashmapMinMaxCmp(pCtx->pVm,apArg[i],pBest);
		if( bMax ? (rc > 0) : (rc < 0) ){
			pBest = apArg[i];
		}
	}
	ph7_result_value(pCtx,pBest);
	return PH7_OK;
}
/* mixed max(mixed $value,mixed ...$values) (See block-comment above) */
PH7_PRIVATE int ph7_hashmap_max(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return HashmapMinMax(pCtx,nArg,apArg,1);
}
/* mixed min(mixed $value,mixed ...$values) (See block-comment above) */
PH7_PRIVATE int ph7_hashmap_min(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return HashmapMinMax(pCtx,nArg,apArg,0);
}
/*
 * value array_rand(array $input[,int $num_req = 1 ])
 *  Pick one or more random entries out of an array.
 * Parameters
 * $input
 *  The input array.
 * $num_req
 *  Specifies how many entries you want to pick.
 * Return
 *  If you are picking only one entry, array_rand() returns the key for a random entry.
 *  Otherwise, it returns an array of keys for the random entries.
 *  NULL is returned on failure.
 */
PH7_PRIVATE int ph7_hashmap_rand(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap_node *pNode;
	ph7_hashmap *pMap;
	int nItem = 1;
	if( nArg < 1 ){
		/* Missing argument (arity is enforced upstream; defensive) */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* php 8: $array must be an array (TypeError, not a silent NULL return) */
	if( !ph7_value_is_array(apArg[0]) ){
		char zBuf[64];
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_rand(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zBuf,sizeof(zBuf))
			);
	}
	/* php validates $num (and weak-coerces it) BEFORE the empty-array body
	 * check, matching its ZPP-before-body ordering. */
	if( nArg > 1 ){
		ph7_value *pNum = apArg[1];
		if( ph7_value_is_array(pNum) || ph7_value_is_object(pNum)
			|| ph7_value_is_resource(pNum) ){
			char zBuf[64];
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_rand(): Argument #2 ($num) must be of type int, %s given",
				VmValueGivenName(pNum,zBuf,sizeof(zBuf))
				);
		}
		if( ph7_value_is_string(pNum) ){
			/* Weak int coercion of a string $num follows php's numeric-string
			 * grammar (whole string, int or float): a non-numeric string
			 * (incl. leading-numeric junk like "2abc" or "0x1A") is a TypeError,
			 * a well-formed float-string ("1e3") coerces like a float value.
			 * Reuses the range() ZPP number parser. */
			int len;
			const char *zStr = ph7_value_to_string(pNum, &len);
			sxi64 iLong; double dReal;
			sxu8 iKind = RangeStrToNumber(zStr, (sxu32)len, &iLong, &dReal);
			if( iKind == RANGE_IN_ERROR ){
				return PH7_VmThrowException(pCtx,
					"TypeError",
					"array_rand(): Argument #2 ($num) must be of type int, string given"
					);
			}
			/* Clamp into a signed-int band so an absurd magnitude still yields
			 * the out-of-range ValueError below without an out-of-int cast. */
			if( iKind == RANGE_IN_DOUBLE ){
				iLong = dReal <= 0.0 ? 0 : (dReal >= 2147483647.0 ? 2147483647 : (sxi64)dReal);
			}
			if( iLong > 2147483647 ){ iLong = 2147483647; }
			else if( iLong < -2147483647 ){ iLong = -2147483647; }
			nItem = (int)iLong;
		}else{
			nItem = ph7_value_to_int(pNum);
		}
	}
	/* Point to the internal representation of the input hashmap */
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	/* php 8: an empty array is a ValueError, not a NULL return */
	if( pMap->nEntry < 1 ){
		return PH7_VmThrowException(pCtx,
			"ValueError",
			"array_rand(): Argument #1 ($array) must not be empty"
			);
	}
	/* php 8: $num outside [1, count] is a ValueError, not a clamp/wrong value */
	if( nItem < 1 || nItem > (int)pMap->nEntry ){
		return PH7_VmThrowException(pCtx,
			"ValueError",
			"array_rand(): Argument #2 ($num) must be between 1 and the number of elements in argument #1 ($array)"
			);
	}
	if( nItem < 2 ){
		sxu32 nEntry;
		/* Pick a random POSITION through the MT19937 generator, which is php's own
		 * draw for an array with no gaps — the answer is its key, value-identical
		 * to php's for every seed. php samples its internal BUCKET array instead,
		 * so an array that has had entries unset() out of it (buckets php keeps as
		 * holes and re-draws past) lands elsewhere; this engine's map has no holes
		 * to reproduce, and the difference is recorded. */
		nEntry = (sxu32)PH7_VmMtRandRange(pMap->pVm,0,(sxi64)pMap->nEntry - 1);
		/* Walk to that position. From the FAR end when it is past the middle —
		 * position nEntry is (nEntry - 1 - nEntry) steps back from the last one.
		 * The old arithmetic here took one step too many and answered the key
		 * BEFORE the one it drew, for every draw in the upper half of the array. */
		if( nEntry > pMap->nEntry / 2 ){
			sxu32 nBack = pMap->nEntry - 1 - nEntry;
			pNode = pMap->pLast;
			while( nBack > 0 ){
				pNode = pNode->pNext; /* Reverse link */
				nBack--;
			}
		}else{
			sxu32 nFwd = nEntry;
			pNode = pMap->pFirst;
			while( nFwd > 0 ){
				pNode = pNode->pPrev; /* Reverse link */
				nFwd--;
			}
		}
		if( pNode->iType == HASHMAP_INT_NODE ){
			/* Int key */
			ph7_result_int64(pCtx,pNode->xKey.iKey);
		}else{
			/* Blob key */
			ph7_result_string(pCtx,(const char *)SyBlobData(&pNode->xKey.sKey),(int)SyBlobLength(&pNode->xKey.sKey));
		}
	}else{
		ph7_value sKey,*pArray;
		ph7_hashmap *pDest;
		unsigned char *aPick;
		sxu32 nAvail = pMap->nEntry;
		sxu32 nWant = (sxu32)nItem;
		int bNegate = 0;
		sxu32 n;
		/* Create a new array */
		pArray = ph7_context_new_array(pCtx);
		if( pArray == 0 ){
			ph7_result_null(pCtx);
			return PH7_OK;
		}
		/* php picks POSITIONS with a bitset and then walks the array once, so the
		 * keys come back in the array's own order and every position is reachable.
		 * This used to copy the FIRST $num keys and shuffle them — no sampling at
		 * all: `array_rand($rows, 3)` over a hundred rows answered rows 0, 1 and 2
		 * in every run, so a "random sample" was the head of the array. */
		aPick = (unsigned char *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,nAvail);
		if( aPick == 0 ){
			ph7_context_release_value(pCtx,pArray);
			return PH7_VmMemoryError(pCtx->pVm);
		}
		SyZero(aPick,nAvail);
		/* Asking for more than half of them is cheaper the other way round: php
		 * draws the ones to LEAVE OUT and inverts the test. */
		if( nWant > (nAvail >> 1) ){
			bNegate = 1;
			nWant = nAvail - nWant;
		}
		for( n = nWant ; n > 0 ; ){
			sxu32 nPick = (sxu32)PH7_VmMtRandRange(pMap->pVm,0,(sxi64)nAvail - 1);
			if( !aPick[nPick] ){
				aPick[nPick] = 1;
				--n;
			}
		}
		/* Point to the internal representation of the hashmap */
		pDest = (ph7_hashmap *)pArray->x.pOther;
		PH7_MemObjInit(pDest->pVm,&sKey);
		n = 0;
		for( pNode = pMap->pFirst ; pNode ; pNode = pNode->pPrev, ++n ){
			if( (aPick[n] != 0) == !bNegate ){
				PH7_HashmapExtractNodeKey(pNode,&sKey);
				PH7_HashmapInsert(pDest,0/* Automatic index assign*/,&sKey);
				PH7_MemObjRelease(&sKey);
			}
		}
		SyMemBackendFree(&pCtx->pVm->sAllocator,aPick);
		/* Return the random array */
		ph7_result_value(pCtx,pArray);
	}
	return PH7_OK;
}
/*
 * array array_chunk (array $input,int $size [,bool $preserve_keys = false ])
 *  Split an array into chunks.
 * Parameters
 * $input
 *   The array to work on
 * $size
 *   The size of each chunk
 * $preserve_keys
 *   When set to TRUE keys will be preserved. Default is FALSE which will reindex
 *   the chunk numerically.
 * Return
 *  Returns a multidimensional numerically indexed array, starting with
 *  zero, with each dimension containing size elements.
 */
PH7_PRIVATE int ph7_hashmap_chunk(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_value *pArray,*pChunk;
	ph7_hashmap_node *pEntry;
	ph7_hashmap *pMap;
	int bPreserve;
	sxu32 nChunk;
	sxu32 nSize;
	sxu32 n;
	/* Argument count and types follow PHP semantics. */
	if( nArg < 2 ){
		/* fewer than required arguments -> ArgumentCountError */
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_chunk() expects at least 2 arguments, %d given",
			nArg
			);
	}
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_chunk(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Point to the internal representation of the input hashmap */
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Extract and validate the chunk size argument. */
	/* Reject types that cannot be sensibly converted to an integer. A BOOL is
	 * not one of them: php coerces it like any other scalar an `int` parameter
	 * is handed, so `array_chunk($a,true)` chunks by 1 and `false` falls
	 * through to the "must be greater than 0" ValueError below. NULL stays
	 * refused -- the scope policy rejects what php merely deprecates. */
	if( ph7_value_is_array(apArg[1]) || ph7_value_is_object(apArg[1]) ||
		ph7_value_is_resource(apArg[1]) || ph7_value_is_null(apArg[1]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_chunk(): Argument #2 ($length) must be of type int, %s given",
			VmValueGivenName(apArg[1],zGiven,sizeof(zGiven))
			);
	}
	/* Strings that are non-numeric produce a TypeError.  Numeric
	 * strings are permitted; however those representing floats lose
	 * precision and PHP emits a deprecation warning. */
	if( ph7_value_is_string(apArg[1]) ){
		int len;
		sxu8 bReal = FALSE;
		const char *zStr = ph7_value_to_string(apArg[1], &len);
		if( SyStrIsNumeric(zStr, len, &bReal, 0) != SXRET_OK ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_chunk(): Argument #2 ($length) must be of type int, string given"
				);
		}
	}
	/* A float or float-string an int cannot hold is refused by the aBuiltinSig[]
	 * `int` screen before this routine runs — see array_fill() above. */
	/* Convert using ph7_value_to_int; now that float fractions are
	 * eliminated, this will not produce a warning. */
	{
		sxi64 nSizeSigned = ph7_value_to_int64(apArg[1]);
		if( nSizeSigned < 1 ){
			/* size <= 0 -> ValueError */
			return PH7_VmThrowException(pCtx,
				"ValueError",
				"array_chunk(): Argument #2 ($length) must be greater than 0"
				);
		}
		/* (a length past 32 bits is simply larger than any array) */
		nSize = nSizeSigned > (sxi64)SXU32_HIGH ? SXU32_HIGH : (sxu32)nSizeSigned;
	}
	/* No "the whole array fits in one chunk" shortcut: it answered the INPUT
	 * unchanged, which is two wrong answers. An EMPTY input came back as one
	 * empty chunk where php answers no chunks at all -- twig's ArrayExpression
	 * calls array_chunk() on a node list that is empty for `{{ foo.bar }}`, read
	 * $pair[0] out of the phantom chunk and compiled a null into the template,
	 * which then looped forever rendering it. And a short array with STRING keys
	 * kept them, where php reindexes every chunk unless $preserve_keys says
	 * otherwise. The loop below is already right about both. */
	bPreserve = 0;
	if( nArg > 2 ){
		/* The third argument has a bool type hint in PHP.  Values that
		 * cannot be sensibly converted (arrays, objects, resources) are
		 * rejected with a TypeError.  Scalars and null coerce to bool
		 * normally, matching PHP behaviour. */
		if( ph7_value_is_array(apArg[2]) ||
			ph7_value_is_object(apArg[2]) ||
			ph7_value_is_resource(apArg[2]) ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_chunk(): Argument #3 ($preserve_keys) must be of type bool, %s given",
				VmValueGivenName(apArg[2],zGiven,sizeof(zGiven))
				);
		}
		bPreserve = ph7_value_to_bool(apArg[2]);
	}
	/* Start processing */
	pEntry = pMap->pFirst;
	nChunk = 0;
	pChunk = 0;
	n = pMap->nEntry;
	for( ;; ){
		if( n < 1 ){
			/* When the loop terminates we may still have a current chunk
			 * that hasn't been added to the result array.  The previous
			 * implementation only pushed it if nChunk>0 which dropped the
			 * final chunk when the input size was an exact multiple of
			 * the chunk length.  Always append the pending chunk if it
			 * exists. */
			if( pChunk ){
				ph7_array_add_elem(pArray,0,pChunk); /* Will have its own copy */
			}
			break;
		}
		if( nChunk < 1 ){
			if( pChunk ){
				/* Put the first chunk */
				ph7_array_add_elem(pArray,0,pChunk); /* Will have it's own copy */
			}
			/* Create a new dimension */
			pChunk = ph7_context_new_array(pCtx); /* Don't worry about freeing memory here,everything
												   * will be automatically released as soon we return
												   * from this function */
			if( pChunk == 0 ){
				break;
			}
			nChunk = nSize;
		}
		/* Insert the entry */
		HashmapInsertNode((ph7_hashmap *)pChunk->x.pOther,pEntry,bPreserve);
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
		nChunk--;
		n--;
	}
	/* Return the multidimensional array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array array_pad(array $input,int $pad_size,value $pad_value)
 *  Pad array to the specified length with a value.
 * $input
 *   Initial array of values to pad.
 * $pad_size
 *   New size of the array.
 * $pad_value
 *   Value to pad if input is less than pad_size.
 */
/*
 * Shared "requested array size too large" guard (band A #8). php throws a
 * catchable ValueError when a builtin's caller-controlled target length
 * exceeds its hashtable capacity HT_MAX_SIZE (2^30 elements; probed against
 * php 8.5.7 — the boundary sits exactly between 1073741824 and 1073741825,
 * independent of the input array's size and symmetric for negative lengths).
 * Without this, a call like array_pad([1,2], 2000000000, 0) sits in the fill
 * loop for minutes and then OOMs. nRequested is the ABSOLUTE requested
 * length; pass a still-negative value (e.g. the unnegatable INT64_MIN,
 * mirroring php's ZEND_ABS overflow) to fail the guard unconditionally.
 * Returns SXRET_OK when the size is acceptable, else the throw status to
 * propagate. The cap constant is shared with range()'s guards
 * (PH7_RANGE_HT_MAX_SIZE above).
 */
static sxi32 HashmapGuardArraySize(
	ph7_context *pCtx,
	const char *zFunc,     /* Function name for the message */
	int iArg,              /* 1-based argument position */
	const char *zParam     /* "$length"-style parameter name */,
	sxi64 nRequested       /* Absolute requested element count */
	)
{
	if( nRequested < 0 || nRequested > PH7_RANGE_HT_MAX_SIZE ){
		return PH7_VmThrowException(pCtx,
			"ValueError",
			"%s(): Argument #%d (%s) must not exceed the maximum allowed array size",
			zFunc,iArg,zParam
			);
	}
	return SXRET_OK;
}
PH7_PRIVATE int ph7_hashmap_pad(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap *pMap;
	ph7_value *pArray;
	sxi64 iLen,iAbs;
	int nEntry;
	sxi32 rc;
	if( nArg != 3 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_pad() expects exactly 3 arguments, %d given",
			nArg
			);
	}
	if( !ph7_value_is_array(apArg[0]) ){
		char zBuf[64];
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_pad(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zBuf,sizeof(zBuf))
			);
	}
	/* php 8: $length must be int-coercible. An array/object/resource or a
	 * non-numeric string throws a TypeError instead of silently padding to 0;
	 * a numeric string is weak-coerced via php's is_numeric_string grammar
	 * (reusing the shared RangeStrToNumber, like array_rand's $num). */
	if( ph7_value_is_array(apArg[1]) || ph7_value_is_object(apArg[1])
		|| ph7_value_is_resource(apArg[1]) ){
		char zBuf[64];
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_pad(): Argument #2 ($length) must be of type int, %s given",
			VmValueGivenName(apArg[1],zBuf,sizeof(zBuf))
			);
	}
	if( ph7_value_is_string(apArg[1]) ){
		int nStr;
		const char *zStr = ph7_value_to_string(apArg[1],&nStr);
		sxi64 iLong; double dReal;
		sxu8 iKind = RangeStrToNumber(zStr,(sxu32)nStr,&iLong,&dReal);
		if( iKind == RANGE_IN_ERROR ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_pad(): Argument #2 ($length) must be of type int, string given"
				);
		}
		if( iKind == RANGE_IN_DOUBLE ){
			/* php ZPP: a float-string outside the int64 range (or NaN) fails
			 * outright — also keeps the (sxi64) cast below UB-free. */
			if( !PH7_RealFitsInt64(dReal) ){
				return PH7_VmThrowException(pCtx,
					"TypeError",
					"array_pad(): Argument #2 ($length) must be of type int, string given"
					);
			}
			iLen = (sxi64)dReal;
			if( (double)iLen != dReal ){
				return PH7_VmThrowException(pCtx,"TypeError",
					"array_pad(): Argument #2 ($length) must be of type int, string given");
			}
		}else{
			iLen = iLong;
		}
	}else{
		iLen = ph7_value_to_int64(apArg[1]);
	}
	/* Point to the internal representation of the input hashmap */
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	/* php caps abs($length) at HT_MAX_SIZE either direction (INT64_MIN stays
	 * negative through the ABS, failing the guard like php's own ZEND_ABS
	 * overflow). */
	iAbs = iLen;
	if( iAbs < 0 && iAbs != (sxi64)-9223372036854775807LL - 1 ){
		iAbs = -iAbs;
	}
	rc = HashmapGuardArraySize(pCtx,"array_pad",2,"$length",iAbs);
	if( rc != SXRET_OK ){
		return rc;
	}
	nEntry = (int)iLen;
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	if( nEntry < 0 ){
		nEntry = -nEntry;
		if( nEntry > (int)pMap->nEntry ){
			nEntry -= (int)pMap->nEntry;
			/* Insert given items first */
			while( nEntry > 0 ){
				if( ph7_array_add_elem(pArray,0,apArg[2]) != SXRET_OK ){
					return PH7_ContextMemoryError(pCtx);
				}
				nEntry--;
			}
			/* Merge the two arrays */
			HashmapMerge(pMap,(ph7_hashmap *)pArray->x.pOther);
		}else{
			PH7_HashmapDup(pMap,(ph7_hashmap *)pArray->x.pOther);
		}
	}else if( nEntry > 0 ){
		if( nEntry > (int)pMap->nEntry ){
			nEntry -= (int)pMap->nEntry;
			/* Merge the two arrays first */
			HashmapMerge(pMap,(ph7_hashmap *)pArray->x.pOther);
			/* Insert given items */
			while( nEntry > 0 ){
				if( ph7_array_add_elem(pArray,0,apArg[2]) != SXRET_OK ){
					return PH7_ContextMemoryError(pCtx);
				}
				nEntry--;
			}
		}else{
			PH7_HashmapDup(pMap,(ph7_hashmap *)pArray->x.pOther);
		}
	}else{
		/* nEntry == 0: return a copy of the input array */
		PH7_HashmapDup(pMap,(ph7_hashmap *)pArray->x.pOther);
	}
	/* Return the new array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array array_replace(array &$array,array &$array1,...)
 *  Replaces elements from passed arrays into the first array.
 * Parameters
 * $array
 *   The array in which elements are replaced.
 * $array1
 *   The array from which elements will be extracted.
 * ....
 *  More arrays from which elements will be extracted.
 *  Values from later arrays overwrite the previous values.
 * Return
 *  Returns an array.
 *  Throws ArgumentCountError if no arguments are given.
 *  Throws TypeError if any argument is not an array.
 */
PH7_PRIVATE int ph7_hashmap_replace(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap *pMap;
	ph7_value *pArray;
	int i;
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_replace() expects at least 1 argument, 0 given"
			);
	}
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_replace(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Overwrite from the first array */
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	HashmapOverwrite(pMap,(ph7_hashmap *)pArray->x.pOther);
	/* Perform the requested operation for remaining arrays */
	for( i = 1 ; i < nArg ; i++ ){
		if( !ph7_value_is_array(apArg[i]) ){
			/* Type mismatch -> TypeError */
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_replace(): Argument #%d must be of type array, %s given",
				i + 1,
				VmValueGivenName(apArg[i],zGiven,sizeof(zGiven))
				);
		}
		/* Point to the internal representation of the input hashmap */
		pMap = (ph7_hashmap *)apArg[i]->x.pOther;
		HashmapOverwrite(pMap,(ph7_hashmap *)pArray->x.pOther);
	}
	/* Return the new array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * php_array_replace_recursive(): each source element replaces the destination's,
 * except where BOTH are arrays -- then the destination element is separated (a
 * referenced one unbound, as SEPARATE_ZVAL does) and the two are replaced level by
 * level. php protects both tables while it is inside them and throws "Recursion
 * detected" on meeting a protected one again; PHL keeps that set on the C stack, as
 * array_merge_recursive() does, so a throw leaves nothing marked.
 */
typedef struct replace_rec_frame replace_rec_frame;
struct replace_rec_frame {
	const void *pDest;
	const void *pSrc;
	const replace_rec_frame *pParent;
};
static int ReplaceRecIsProtected(const replace_rec_frame *pFrame,const void *pTable)
{
	while( pFrame ){
		if( pFrame->pDest == pTable || pFrame->pSrc == pTable ){
			return 1;
		}
		pFrame = pFrame->pParent;
	}
	return 0;
}
static sxi32 ReplaceRecWalk(ph7_context *pCtx,ph7_hashmap *pDest,ph7_hashmap *pSrc,
	int nDepth,const replace_rec_frame *pParent)
{
	ph7_hashmap_node *pEntry;
	sxu32 n;
	if( pSrc == pDest ){
		/* Replacing a table with itself changes nothing. */
		return SXRET_OK;
	}
	pEntry = pSrc->pFirst;
	for( n = pSrc->nEntry ; n > 0 ; --n, pEntry = pEntry->pPrev /* Reverse link */ ){
		ph7_hashmap_node *pDup = 0;
		ph7_value *pVal = HashmapExtractNodeValue(pEntry);
		ph7_value *pDestVal = 0;
		replace_rec_frame sFrame;
		ph7_hashmap *pDestMap;
		sxi32 rc;
		if( pVal == 0 ){
			continue;
		}
		if( ph7_value_is_array(pVal) ){
			if( pEntry->iType == HASHMAP_BLOB_NODE ){
				HashmapLookupBlobKey(pDest,SyBlobData(&pEntry->xKey.sKey),
					SyBlobLength(&pEntry->xKey.sKey),&pDup);
			}else{
				HashmapLookupIntKey(pDest,pEntry->xKey.iKey,&pDup);
			}
			pDestVal = pDup ? HashmapExtractNodeValue(pDup) : 0;
		}
		if( pDestVal == 0 || !ph7_value_is_array(pDestVal) ){
			rc = HashmapOverwriteNode(pDest,pEntry);
			if( rc != SXRET_OK ){
				return rc;
			}
			continue;
		}
		/* php refuses a table it is already inside, on either side. (Its third
		 * refusal -- both elements bound to one reference whose REFCOUNT is odd --
		 * has no counterpart: PHL's holder count is not php's refcount, a call
		 * argument holding its own copy of a referenced array.) */
		if( ReplaceRecIsProtected(pParent,pDestVal->x.pOther)
		 || ReplaceRecIsProtected(pParent,pVal->x.pOther) ){
			return PH7_VmThrowException(pCtx,"Error","Recursion detected");
		}
		if( PH7_VmCStackExhausted(pCtx->pVm,PH7_WALK_STACK_SLACK) ){
			return PH7_VmThrowStackSizeError(pCtx->pVm);
		}
		pDestVal = HashmapNodeUnbind(pCtx->pVm,pDup);
		if( pDestVal == 0 ){
			return PH7_ContextMemoryError(pCtx);
		}
		pDestMap = PH7_HashmapCowSeparate(pCtx->pVm,pDestVal);
		sFrame.pDest = pDestMap;
		sFrame.pSrc = pVal->x.pOther;
		sFrame.pParent = pParent;
		rc = ReplaceRecWalk(pCtx,pDestMap,(ph7_hashmap *)pVal->x.pOther,nDepth + 1,&sFrame);
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	return SXRET_OK;
}
/*
 * array array_replace_recursive(array $array,array ...$replacements)
 *  Replace the elements of the first array with those of the others, descending
 *  into every key where both sides hold an array.
 */
PH7_PRIVATE int ph7_hashmap_replace_recursive(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_value *pArray;
	ph7_hashmap *pDest;
	int i;
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_replace_recursive() expects at least 1 argument, 0 given"
			);
	}
	/* php screens EVERY argument before it replaces anything. */
	for( i = 0 ; i < nArg ; i++ ){
		if( !ph7_value_is_array(apArg[i]) ){
			if( i == 0 ){
				return PH7_VmThrowException(pCtx,
					"TypeError",
					"array_replace_recursive(): Argument #1 ($array) must be of type array, %s given",
					VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
					);
			}
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_replace_recursive(): Argument #%d must be of type array, %s given",
				i + 1,
				VmValueGivenName(apArg[i],zGiven,sizeof(zGiven))
				);
		}
	}
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	pDest = (ph7_hashmap *)pArray->x.pOther;
	/* The first array is COPIED, references and all; the others replace into it.
	 * php leaves the top-level tables unprotected. */
	HashmapOverwrite((ph7_hashmap *)apArg[0]->x.pOther,pDest);
	for( i = 1 ; i < nArg ; i++ ){
		sxi32 rc = ReplaceRecWalk(pCtx,pDest,(ph7_hashmap *)apArg[i]->x.pOther,0,0);
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array array_filter(array $array [, ?callable $callback = null [, int $mode = 0 ]])
 *  Filters elements of an array using a callback function.
 * Parameters
 *  $array
 *    The array to iterate over
 * $callback
 *    The callback function to use
 *    If no callback is supplied, all entries of input equal to FALSE (see converting to boolean)
 *    will be removed.
 * $mode
 *    What the callback is HANDED: ARRAY_FILTER_USE_KEY (2) passes the key alone,
 *    ARRAY_FILTER_USE_BOTH (1) passes the value and then the key, and anything
 *    else -- php compares the argument for equality rather than masking it, so
 *    3, -1 and 99 all land here -- passes the value alone. The selector is dead
 *    when no callback was supplied: php's default "drop the falsy entries" arm
 *    never looks at a key.
 * Return
 *  The filtered array.
 */
PH7_PRIVATE int ph7_hashmap_filter(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap_node *pEntry;
	ph7_hashmap *pMap;
	ph7_value *pArray;
	ph7_value sResult;   /* Callback result */
	ph7_value sKey;      /* Entry key handed to the callback (USE_KEY/USE_BOTH) */
	ph7_value *pValue;
	ph7_value *apCbArg[2];
	int nCbArg;
	ph7_int64 iMode;
	sxi32 rc;
	int keep;
	sxu32 n;
	if( nArg < 1 ){
		/* Missing argument (arity is enforced upstream; defensive) */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* php 8: $array must be an array (TypeError, not a silent NULL return) */
	if( !ph7_value_is_array(apArg[0]) ){
		char zBuf[64];
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_filter(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zBuf,sizeof(zBuf))
			);
	}
	/* php validates the callback UP FRONT, so `array_filter([], 'nosuchfn')` throws too —
	 * PHL checked inside the element loop, which an empty array never entered. */
	if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		sxi32 rcCb = PH7_CheckCallbackArg(pCtx,apArg[1],2,"callback",TRUE);
		if( rcCb != PH7_OK ){
			return rcCb;
		}
	}
	/* What the callback is handed. The aBuiltinSig[] row screens the argument's
	 * TYPE, not its width, so the selector is read at full 64 bits: narrowing it
	 * would make 2^32+1 -- a number php answers the default value mode for --
	 * select ARRAY_FILTER_USE_BOTH. */
	iMode = nArg > 2 ? ph7_value_to_int64(apArg[2]) : 0;
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Point to the internal representation of the input hashmap */
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	pEntry = pMap->pFirst;
	PH7_MemObjInit(pMap->pVm,&sResult);
	sResult.nIdx = SXU32_HIGH; /* Mark as constant */
	PH7_MemObjInit(pMap->pVm,&sKey);
	sKey.nIdx = SXU32_HIGH; /* Mark as constant */
	/* Perform the requested operation */
	for( n = 0 ; n < pMap->nEntry ; n++ ){
		/* Extract node value (may be NULL if allocation failed) */
		pValue = HashmapExtractNodeValue(pEntry);
		if( pValue == 0 ){
			/* Can happen if SySetAt() failed earlier; drop the entry. */
			keep = FALSE;
		}else if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
			/* Callback supplied (not NULL) and already validated above. */
			keep = FALSE;
			if( iMode == 2 /* ARRAY_FILTER_USE_KEY */ ){
				PH7_HashmapExtractNodeKey(pEntry,&sKey);
				apCbArg[0] = &sKey;
				nCbArg = 1;
			}else if( iMode == 1 /* ARRAY_FILTER_USE_BOTH */ ){
				PH7_HashmapExtractNodeKey(pEntry,&sKey);
				apCbArg[0] = pValue;
				apCbArg[1] = &sKey;
				nCbArg = 2;
			}else{
				apCbArg[0] = pValue;
				nCbArg = 1;
			}
			rc = PH7_VmCallCallbackByValue(pMap->pVm,apArg[1],nCbArg,apCbArg,&sResult,0);
			PH7_MemObjRelease(&sKey);
			if( PH7_CALLBACK_UNWOUND(rc) ){
				/* The callback did not return: propagate so the dispatcher unwinds. */
				PH7_MemObjRelease(&sResult);
				return rc;
			}
			if( rc == SXRET_OK ){
				/* Perform a boolean cast */
				keep = ph7_value_to_bool(&sResult);
			}
			PH7_MemObjRelease(&sResult);
		}else{
			/* No callback provided or callback explicitly NULL: use default
			 * behaviour where "empty" values are removed. This also covers
			 * the case where the callback argument is missing entirely.
			 */
			keep = !PH7_MemObjIsEmpty(pValue);
		}
		if( keep ){
			/* Perform the insertion,now the callback returned true */
			HashmapInsertNode((ph7_hashmap *)pArray->x.pOther,pEntry,TRUE);
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array array_map(?callable $callback, array $array, array ...$arrays)
 *  Applies the callback to the elements of the given arrays.
 * Parameters
 *  $callback
 *   A callable to run for each element in each array, or NULL. With a single
 *   array and a NULL callback this is the identity function (the array is
 *   returned unchanged); with several arrays and a NULL callback the arrays
 *   are zipped together.
 *  $array
 *   The first array to run through the callback function.
 *  $arrays
 *   Zero or more additional arrays to process in parallel.
 * Return
 *  Returns an array containing the results of applying the callback function.
 *  With a single array the keys are preserved; with several arrays the result
 *  is re-indexed and the iteration runs to the length of the longest array,
 *  padding shorter arrays with NULL.
 */
PH7_PRIVATE int ph7_hashmap_map(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_value *pArray,*pValue,sKey,sResult;
	ph7_hashmap_node *pEntry;
	ph7_hashmap *pMap;
	ph7_vm *pVm;
	int bNullCallback;
	sxi32 rc;
	int i;
	sxu32 n;
	if( nArg < 2 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_map() expects at least 2 arguments, %d given",
			nArg
			);
	}
	bNullCallback = ph7_value_is_null(apArg[0]);
	if( !bNullCallback ){
		sxi32 rcCb = PH7_CheckCallbackArg(pCtx,apArg[0],1,"callback",TRUE);
		if( rcCb != PH7_OK ){ return rcCb; }
	}
	/* Every remaining argument must be an array */
	for( i = 1 ; i < nArg ; i++ ){
		if( !ph7_value_is_array(apArg[i]) ){
			if( i == 1 ){
				return PH7_VmThrowException(pCtx,
					"TypeError",
					"array_map(): Argument #2 ($array) must be of type array, %s given",
					VmValueGivenName(apArg[1],zGiven,sizeof(zGiven))
					);
			}
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"array_map(): Argument #%d must be of type array, %s given",
				i+1,VmValueGivenName(apArg[i],zGiven,sizeof(zGiven))
				);
		}
	}
	pVm = pCtx->pVm;
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	PH7_MemObjInit(pVm,&sResult);
	PH7_MemObjInit(pVm,&sKey);
	sResult.nIdx = SXU32_HIGH; /* Mark as constant */
	sKey.nIdx    = SXU32_HIGH; /* Mark as constant */
	if( nArg == 2 ){
		/* Single-array mode: keys are preserved (PHP semantics). */
		pMap = (ph7_hashmap *)apArg[1]->x.pOther;
		pEntry = pMap->pFirst;
		for( n = 0 ; n < pMap->nEntry ; n++ ){
			/* Extract the node value */
			pValue = HashmapExtractNodeValue(pEntry);
			if( pValue ){
				/* Extract the node key */
				PH7_HashmapExtractNodeKey(pEntry,&sKey);
				if( bNullCallback ){
					/* NULL callback: identity function, keep original value -- and
					 * a reference, which php's identity copy keeps too */
					PH7_HashmapCopyElem((ph7_hashmap *)pArray->x.pOther,&sKey,pEntry);
				}else{
					/* Invoke the supplied callback */
					rc = PH7_VmCallCallbackByValue(pVm,apArg[0],1,&pValue,&sResult,0);
					if( PH7_CALLBACK_UNWOUND(rc) ){
						/* Callback did not return: abort and let the foreign-function
						 * dispatcher unwind through the nearest try/catch. */
						PH7_MemObjRelease(&sKey);
						PH7_MemObjRelease(&sResult);
						return rc;
					}
					/* Insert the callback return value */
					ph7_array_add_elem(pArray,&sKey,&sResult);
				}
				PH7_MemObjRelease(&sKey);
				PH7_MemObjRelease(&sResult);
			}
			/* Point to the next entry */
			pEntry = pEntry->pPrev; /* Reverse link */
		}
	}else{
		/* Multi-array mode: walk every array in parallel to the length of the
		 * longest one, pad shorter arrays with NULL, and re-index the result. */
		int nArrays = nArg - 1;
		ph7_hashmap_node **apCur;
		ph7_value **apCallArg;
		ph7_value sNull;
		sxu32 nMax = 0;
		apCur     = (ph7_hashmap_node **)SyMemBackendAlloc(&pVm->sAllocator,(sxu32)(nArrays*sizeof(ph7_hashmap_node *)));
		apCallArg = (ph7_value **)SyMemBackendAlloc(&pVm->sAllocator,(sxu32)(nArrays*sizeof(ph7_value *)));
		if( apCur == 0 || apCallArg == 0 ){
			if( apCur ){ SyMemBackendFree(&pVm->sAllocator,apCur); }
			if( apCallArg ){ SyMemBackendFree(&pVm->sAllocator,apCallArg); }
			PH7_MemObjRelease(&sKey);
			PH7_MemObjRelease(&sResult);
			ph7_result_value(pCtx,pArray);
			return PH7_OK;
		}
		PH7_MemObjInit(pVm,&sNull); /* shared NULL pad for short arrays */
		sNull.nIdx = SXU32_HIGH;
		for( i = 0 ; i < nArrays ; i++ ){
			pMap = (ph7_hashmap *)apArg[i+1]->x.pOther;
			apCur[i] = pMap->pFirst;
			if( pMap->nEntry > nMax ){
				nMax = pMap->nEntry;
			}
		}
		for( n = 0 ; n < nMax ; n++ ){
			ph7_value *pZip = 0;
			if( bNullCallback ){
				/* zip: each result element is an array of the i-th values */
				pZip = ph7_context_new_array(pCtx);
			}
			for( i = 0 ; i < nArrays ; i++ ){
				ph7_value *pv = &sNull;
				if( apCur[i] ){
					ph7_value *pNodeVal = HashmapExtractNodeValue(apCur[i]);
					if( pNodeVal ){
						pv = pNodeVal;
					}
					apCur[i] = apCur[i]->pPrev; /* Reverse link */
				}
				if( bNullCallback ){
					if( pZip ){
						ph7_array_add_elem(pZip,0,pv);
					}
				}else{
					apCallArg[i] = pv;
				}
			}
			if( bNullCallback ){
				if( pZip ){
					ph7_array_add_elem(pArray,0,pZip);
				}
			}else{
				rc = PH7_VmCallCallbackByValue(pVm,apArg[0],nArrays,apCallArg,&sResult,0);
				if( PH7_CALLBACK_UNWOUND(rc) ){
					SyMemBackendFree(&pVm->sAllocator,apCur);
					SyMemBackendFree(&pVm->sAllocator,apCallArg);
					PH7_MemObjRelease(&sNull);
					PH7_MemObjRelease(&sKey);
					PH7_MemObjRelease(&sResult);
					return rc;
				}
				ph7_array_add_elem(pArray,0,&sResult);
				PH7_MemObjRelease(&sResult);
			}
		}
		SyMemBackendFree(&pVm->sAllocator,apCur);
		SyMemBackendFree(&pVm->sAllocator,apCallArg);
		PH7_MemObjRelease(&sNull);
	}
	PH7_MemObjRelease(&sKey);
	PH7_MemObjRelease(&sResult);
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * value array_reduce(array $array, callable $callback[, value $initial = NULL])
 *  Iteratively reduce the array to a single value using a callback function.
 * Parameters
 *  $array
 *   The input array.
 *  $callback
 *   The callback function. Signature: callback(mixed $carry, mixed $item): mixed
 *  $initial
 *   If the optional initial is available, it will be used at the beginning
 *   of the process, or as a final result in case the array is empty.
 * Return
 *  Returns the resulting value.
 *  If the array is empty and initial is not passed, array_reduce() returns NULL.
 */
PH7_PRIVATE int ph7_hashmap_reduce(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_value *apCbArg[2];
	ph7_hashmap_node *pEntry;
	ph7_hashmap *pMap;
	ph7_value *pValue;
	ph7_value sResult;
	sxi32 rc;
	sxu32 n;
	if( nArg < 2 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_reduce() expects at least 2 arguments, %d given",
			nArg
			);
	}
	if( nArg > 3 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_reduce() expects at most 3 arguments, %d given",
			nArg
			);
	}
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_reduce(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	{
		sxi32 rcCb = PH7_CheckCallbackArg(pCtx,apArg[1],2,"callback",FALSE);
		if( rcCb != PH7_OK ){ return rcCb; }
	}
	/* Point to the internal representation of the input hashmap */
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Assume a NULL initial value */
	PH7_MemObjInit(pMap->pVm,&sResult);
	sResult.nIdx = SXU32_HIGH; /* Mark as constant */
	if( nArg > 2 ){
		/* Set the initial value */
		PH7_MemObjLoad(apArg[2],&sResult);
	}
	/* Perform the requested operation */
	pEntry = pMap->pFirst;
	for( n = 0 ; n < pMap->nEntry ; n++ ){
		/* Extract the node value */
		pValue = HashmapExtractNodeValue(pEntry);
		/* Invoke the supplied callback */
		apCbArg[0] = &sResult;
		apCbArg[1] = pValue;
		rc = PH7_VmCallCallbackByValue(pMap->pVm,apArg[1],2,apCbArg,&sResult,0);
		if( PH7_CALLBACK_UNWOUND(rc) ){
			/* The callback did not return: propagate so the dispatcher unwinds. */
			PH7_MemObjRelease(&sResult);
			return rc;
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
	}
	ph7_result_value(pCtx,&sResult); /* Will make it's own copy */
	PH7_MemObjRelease(&sResult);
	return PH7_OK;
}
/*
 * bool array_walk(array &$array, callback $funcname [, mixed $userdata])
 *  Apply a user function to every member of an array.
 * Parameters
 *  $array
 *   The input array.
 *  $funcname
 *   Typically, funcname takes on two parameters. The array parameter's value being
 *   the first, and the key/index second.
 * Note:
 *  If funcname needs to be working with the actual values of the array, specify the first
 *  parameter of funcname as a reference. Then, any changes made to those elements will
 *  be made in the original array itself.
 *  $userdata
 *   If the optional userdata parameter is supplied, it will be passed as the third parameter
 *   to the callback funcname.
 * Return
 *  Returns TRUE on success or FALSE on failure.
 */
/* Defined below, beside array_walk_recursive() itself. */
static sxi32 HashmapWalkNested(ph7_context *pCtx,ph7_value *pValue,ph7_value *pCallback,ph7_value *pUserData);
static sxi32 HashmapWalkLive(ph7_context *pCtx,ph7_hashmap *pMap,sxu32 nSrcIdx,ph7_value *pCallback,ph7_value *pUserData,int bRecursive,int bAtPointer);
static int HashmapGlobalVarName(ph7_vm *pVm,sxu32 nIdx,char *zBuf,int nBuf);
static int HashmapGlobalVarIs(ph7_vm *pVm,const char *zName,int nName,sxu32 nIdx);
static sxu32 HashmapWalkSourceSlot(ph7_vm *pVm,ph7_value *pArg);
/*
 * The OBJECT half of array_walk()/array_walk_recursive().
 *
 * php declares both `array_walk(object|array &$array, ...)` and means it: an object
 * is walked as its own property table, LIVE. What the callback sees is the RAW
 * table -- php's get_properties, not the (array) cast -- so a non-public property
 * arrives under the key php mangles it with ("\0*\0b", "\0C\0c"), a typed property
 * never written is absent, and an internal class whose state lives outside the
 * table (ArrayObject, DateTime, Closure) walks nothing at all. The value is handed
 * over BY REFERENCE through the property's own slot, so a `&$v` callback writes the
 * property -- and a typed one enforces its type on that write, with php's
 * `reference held by property C::$p of type int` sentence, because the binding
 * aliases the slot the store filter knows.
 *
 * The walk owns a registered cursor (PH7_AttrIter), which is what lets the callback
 * unset() or create properties the way php's does.
 */
static sxi32 HashmapWalkObject(
	ph7_context *pCtx,          /* Call context */
	ph7_class_instance *pThis,  /* Object to walk */
	ph7_value *pHold,           /* the argument whose reference keeps pThis alive, or NULL */
	int bOwnRef,                /* ...or the walk holds one reference of its own on pThis */
	sxu32 nSrcIdx,              /* the walked VARIABLE's slot, or SXU32_HIGH */
	ph7_value *pCallback,       /* User callback */
	ph7_value *pUserData,       /* Callback private data, or NULL */
	int bRecursive              /* array_walk_recursive(): descend into ARRAY values */
	)
{
	ph7_vm *pVm = pCtx->pVm;
	PH7_AttrIter sIter;
	SyHashEntry *pEntry;
	ph7_value sKey;
	char zGlobal[128];
	int nGlobal = -1;           /* the walked GLOBAL variable's name length, or -1 */
	sxi32 rc = PH7_OK;
	if( nSrcIdx != SXU32_HIGH && !PH7_VmSlotKeepPinned(pVm,nSrcIdx) ){
		/* (a global's slot is not pinned: the name tells it from a successor) */
		nGlobal = HashmapGlobalVarName(pVm,nSrcIdx,zGlobal,(int)sizeof(zGlobal));
		if( nGlobal < 0 ){
			nSrcIdx = SXU32_HIGH;
		}
	}
	PH7_MemObjInitFromString(pVm,&sKey,0);
	sKey.nIdx = SXU32_HIGH; /* Mark as constant */
	while( pThis ){
		ph7_class_instance *pVar = pThis;   /* what the variable holds while this one walks */
		ph7_class_instance *pNextObj = 0;
		ph7_hashmap *pNextMap = 0;
		int bScalar = 0;
		if( pThis->iFlags & VM_INSTANCE_LAZY_GHOST ){
			/* php's get_properties initializes a lazy object first */
			rc = PH7_ClassInstanceLazyTouch(pVm,pCtx,pThis);
			if( rc != SXRET_OK ){
				break;
			}
		}
		/* ...and a lazy proxy's properties are its real instance's */
		pThis = PH7_ClassInstanceLazyTarget(pVm,pThis);
		PH7_ClassInstanceIterOpen(pThis,&sIter);
		while((pEntry = PH7_ClassInstanceIterNext(&sIter)) != 0 ){
			VmClassAttr *pVmAttr = (VmClassAttr *)pEntry->pUserData;
			ph7_value *apCbArg[3];
			ph7_value *pValue;
			ph7_value *pSrc;
			if( !PH7_ClassInstanceAttrPresented(pVmAttr) ){
				continue;
			}
			pValue = PH7_ClassInstanceExtractAttrValue(pThis,pVmAttr);
			if( pValue == 0 ){
				continue;
			}
			if( bRecursive && (pValue->iFlags & MEMOBJ_HASHMAP) ){
				/* php descends into ARRAY values only: a property holding an OBJECT
				 * reaches the callback as a leaf. */
				rc = HashmapWalkNested(pCtx,pValue,pCallback,pUserData);
				if( PH7_CALLBACK_UNWOUND(rc) ){
					break;
				}
				rc = PH7_OK;
			}else{
				PH7_ClassInstanceAttrKey(pThis,pVmAttr,&sKey);
				apCbArg[0] = pValue;
				apCbArg[1] = &sKey;
				apCbArg[2] = pUserData;
				rc = PH7_VmCallCallbackByValue(pVm,pCallback,pUserData ? 3 : 2,
					apCbArg,0,1u /* the PROPERTY really is by reference */);
				if( PH7_CALLBACK_UNWOUND(rc) ){
					/* The callback did not return -- a throw of its own, or the TypeError
					 * a typed property raised on the write-back. php stops there too:
					 * the properties after it are not visited. */
					break;
				}
				rc = PH7_OK;
			}
			/* php re-reads the walked variable after every element: given another
			 * object it walks that one from its first property, given an array it
			 * walks on from the array's internal pointer, and given anything else
			 * it stops with a TypeError */
			if( nSrcIdx == SXU32_HIGH ){
				continue;
			}
			pSrc = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nSrcIdx);
			if( pSrc == 0 || ((pSrc->iFlags & MEMOBJ_OBJ) && (ph7_class_instance *)pSrc->x.pOther == pVar) ){
				continue;
			}
			if( nGlobal >= 0 && !HashmapGlobalVarIs(pVm,zGlobal,nGlobal,nSrcIdx) ){
				/* the global was unset: the walk goes on in what it holds */
				nSrcIdx = SXU32_HIGH;
				continue;
			}
			if( pSrc->iFlags & MEMOBJ_OBJ ){
				pNextObj = (ph7_class_instance *)pSrc->x.pOther;
				pNextObj->iRef++;
			}else if( pSrc->iFlags & MEMOBJ_HASHMAP ){
				PH7_HashmapCowSeparate(pVm,pSrc);
				pNextMap = (ph7_hashmap *)pSrc->x.pOther;
				pNextMap->iRef++;
			}else{
				bScalar = 1;
			}
			break;
		}
		PH7_ClassInstanceIterClose(pThis,&sIter);
		/* Whatever held the object walked so far lets go of it now: the variable
		 * already did, so a reassigned object is destroyed here, before the walk
		 * moves on (php: when the callback reassigns it). */
		if( pHold && (pHold->iFlags & MEMOBJ_OBJ) && (ph7_class_instance *)pHold->x.pOther == pVar
		 && (pNextObj || pNextMap || bScalar) ){
			/* (only a COPY still holding the old object: never the variable itself) */
			PH7_MemObjRelease(pHold);
		}
		pHold = 0;
		if( bOwnRef ){
			PH7_ClassInstanceUnref(pVar);
		}
		bOwnRef = 0;
		pThis = 0;
		if( pNextObj ){
			pThis = pNextObj;
			bOwnRef = 1;
		}else if( pNextMap ){
			rc = HashmapWalkLive(pCtx,pNextMap,nSrcIdx,pCallback,pUserData,bRecursive,1);
			PH7_HashmapUnref(pNextMap);
		}else if( bScalar ){
			rc = PH7_VmThrowException(pCtx,"TypeError","Iterated value is no longer an array or object");
		}
	}
	if( pThis && bOwnRef ){
		PH7_ClassInstanceUnref(pThis);   /* (left by a lazy-initialization failure) */
	}
	PH7_MemObjRelease(&sKey);
	return rc;
}
PH7_PRIVATE int ph7_hashmap_walk(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_value *pUserData;
	ph7_hashmap *pMap;
	if( nArg < 2 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_walk() expects at least 2 arguments, %d given",
			nArg
			);
	}
	if( nArg > 3 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_walk() expects at most 3 arguments, %d given",
			nArg
			);
	}
	if( !ph7_value_is_array(apArg[0]) && !ph7_value_is_object(apArg[0]) ){
		/* php's declared type is `object|array` and its refusal names only the
		 * array half -- the sentence an ordinary caller meets. */
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_walk(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	{
		sxi32 rcCb = PH7_CheckCallbackArg(pCtx,apArg[1],2,"callback",FALSE);
		if( rcCb != PH7_OK ){ return rcCb; }
	}
	pUserData = nArg > 2 ? apArg[2] : 0;
	if( ph7_value_is_object(apArg[0]) ){
		sxi32 rcObj = HashmapWalkObject(pCtx,(ph7_class_instance *)apArg[0]->x.pOther,apArg[0],0,
			HashmapWalkSourceSlot(pCtx->pVm,apArg[0]),apArg[1],pUserData,0);
		if( PH7_CALLBACK_UNWOUND(rcObj) ){
			return rcObj;
		}
		ph7_result_bool(pCtx,1);
		return PH7_OK;
	}
	/* Point to the internal representation of the input hashmap */
	PH7_HashmapCowSeparate(pCtx->pVm, apArg[0]);
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Perform the desired operation */
	{
		sxi32 rcW = HashmapWalkLive(pCtx,pMap,HashmapWalkSourceSlot(pCtx->pVm,apArg[0]),
			apArg[1],pUserData,0,0);
		if( PH7_CALLBACK_UNWOUND(rcW) ){
			/* The callback did not return: propagate so the dispatcher unwinds. */
			return rcW;
		}
	}
	/* All done, return TRUE */
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * The slot of the VARIABLE an array_walk()/array_walk_recursive() argument was
 * passed from, when the walk is to follow it, or SXU32_HIGH. php re-reads the walked
 * variable after every element; only a callback that reaches the variable can give it
 * another value, and every such variable -- a `use (&$a)` capture, a static, a
 * property -- lives in a slot pinned past its frame, which therefore cannot be freed
 * and handed to something else while the walk still reads it.
 */
static SyHash * HashmapGlobalVars(ph7_vm *pVm)
{
	VmFrame *pFrame = pVm->pFrame;
	if( pFrame == 0 ){
		return 0;
	}
	while( pFrame->pParent ){
		pFrame = pFrame->pParent;
	}
	return &pFrame->hVar;
}
/*
 * The NAME of the global-scope variable living in slot nIdx, copied into zBuf:
 * its length, or -1 when no global variable lives there (or the name is too
 * long to keep). Walked without the table's own loop cursor, which a caller may
 * be using.
 */
static int HashmapGlobalVarName(ph7_vm *pVm,sxu32 nIdx,char *zBuf,int nBuf)
{
	SyHash *pVars = HashmapGlobalVars(pVm);
	SyHashEntry *pEntry;
	if( pVars == 0 ){
		return -1;
	}
	for( pEntry = SyHashFirstEntry(pVars) ; pEntry ; pEntry = SyHashEntryNext(pEntry) ){
		if( (sxu32)SX_PTR_TO_INT(pEntry->pUserData) == nIdx ){
			if( (int)pEntry->nKeyLen > nBuf ){
				return -1;
			}
			SyMemcpy(pEntry->pKey,zBuf,pEntry->nKeyLen);
			return (int)pEntry->nKeyLen;
		}
	}
	return -1;
}
/* Does the global variable zName still live in slot nIdx? */
static int HashmapGlobalVarIs(ph7_vm *pVm,const char *zName,int nName,sxu32 nIdx)
{
	SyHash *pVars = HashmapGlobalVars(pVm);
	SyHashEntry *pEntry = pVars ? SyHashGet(pVars,(const void *)zName,(sxu32)nName) : 0;
	return pEntry != 0 && (sxu32)SX_PTR_TO_INT(pEntry->pUserData) == nIdx;
}
static sxu32 HashmapWalkSourceSlot(ph7_vm *pVm,ph7_value *pArg)
{
	ph7_value *pSrc;
	/* ...and a variable of the GLOBAL scope, whose slot lives as long as the
	 * script does: a callback reaches it with `global` or $GLOBALS */
	char zName[128];
	if( pArg->nIdx == SXU32_HIGH
	 || (!PH7_VmSlotKeepPinned(pVm,pArg->nIdx)
	     && HashmapGlobalVarName(pVm,pArg->nIdx,zName,(int)sizeof(zName)) < 0) ){
		return SXU32_HIGH;
	}
	pSrc = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pArg->nIdx);
	if( pSrc == 0 || (pSrc->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ)) == 0 || pSrc->x.pOther != pArg->x.pOther ){
		return SXU32_HIGH;
	}
	return pArg->nIdx;
}
/*
 * Apply a user function to every member of an array: the walk of array_walk() and,
 * with bRecursive, of array_walk_recursive() (refer to their implementations).
 *
 * Each level walks its map LIVE, as php does, holding it by reference: what the
 * callback appends is visited, what it removes is not, and a write it makes through
 * the array's own variable lands in this map. The walk is a registered by-reference
 * step, as a `foreach (... as &$v)` is: its private cursor is moved past a node the
 * callback unlinks and re-armed by an append, and the step stops the reference the
 * argument holds from counting as a sharer, so such a write does not separate the
 * variable from the map being walked.
 *
 * At the top level the walk follows the variable it was handed (nSrcIdx, see
 * HashmapWalkSourceSlot): given another array, it walks on in that one from its
 * internal pointer; given an object, it walks that object's properties; given
 * anything else, php's TypeError ends it.
 *
 * A nested array (bRecursive) is entered through HashmapWalkNested. There is no
 * depth limit.
 */
static sxi32 HashmapWalkLive(
	ph7_context *pCtx,    /* Call context */
	ph7_hashmap *pMap,    /* Target hashmap */
	sxu32 nSrcIdx,        /* The walked variable's slot, or SXU32_HIGH */
	ph7_value *pCallback, /* User callback */
	ph7_value *pUserData, /* Callback private data */
	int bRecursive,       /* array_walk_recursive(): descend into ARRAY values */
	int bAtPointer        /* start at the map's internal pointer, not its first entry */
	)
{
	ph7_vm *pVm = pMap->pVm;
	ph7_hashmap *pHeld = 0;           /* a map the walk moved onto, held for it */
	ph7_class_instance *pObj = 0;     /* an object the variable was given */
	ph7_hashmap_node *pEntry;
	ph7_foreach_step sStep;
	ph7_value *apCbArg[3];
	ph7_value *pValue,sKey;
	char zGlobal[128];
	int nGlobal = -1;                 /* the walked GLOBAL variable's name length, or -1 */
	sxi32 rc = PH7_OK;
	if( bRecursive && PH7_VmCStackExhausted(pVm,PH7_WALK_STACK_SLACK) ){
		/* nested past the native stack: php's Error, before this level starts */
		return PH7_VmThrowStackSizeError(pVm);
	}
	PH7_MemObjInit(pVm,&sKey);
	sKey.nIdx = SXU32_HIGH; /* Mark as constant */
	if( nSrcIdx != SXU32_HIGH && !PH7_VmSlotKeepPinned(pVm,nSrcIdx) ){
		/* a global variable's slot is NOT pinned: unset() frees it and the next
		 * variable may take it, so the walk keeps the name to tell the two apart */
		nGlobal = HashmapGlobalVarName(pVm,nSrcIdx,zGlobal,(int)sizeof(zGlobal));
		if( nGlobal < 0 ){
			nSrcIdx = SXU32_HIGH;
		}
	}
	SyZero(&sStep,sizeof(sStep));
	sStep.iFlags = PH7_4EACH_STEP_HASHMAP|PH7_4EACH_STEP_REF|PH7_4EACH_STEP_NOHOLD;
	if( nSrcIdx != SXU32_HIGH ){
		/* A write that separates the variable carries the walk into its copy */
		sStep.iFlags |= PH7_4EACH_STEP_VARSRC;
		sStep.nSrcSlot = nSrcIdx;
	}
	sStep.xIter.pMap = pMap;
	PH7_HashmapRegisterForeachStep(pMap,&sStep);
	if( bAtPointer ){
		/* a walk the variable moved onto: php goes on from the array's pointer */
		sStep.pCursor = pMap->bCurOff ? 0 : pMap->pCur;
	}
	while( (pEntry = sStep.pCursor) != 0 ){
		ph7_value *pSrc;
		/* Step past this entry first: the callback may unlink it, or the next */
		sStep.pCursor = pEntry->pPrev; /* Reverse link */
		/* Extract the node value */
		pValue = HashmapExtractNodeValue(pEntry);
		if( pValue == 0 ){
			continue;
		}
		if( bRecursive && (pValue->iFlags & MEMOBJ_HASHMAP) ){
			rc = HashmapWalkNested(pCtx,pValue,pCallback,pUserData);
		}else{
			/* Extract the node key */
			PH7_HashmapExtractNodeKey(pEntry,&sKey);
			/* Invoke the supplied callback */
			apCbArg[0] = pValue;
			apCbArg[1] = &sKey;
			apCbArg[2] = pUserData;
			rc = PH7_VmCallCallbackByValue(pVm,pCallback,pUserData ? 3 : 2,
				apCbArg,0,1u /* the ELEMENT really is by reference */);
			PH7_MemObjRelease(&sKey);
		}
		if( PH7_CALLBACK_UNWOUND(rc) ){
			/* The callback did not return: propagate so the dispatcher unwinds. */
			break;
		}
		rc = PH7_OK;
		if( sStep.xIter.pMap != pMap ){
			/* A separation moved the walk into the variable's copy, which nothing
			 * but the variable holds: hold it for the walk */
			if( pHeld ){
				PH7_HashmapUnref(pHeld);
			}
			pMap = pHeld = sStep.xIter.pMap;
			pHeld->iRef++;
		}
		if( nSrcIdx == SXU32_HIGH ){
			continue;
		}
		pSrc = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nSrcIdx);
		if( pSrc == 0 || ((pSrc->iFlags & MEMOBJ_HASHMAP) && (ph7_hashmap *)pSrc->x.pOther == pMap) ){
			continue;
		}
		if( nGlobal >= 0 && !HashmapGlobalVarIs(pVm,zGlobal,nGlobal,nSrcIdx) ){
			/* the global was unset (its slot perhaps taken by another): php's
			 * walk holds the reference it was handed and goes on in what that
			 * reference holds -- the map already being walked */
			nSrcIdx = SXU32_HIGH;
			sStep.iFlags &= ~PH7_4EACH_STEP_VARSRC;
			sStep.nSrcSlot = SXU32_HIGH;
			continue;
		}
		/* The variable was given something else */
		if( pSrc->iFlags & MEMOBJ_HASHMAP ){
			PH7_HashmapUnregisterForeachStep(pMap,&sStep);
			if( pHeld ){
				PH7_HashmapUnref(pHeld);
			}
			/* Separated, as the walk's own array was at the start */
			PH7_HashmapCowSeparate(pVm,pSrc);
			pMap = pHeld = (ph7_hashmap *)pSrc->x.pOther;
			pHeld->iRef++;
			sStep.xIter.pMap = pMap;
			PH7_HashmapRegisterForeachStep(pMap,&sStep);
			sStep.pCursor = pMap->bCurOff ? 0 : pMap->pCur;
		}else if( pSrc->iFlags & MEMOBJ_OBJ ){
			pObj = (ph7_class_instance *)pSrc->x.pOther;
			pObj->iRef++;
			break;
		}else{
			rc = PH7_VmThrowException(pCtx,"TypeError","Iterated value is no longer an array or object");
			break;
		}
	}
	PH7_HashmapUnregisterForeachStep(pMap,&sStep);
	if( pHeld ){
		PH7_HashmapUnref(pHeld);
	}
	if( pObj ){
		/* (the reference taken above is the walk's own from here on) */
		rc = HashmapWalkObject(pCtx,pObj,0,1,nSrcIdx,pCallback,pUserData,bRecursive);
	}
	return rc;
}
/*
 * Enter the ARRAY held by pValue (an element of a walked array, or a walked
 * object's property): separate it, hold it and mark it for the walk.
 */
static sxi32 HashmapWalkNested(
	ph7_context *pCtx,    /* Call context */
	ph7_value *pValue,    /* The slot holding the nested array */
	ph7_value *pCallback, /* User callback */
	ph7_value *pUserData  /* Callback private data */
	)
{
	ph7_hashmap *pSub;
	sxi32 rc;
	PH7_HashmapCowSeparate(pCtx->pVm,pValue);
	pSub = (ph7_hashmap *)pValue->x.pOther;
	if( pSub->iFlags & HASHMAP_WALKING ){
		return PH7_VmThrowException(pCtx,"Error","Recursion detected");
	}
	pSub->iRef++;
	pSub->iFlags |= HASHMAP_WALKING;
	rc = HashmapWalkLive(pCtx,pSub,SXU32_HIGH,pCallback,pUserData,1,0);
	pSub->iFlags &= ~HASHMAP_WALKING;
	PH7_HashmapUnref(pSub);
	return rc;
}
/*
 * bool array_walk_recursive(array &$array, callback $funcname [, mixed $userdata])
 *  Apply a user function recursively to every member of an array.
 * Parameters
 *  $array
 *   The input array.
 *  $funcname
 *   Typically, funcname takes on two parameters. The array parameter's value being
 *   the first, and the key/index second.
 * Note:
 *  If funcname needs to be working with the actual values of the array, specify the first
 *  parameter of funcname as a reference. Then, any changes made to those elements will
 *  be made in the original array itself.
 *  $userdata
 *   If the optional userdata parameter is supplied, it will be passed as the third parameter
 *   to the callback funcname.
 * Return
 *  Returns TRUE on success or FALSE on failure.
 */
PH7_PRIVATE int ph7_hashmap_walk_recursive(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap *pMap;
	if( nArg < 2 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_walk_recursive() expects at least 2 arguments, %d given",
			nArg
			);
	}
	if( nArg > 3 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_walk_recursive() expects at most 3 arguments, %d given",
			nArg
			);
	}
	if( !ph7_value_is_array(apArg[0]) && !ph7_value_is_object(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_walk_recursive(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	{
		sxi32 rcCb = PH7_CheckCallbackArg(pCtx,apArg[1],2,"callback",FALSE);
		if( rcCb != PH7_OK ){ return rcCb; }
	}
	if( ph7_value_is_object(apArg[0]) ){
		sxi32 rcObj = HashmapWalkObject(pCtx,(ph7_class_instance *)apArg[0]->x.pOther,apArg[0],0,
			HashmapWalkSourceSlot(pCtx->pVm,apArg[0]),apArg[1],nArg > 2 ? apArg[2] : 0,1);
		if( PH7_CALLBACK_UNWOUND(rcObj) ){
			return rcObj;
		}
		ph7_result_bool(pCtx,1);
		return PH7_OK;
	}
	/* Point to the internal representation of the input hashmap */
	PH7_HashmapCowSeparate(pCtx->pVm, apArg[0]);
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	/* Perform the desired operation */
	{
		sxi32 rcW = HashmapWalkLive(pCtx,pMap,HashmapWalkSourceSlot(pCtx->pVm,apArg[0]),
			apArg[1],nArg > 2 ? apArg[2] : 0,1,0);
		if( PH7_CALLBACK_UNWOUND(rcW) ){
			/* The callback did not return: propagate so the dispatcher unwinds. */
			return rcW;
		}
	}
	/* All done, return TRUE */
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * bool array_is_list(array $array)
 *  Checks whether a given array is a list: its keys consist of consecutive
 *  integers starting at 0. An empty array is a list.
 * Return
 *  TRUE if the array is a list, FALSE otherwise.
 */
/*
 * Return TRUE if the given hashmap is a "list" [i.e: its keys are the
 * consecutive integers 0,1,2,... with no gaps]. An empty map is a list.
 * Shared by array_is_list() and the JSON encoder (vm_json.c).
 */
PH7_PRIVATE int PH7_HashmapIsList(ph7_hashmap *pMap)
{
	ph7_hashmap_node *pNode = pMap->pFirst;
	sxi64 iExpect = 0;
	sxu32 n;
	for( n = 0 ; n < pMap->nEntry ; ++n ){
		if( pNode->iType != HASHMAP_INT_NODE || pNode->xKey.iKey != iExpect ){
			/* A non-integer key or a gap in the sequence: not a list */
			return 0;
		}
		++iExpect;
		pNode = pNode->pPrev; /* Reverse link */
	}
	return 1;
}
PH7_PRIVATE int ph7_hashmap_is_list(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_is_list() expects exactly 1 argument, 0 given"
			);
	}
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_is_list(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	ph7_result_bool(pCtx,PH7_HashmapIsList((ph7_hashmap *)apArg[0]->x.pOther));
	return PH7_OK;
}
/*
 * mixed array_first(array $array)
 * mixed array_last(array $array)
 *  Return the value of the first (respectively last) element of the array,
 *  or NULL when the array is empty. The internal array pointer is left
 *  untouched (unlike reset()/end()).
 */
static int HashmapFirstLast(ph7_context *pCtx,int nArg,ph7_value **apArg,int bLast)
{
	char zGiven[64];
	ph7_hashmap *pMap;
	ph7_hashmap_node *pNode;
	ph7_value *pVal;
	const char *zName = bLast ? "array_last" : "array_first";
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"%s() expects exactly 1 argument, 0 given",
			zName
			);
	}
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"%s(): Argument #1 ($array) must be of type array, %s given",
			zName,
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	pNode = bLast ? pMap->pLast : pMap->pFirst;
	if( pNode == 0 ){
		/* Empty array: PHP returns NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	pVal = HashmapExtractNodeValue(pNode);
	if( pVal ){
		ph7_result_value(pCtx,pVal);
	}else{
		ph7_result_null(pCtx);
	}
	return PH7_OK;
}
PH7_PRIVATE int ph7_hashmap_first(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return HashmapFirstLast(pCtx,nArg,apArg,0);
}
PH7_PRIVATE int ph7_hashmap_last(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return HashmapFirstLast(pCtx,nArg,apArg,1);
}
/*
 * int|string|null array_key_first(array $array)
 * int|string|null array_key_last(array $array)
 *  Return the key of the first (respectively last) element of the array,
 *  or NULL when the array is empty. The internal array pointer is left
 *  untouched.
 */
static int HashmapKeyFirstLast(ph7_context *pCtx,int nArg,ph7_value **apArg,int bLast)
{
	char zGiven[64];
	ph7_hashmap *pMap;
	ph7_hashmap_node *pNode;
	const char *zName = bLast ? "array_key_last" : "array_key_first";
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"%s() expects exactly 1 argument, 0 given",
			zName
			);
	}
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"%s(): Argument #1 ($array) must be of type array, %s given",
			zName,
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	pNode = bLast ? pMap->pLast : pMap->pFirst;
	if( pNode == 0 ){
		/* Empty array: PHP returns NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	HashmapResultNodeKey(pCtx,pNode);
	return PH7_OK;
}
PH7_PRIVATE int ph7_hashmap_key_first(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return HashmapKeyFirstLast(pCtx,nArg,apArg,0);
}
PH7_PRIVATE int ph7_hashmap_key_last(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return HashmapKeyFirstLast(pCtx,nArg,apArg,1);
}
/*
 * array_column()'s read of an OBJECT row, which php makes with the object's two property
 * questions and not a table lookup: has_property in "exists" mode first -- a property
 * visible from the calling scope and initialized, null included, with no magic consulted
 * -- then in "isset" mode, which is where __isset is asked (for a name that is absent
 * or inaccessible here), and only on a yes read_property, which is the slot,
 * or __get, or the plain read's own warning or Error. PHL looked the name up in the slot
 * table alone, so a public-by-magic column was dropped, a private or protected one was
 * handed out from outside its class, and an uninitialized typed one read as null.
 *
 * Answers 1 with the value copied into pOut, 0 when the row has no such column, or the
 * PH7_EXCEPTION/PH7_ABORT of a magic method, a get hook or a read that threw.
 */
static sxi32 HashmapColumnFetchProp(ph7_context *pCtx,ph7_class_instance *pThis,const SyString *pName,ph7_value *pOut)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class *pClass = pThis->pClass;
	SyHashEntry *pEntry;
	VmClassAttr *pVmAttr = 0;
	int bAccess = 0;
	sxi32 rc;
	if( PH7_ClassNativePropOwns(pThis,pName) ){
		/* A native class's own property handler answers both questions for the
		 * names it carries; the magic dispatch routes a read straight to it. */
		rc = PH7_ClassInstanceCallMagicMethod(pVm,pClass,pThis,"__get",sizeof("__get")-1,pName,pOut);
		if( rc == PH7_EXCEPTION || rc == PH7_ABORT ){
			return rc;
		}
		return 1;
	}
	pEntry = PH7_ClassInstanceScopedAttrEntry(pVm,pThis,pName->zString,pName->nByte,
		pName->nByte > 0 ? SyHashKey(&pThis->hAttr,(const void *)pName->zString,pName->nByte) : 0);
	if( pEntry ){
		pVmAttr = (VmClassAttr *)pEntry->pUserData;
		if( PH7_ATTR_UNPRESENTED(pVmAttr) ){
			pVmAttr = 0; /* a static is the class's: not found through an instance */
		}else{
			bAccess = PH7_VmClassAttrAccess(pVm,pClass,pVmAttr->pAttr,FALSE);
		}
	}
	if( pVmAttr && bAccess && PH7_ClassAttrUninitializedForRead(pVmAttr) ){
		/* A typed property never written: php's has_property answers no in both
		 * modes and skips __isset for it. */
		return 0;
	}
	if( pVmAttr == 0 || !bAccess ){
		/* "exists" said no: "isset" asks __isset, unless this very name's own
		 * __isset is what is running. */
		ph7_value sIsset;
		int bSet;
		if( PH7_ClassExtractMethod(pClass,"__isset",sizeof("__isset")-1) == 0
		 || VmMagicGuardHeld(pVm,(void *)pThis,pName,'i') ){
			return 0;
		}
		PH7_MemObjInit(pVm,&sIsset);
		VmMagicGuardPush(pVm,(void *)pThis,pName,'i');
		rc = PH7_ClassInstanceCallMagicMethod(pVm,pClass,pThis,"__isset",sizeof("__isset")-1,pName,&sIsset);
		VmMagicGuardPop(pVm);
		bSet = ph7_value_to_bool(&sIsset);
		PH7_MemObjRelease(&sIsset);
		if( rc == PH7_EXCEPTION || rc == PH7_ABORT ){
			return rc;
		}
		if( !bSet ){
			return 0;
		}
		/* read_property, for a name the slot table cannot answer from here. */
		if( PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1)
		 && !VmMagicGuardHeld(pVm,(void *)pThis,pName,'g') ){
			VmMagicGuardPush(pVm,(void *)pThis,pName,'g');
			rc = PH7_ClassInstanceCallMagicMethod(pVm,pClass,pThis,"__get",sizeof("__get")-1,pName,pOut);
			VmMagicGuardPop(pVm);
			if( rc == PH7_EXCEPTION || rc == PH7_ABORT ){
				return rc;
			}
			return 1;
		}
		if( pVmAttr ){
			ph7_class *pOwner = PH7_VmMemberOwnerClass(pVmAttr->pAttr->pDeclClass,PH7_VmAttrOwner(pVmAttr));
			return PH7_VmThrowException(pCtx,"Error","Cannot access %s property %z::$%z",
				pVmAttr->pAttr->iProtection == PH7_CLASS_PROT_PRIVATE ? "private" : "protected",
				&pOwner->sDisp,&pVmAttr->pAttr->sName);
		}
		VmErrorFormat(pVm,PH7_CTX_WARNING,"Undefined property: %z::$%z",&pClass->sDisp,pName);
		PH7_MemObjRelease(pOut);
		return 1;
	}
	rc = PH7_VmHookGetAttrValue(pThis,pVmAttr,pOut);
	if( rc == SXERR_NOTFOUND ){
		ph7_value *pValue = PH7_ClassInstanceExtractAttrValue(pThis,pVmAttr);
		if( pValue ){
			PH7_MemObjStore(pValue,pOut);
		}
		return 1;
	}
	if( rc != SXRET_OK ){
		return rc;
	}
	return 1;
}
/*
 * Fetch the element identified by 'pKey' from 'pRow', which may be either an
 * array (hashmap lookup) or an object (the property read above). Used by
 * array_column() for both the column value and the index key.
 * Answers the value -- borrowed from an array row, or pTmp (an initialized value
 * the caller owns) for an object row -- or NULL when the row is not a container
 * or has no such element. *pRc takes a throw from an object row's read.
 */
static ph7_value * HashmapColumnFetch(ph7_context *pCtx,ph7_value *pRow,ph7_value *pKey,ph7_value *pTmp,sxi32 *pRc)
{
	*pRc = PH7_OK;
	if( ph7_value_is_array(pRow) ){
		ph7_hashmap_node *pNode;
		if( PH7_HashmapLookup((ph7_hashmap *)pRow->x.pOther,pKey,&pNode) == SXRET_OK ){
			return HashmapExtractNodeValue(pNode);
		}
	}else if( ph7_value_is_object(pRow) ){
		ph7_value sName;
		SyString sStr;
		sxi32 rc;
		/* Stringify a *copy* of the key (objects address properties by name);
		 * never mutate pKey itself or the array-lookup path would break. */
		PH7_MemObjInit(pCtx->pVm,&sName);
		PH7_MemObjStore(pKey,&sName);
		PH7_MemObjToString(&sName);
		SyStringInitFromBuf(&sStr,SyBlobData(&sName.sBlob),SyBlobLength(&sName.sBlob));
		rc = HashmapColumnFetchProp(pCtx,(ph7_class_instance *)pRow->x.pOther,&sStr,pTmp);
		PH7_MemObjRelease(&sName);
		if( rc == 1 ){
			return pTmp;
		}
		if( rc != 0 ){
			*pRc = rc;
		}
	}
	return 0;
}
/*
 * array array_column(array $array, int|string|null $column_key, int|string|null $index_key = null)
 *  Returns the values from a single column of the input, identified by
 *  $column_key. Optionally indexes the result by the $index_key column.
 *  A NULL $column_key collects the whole row. Rows missing the column are
 *  skipped; rows missing the index key are appended with a numeric key.
 *  Each row may be an array or an object.
 */
PH7_PRIVATE int ph7_hashmap_column(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	ph7_hashmap_node *pNode;
	ph7_hashmap *pMap;
	ph7_value *pArray;
	ph7_value *pRow;
	ph7_value *pCol;
	ph7_value *pIdx;
	ph7_value sColTmp,sIdxTmp;
	sxi32 rc = PH7_OK;
	int bWantCol;
	int bWantIdx;
	sxu32 n;
	if( nArg < 2 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"array_column() expects at least 2 arguments, %d given",
			nArg
			);
	}
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"array_column(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* A NULL column_key means "collect the entire row". */
	bWantCol = !ph7_value_is_null(apArg[1]);
	bWantIdx = (nArg > 2 && !ph7_value_is_null(apArg[2]));
	PH7_MemObjInit(pCtx->pVm,&sColTmp);
	PH7_MemObjInit(pCtx->pVm,&sIdxTmp);
	pNode = pMap->pFirst;
	for( n = 0 ; n < pMap->nEntry ; ++n ){
		pRow = HashmapExtractNodeValue(pNode);
		pNode = pNode->pPrev; /* Advance now so 'continue' is safe */
		if( pRow == 0 ){
			continue;
		}
		PH7_MemObjRelease(&sColTmp);
		PH7_MemObjRelease(&sIdxTmp);
		if( bWantCol ){
			pCol = HashmapColumnFetch(pCtx,pRow,apArg[1],&sColTmp,&rc);
			if( rc != PH7_OK ){
				break;
			}
			if( pCol == 0 ){
				/* Row lacks the requested column: skip it (PHP semantics). */
				continue;
			}
		}else{
			pCol = pRow;
		}
		if( bWantIdx && ph7_value_is_object(pRow) && pCol != &sColTmp ){
			/* The index read of an object row can run user code (__isset, __get):
			 * hold the column by value across it, not by a borrowed pointer. */
			PH7_MemObjStore(pCol,&sColTmp);
			pCol = &sColTmp;
		}
		pIdx = bWantIdx ? HashmapColumnFetch(pCtx,pRow,apArg[2],&sIdxTmp,&rc) : 0;
		if( rc != PH7_OK ){
			break;
		}
		if( pIdx == 0 ){
			ph7_array_add_elem(pArray,0,pCol); /* Auto-index */
		}else if( pIdx->iFlags & (MEMOBJ_INT|MEMOBJ_STRING) ){
			/* Already a key php writes verbatim (a numeric string still folds in
			 * the insert): no diagnostic can fire, so keep the borrowed pointers.
			 * A WHOLE float lands here too — MemObjTryIntger caches MEMOBJ_INT
			 * beside MEMOBJ_REAL only when the int/real round trip is exact, which
			 * is the same float php keys silently; a LOSSY one never carries that
			 * bit and reaches the screen below. */
			ph7_array_add_elem(pArray,pIdx,pCol);
		}else{
			/* php screens the VALUE it is about to key the result by with the
			 * array-offset rules, exactly as `$out[$row[$index_key]] = …` would:
			 * an object (Stringable included) or an array is a TypeError, a
			 * resource warns and becomes its id, a null deprecates and reads "".
			 * PHL keyed by the string CAST instead, so an array row landed on the
			 * literal "Array" and a resource on "Resource id #N".
			 * Both values are copied out first — the screen's Error, warning or
			 * deprecation can reach a user error handler, and a borrowed
			 * ph7_value* does not survive one. */
			ph7_value sKey,sVal;
			sxi32 rcKey;
			PH7_MemObjInit(pCtx->pVm,&sKey);
			PH7_MemObjInit(pCtx->pVm,&sVal);
			PH7_MemObjStore(pIdx,&sKey);
			PH7_MemObjStore(pCol,&sVal);
			rcKey = PH7_VmArrayKeyArg(pCtx,&sKey,PH7_ARRAYKEY_OFFSET);
			if( rcKey != SXRET_OK ){
				PH7_MemObjRelease(&sKey);
				PH7_MemObjRelease(&sVal);
				rc = rcKey;
				break;
			}
			ph7_array_add_elem(pArray,&sKey,&sVal);
			PH7_MemObjRelease(&sKey);
			PH7_MemObjRelease(&sVal);
		}
	}
	PH7_MemObjRelease(&sColTmp);
	PH7_MemObjRelease(&sIdxTmp);
	if( rc != PH7_OK ){
		return rc;
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * Shared core for array_find/array_find_key/array_any/array_all (PHP 8.4).
 * Invokes $callback($value, $key) over each entry and reports the first node
 * whose truthiness equals 'bWant'. Propagates a callback exception as
 * PH7_EXCEPTION; sets *ppMatch to the matching node (or NULL if none).
 */
static sxi32 HashmapCallbackSearch(
	ph7_context *pCtx,int nArg,ph7_value **apArg,
	const char *zName,            /* Function name for diagnostics */
	int bWant,                    /* Truthiness being hunted for */
	ph7_hashmap_node **ppMatch    /* OUT: first matching node or NULL */
	)
{
	char zGiven[64];
	ph7_hashmap_node *pEntry;
	ph7_hashmap *pMap;
	ph7_value *pValue;
	ph7_value *apCbArg[2];
	ph7_value sKey;
	ph7_value sResult;
	sxi32 rc;
	sxu32 n;
	*ppMatch = 0;
	if( nArg < 2 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"%s() expects exactly 2 arguments, %d given",
			zName,nArg
			);
	}
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"%s(): Argument #1 ($array) must be of type array, %s given",
			zName,VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	{
		sxi32 rcCb = PH7_CheckCallbackArg(pCtx,apArg[1],2,"callback",FALSE);
		if( rcCb != PH7_OK ){ return rcCb; }
	}
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	pEntry = pMap->pFirst;
	PH7_MemObjInit(pMap->pVm,&sKey);
	sKey.nIdx = SXU32_HIGH;    /* Mark as constant */
	PH7_MemObjInit(pMap->pVm,&sResult);
	sResult.nIdx = SXU32_HIGH; /* Mark as constant */
	for( n = 0 ; n < pMap->nEntry ; ++n ){
		pValue = HashmapExtractNodeValue(pEntry);
		if( pValue ){
			/* The callback receives ($value, $key). */
			PH7_HashmapExtractNodeKey(pEntry,&sKey);
			apCbArg[0] = pValue;
			apCbArg[1] = &sKey;
			rc = PH7_VmCallCallbackByValue(pMap->pVm,apArg[1],2,apCbArg,&sResult,0);
			if( PH7_CALLBACK_UNWOUND(rc) ){
				/* The callback did not return: propagate so the dispatcher unwinds. */
				PH7_MemObjRelease(&sKey);
				PH7_MemObjRelease(&sResult);
				return rc;
			}
			if( rc == SXRET_OK && (ph7_value_to_bool(&sResult) ? 1 : 0) == bWant ){
				*ppMatch = pEntry;
				break;
			}
		}
		pEntry = pEntry->pPrev; /* Reverse link */
	}
	PH7_MemObjRelease(&sKey);
	PH7_MemObjRelease(&sResult);
	return PH7_OK;
}
/*
 * mixed array_find(array $array, callable $callback)
 *  Returns the value of the first element for which $callback($value,$key)
 *  is truthy, or NULL if none match.
 */
PH7_PRIVATE int ph7_hashmap_find(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap_node *pMatch;
	ph7_value *pVal;
	sxi32 rc;
	rc = HashmapCallbackSearch(pCtx,nArg,apArg,"array_find",1,&pMatch);
	if( rc != PH7_OK ){
		return rc;
	}
	if( pMatch && (pVal = HashmapExtractNodeValue(pMatch)) != 0 ){
		ph7_result_value(pCtx,pVal);
	}else{
		ph7_result_null(pCtx);
	}
	return PH7_OK;
}
/*
 * mixed array_find_key(array $array, callable $callback)
 *  Returns the key of the first element for which $callback($value,$key)
 *  is truthy, or NULL if none match.
 */
PH7_PRIVATE int ph7_hashmap_find_key(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap_node *pMatch;
	sxi32 rc;
	rc = HashmapCallbackSearch(pCtx,nArg,apArg,"array_find_key",1,&pMatch);
	if( rc != PH7_OK ){
		return rc;
	}
	if( pMatch == 0 ){
		ph7_result_null(pCtx);
	}else if( pMatch->iType == HASHMAP_INT_NODE ){
		ph7_result_int64(pCtx,pMatch->xKey.iKey);
	}else{
		ph7_result_string(pCtx,
			(const char *)SyBlobData(&pMatch->xKey.sKey),
			(int)SyBlobLength(&pMatch->xKey.sKey));
	}
	return PH7_OK;
}
/*
 * bool array_any(array $array, callable $callback)
 *  Returns TRUE if $callback($value,$key) is truthy for at least one element.
 *  FALSE for an empty array.
 */
PH7_PRIVATE int ph7_hashmap_any(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap_node *pMatch;
	sxi32 rc;
	rc = HashmapCallbackSearch(pCtx,nArg,apArg,"array_any",1,&pMatch);
	if( rc != PH7_OK ){
		return rc;
	}
	ph7_result_bool(pCtx,pMatch != 0);
	return PH7_OK;
}
/*
 * bool array_all(array $array, callable $callback)
 *  Returns TRUE if $callback($value,$key) is truthy for every element (and for
 *  an empty array). Hunts for the first falsy element: its absence means "all".
 */
PH7_PRIVATE int ph7_hashmap_all(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap_node *pMatch;
	sxi32 rc;
	rc = HashmapCallbackSearch(pCtx,nArg,apArg,"array_all",0,&pMatch);
	if( rc != PH7_OK ){
		return rc;
	}
	ph7_result_bool(pCtx,pMatch == 0);
	return PH7_OK;
}
/*
 * The iterator_*() family — walk a Traversable via the shared PH7_VmIteratorWalk
 * helper (the reusable form of the foreach Iterator protocol).
 */
/* Step shared by iterator_to_array (pArray set) and iterator_count (pArray NULL). */
struct IterCollect { ph7_context *pCtx; ph7_value *pArray; int bPreserve; sxi64 nCount; };
static sxi32 IterCollectStep(ph7_vm *pVm, ph7_value *pKey, ph7_value *pValue, void *pUserData)
{
	struct IterCollect *p = (struct IterCollect *)pUserData;
	(void)pVm;
	p->nCount++;
	if( p->pArray == 0 ){
		return SXRET_OK; /* iterator_count(): the key is never used */
	}
	if( p->bPreserve ){
		/* php stores the element under the iterator's OWN key with the array-offset
		 * rules `$a[$k] = v` applies (PH7_VmArrayKeyArg): an object or an array key
		 * is a TypeError, a resource warns and becomes its id, a null deprecates and
		 * reads "". Without them the string CAST decided the key, so a generator
		 * yielding an array or an object key landed on the literal "Array"/"Object"
		 * — a key php never writes, and for an object one it refuses.
		 * pKey is the walk's own temporary, so the resource rewrite is in place. */
		sxi32 rcKey = PH7_VmArrayKeyArg(p->pCtx,pKey,PH7_ARRAYKEY_OFFSET);
		if( rcKey != SXRET_OK ){
			return rcKey;
		}
		ph7_array_add_elem(p->pArray, pKey, pValue); /* later wins on collision */
	}else{
		ph7_array_add_elem(p->pArray, 0, pValue);    /* auto-assigned int index */
	}
	return SXRET_OK;
}
/*
 * array iterator_to_array(Traversable|array $iterator, bool $preserve_keys = true)
 */
PH7_PRIVATE int ph7_iterator_to_array(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	char zGiven[64];
	struct IterCollect sCol;
	ph7_value *pArray;
	sxi32 rc;
	if( nArg < 1 ){ ph7_result_null(pCtx); return PH7_OK; }
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){ ph7_result_null(pCtx); return PH7_OK; }
	sCol.pCtx = pCtx;
	sCol.pArray = pArray;
	sCol.bPreserve = (nArg > 1) ? ph7_value_to_bool(apArg[1]) : 1;
	sCol.nCount = 0;
	if( ph7_value_is_array(apArg[0]) ){
		/* PHP 8.2 accepts a plain array: copy it (preserving or renumbering keys). */
		ph7_hashmap *pMap = (ph7_hashmap *)apArg[0]->x.pOther;
		ph7_hashmap_node *pEntry = pMap->pFirst;
		sxu32 n;
		for( n = 0 ; n < pMap->nEntry ; n++ ){
			ph7_value sKey, *pVal;
			PH7_MemObjInit(pCtx->pVm,&sKey);
			PH7_HashmapExtractNodeKey(pEntry,&sKey);
			pVal = (ph7_value *)PH7_MemObjAt(&pCtx->pVm->aMemObj,pEntry->nValIdx);
			if( pVal ){ PH7_HashmapCopyElem((ph7_hashmap *)pArray->x.pOther, sCol.bPreserve ? &sKey : 0, pEntry); }
			PH7_MemObjRelease(&sKey);
			pEntry = pEntry->pPrev;
		}
		ph7_result_value(pCtx,pArray);
		return PH7_OK;
	}
	rc = PH7_VmIteratorWalk(pCtx->pVm, apArg[0], IterCollectStep, &sCol);
	if( rc == PH7_EXCEPTION || rc == PH7_ABORT ){ return rc; }
	if( rc == SXERR_NOTIMPLEMENTED ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"iterator_to_array(): Argument #1 ($iterator) must be of type Traversable|array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven)));
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * int iterator_count(Traversable|array $iterator)
 */
PH7_PRIVATE int ph7_iterator_count(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	char zGiven[64];
	struct IterCollect sCol;
	sxi32 rc;
	if( nArg < 1 ){ ph7_result_int(pCtx,0); return PH7_OK; }
	if( ph7_value_is_array(apArg[0]) ){
		ph7_result_int64(pCtx, (ph7_int64)((ph7_hashmap *)apArg[0]->x.pOther)->nEntry);
		return PH7_OK;
	}
	sCol.pCtx = pCtx; sCol.pArray = 0; sCol.bPreserve = 0; sCol.nCount = 0;
	rc = PH7_VmIteratorWalk(pCtx->pVm, apArg[0], IterCollectStep, &sCol);
	if( rc == PH7_EXCEPTION || rc == PH7_ABORT ){ return rc; }
	if( rc == SXERR_NOTIMPLEMENTED ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"iterator_count(): Argument #1 ($iterator) must be of type Traversable|array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven)));
	}
	ph7_result_int64(pCtx, sCol.nCount);
	return PH7_OK;
}
/* iterator_apply step: call the fixed callback with $args each iteration. The
 * arg pointers are resolved fresh per step because the iterator's own methods
 * run user code between iterations, which can rewrite the arguments' storage.
 * It also used to move the pool, which P1's fixed segments took care of. */
struct IterApply { ph7_value *pCallback; ph7_value *pArgsArray; sxi64 nCount; };
static sxi32 IterApplyStep(ph7_vm *pVm, ph7_value *pKey, ph7_value *pValue, void *pUserData)
{
	struct IterApply *p = (struct IterApply *)pUserData;
	ph7_value sResult;
	SySet aArg;
	sxi32 rc;
	int bContinue;
	(void)pKey; (void)pValue; /* iterator_apply does NOT pass the element to the callback */
	SySetInit(&aArg,&pVm->sAllocator,sizeof(ph7_value *));
	if( p->pArgsArray && (p->pArgsArray->iFlags & MEMOBJ_HASHMAP) ){
		ph7_hashmap *pMap = (ph7_hashmap *)p->pArgsArray->x.pOther;
		ph7_hashmap_node *pEntry = pMap->pFirst;
		sxu32 n;
		for( n = 0 ; n < pMap->nEntry ; n++ ){
			ph7_value *pVal = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pEntry->nValIdx);
			if( pVal ){ SySetPut(&aArg,(const void *)&pVal); }
			pEntry = pEntry->pPrev;
		}
	}
	PH7_MemObjInit(pVm,&sResult);
	rc = PH7_VmCallCallbackByValue(pVm, p->pCallback, (int)SySetUsed(&aArg),
		(ph7_value **)SySetBasePtr(&aArg), &sResult, 0);
	SySetRelease(&aArg);
	if( rc == PH7_EXCEPTION || rc == PH7_ABORT ){ PH7_MemObjRelease(&sResult); return rc; }
	p->nCount++;
	PH7_MemObjToBool(&sResult);
	bContinue = (sResult.x.iVal != 0);
	PH7_MemObjRelease(&sResult);
	return bContinue ? SXRET_OK : SXERR_EOF; /* falsy return stops iteration */
}
/*
 * int iterator_apply(Traversable $iterator, callable $callback, array $args = [])
 */
PH7_PRIVATE int ph7_iterator_apply(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	char zGiven[64];
	struct IterApply sApp;
	sxi32 rc;
	if( nArg < 2 ){ ph7_result_int(pCtx,0); return PH7_OK; }
	{
		sxi32 rcCb = PH7_CheckCallbackArg(pCtx,apArg[1],2,"callback",FALSE);
		if( rcCb != PH7_OK ){ return rcCb; }
	}
	sApp.pCallback = apArg[1];
	sApp.pArgsArray = (nArg > 2 && ph7_value_is_array(apArg[2])) ? apArg[2] : 0;
	sApp.nCount = 0;
	rc = PH7_VmIteratorWalk(pCtx->pVm, apArg[0], IterApplyStep, &sApp);
	if( rc == PH7_EXCEPTION || rc == PH7_ABORT ){ return rc; }
	if( rc == SXERR_NOTIMPLEMENTED ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"iterator_apply(): Argument #1 ($iterator) must be of type Traversable, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven)));
	}
	ph7_result_int64(pCtx, sApp.nCount);
	return PH7_OK;
}

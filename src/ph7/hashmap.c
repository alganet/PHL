/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
/* range() formats the float variant of its max-array-size ValueError with libc
 * snprintf and parses numeric strings with libc strtod — the byte-exact-floats
 * rule (see builtin_math.c): SyBufferFormat/SyStrToReal are not correctly
 * rounded at extreme magnitudes. */
#include <stdio.h>  /* snprintf */
#include <stdlib.h> /* strtod */
/* This file implement generic hashmaps known as 'array' in the PHP world */
/* HASHMAP_INT_NODE / HASHMAP_BLOB_NODE (node key types) are declared in ph7int.h
 * alongside ph7_hashmap_node so name-forwarding builtins can classify keys. */
/* HASHMAP_NODE_FOREIGN_OBJ (node control flag) is declared in ph7int.h too. */
/*
 * Default hash function for int [i.e; 64-bit integer] keys.
 */
static sxu32 IntHash(sxi64 iKey)
{
	sxu64 uKey = (sxu64)iKey; /* unsigned mixing: shifting a negative key is UB */
	return (sxu32)(uKey ^ (uKey << 8) ^ (uKey >> 8));
}
/*
 * Default hash function for string/BLOB keys.
 */
static sxu32 BinHash(const void *pSrc,sxu32 nLen)
{
	register unsigned char *zIn = (unsigned char *)pSrc;
	unsigned char *zEnd;
	sxu32 nH = 5381;
	zEnd = &zIn[nLen];
	for(;;){
		if( zIn >= zEnd ){ break; } nH = nH * 33 + zIn[0] ; zIn++;
		if( zIn >= zEnd ){ break; } nH = nH * 33 + zIn[0] ; zIn++;
		if( zIn >= zEnd ){ break; } nH = nH * 33 + zIn[0] ; zIn++;
		if( zIn >= zEnd ){ break; } nH = nH * 33 + zIn[0] ; zIn++;
	}
	return nH;
}
/*
 * The hash a map ACTUALLY uses, spelled so the compiler can inline the body.
 *
 * Every map in the engine is built by PH7_NewHashmap(pVm,0,0) -- all 28 of its call
 * sites pass no hash functions -- so xIntHash is IntHash and xBlobHash is BinHash in
 * every array a PHP program can reach. Through the pointer, each of the 244 million
 * array subscript reads on the ecosystem gate's phpcs step paid a real indirect call
 * to reach three shifts (an int key) or a four-byte loop (a string key), and a body
 * behind a pointer the compiler cannot resolve is a body it cannot inline.
 *
 * The test keeps the pointer meaningful rather than deleting it: a map built with its
 * own hash still uses it, and the branch is perfectly predicted because nothing in the
 * tree takes the other arm. This is NOT the devirtualization that was measured and rejected --
 * that one was SyHash's xHash, where BOTH implementations are live (SyStrHash folds
 * case, SyBinHash does not) and the branch it added was a real one.
 */
#define HASHMAP_INT_HASH(pMap,iKey) \
	( (pMap)->xIntHash == IntHash ? IntHash(iKey) : (pMap)->xIntHash(iKey) )
#define HASHMAP_BLOB_HASH(pMap,pKey,nLen) \
	( (pMap)->xBlobHash == BinHash ? BinHash(pKey,nLen) : (pMap)->xBlobHash(pKey,nLen) )
/*
 * Return the total number of entries in a given hashmap.
 * If bRecursive is set to TRUE then recurse on hashmap entries.
 * Self-referential arrays are detected via the HASHMAP_COUNTING flag;
 * when a cycle is found the nested array is skipped and *pCycleDetected
 * counts it, so the caller can emit php's warning once per encounter as
 * php_count_recursive does. -1 says the native stack ran out instead.
 */
PH7_PRIVATE sxi64 HashmapCount(ph7_hashmap *pMap,int bRecursive,int *pCycleDetected)
{
	sxi64 iCount = 0;
	if( !bRecursive ){
		iCount = pMap->nEntry;
	}else{
		/* Recursive hashmap walk */
		ph7_hashmap_node *pEntry = pMap->pTail;
		ph7_value *pElem;
		sxu32 n = 0;
		if( PH7_VmCStackExhausted(pMap->pVm,PH7_WALK_STACK_SLACK) ){
			/* nested past the native stack: the caller raises php's Error (2) */
			if( pCycleDetected ){
				*pCycleDetected = -1;
			}
			return 0;
		}
		/* Mark this map as being counted */
		pMap->iFlags |= HASHMAP_COUNTING;
		for(;;){
			if( n >= pMap->nEntry ){
				break;
			}
			/* Point to the element value */
			pElem = (ph7_value *)PH7_MemObjAt(&pMap->pVm->aMemObj,
				pMap->bVec ? pMap->aVec[n] : pEntry->nValIdx);
			if( pElem ){
				if( pElem->iFlags & MEMOBJ_HASHMAP ){
					ph7_hashmap *pSub = (ph7_hashmap *)pElem->x.pOther;
					if( pSub->iFlags & HASHMAP_COUNTING ){
						/* Cycle detected — skip this entry */
						if( pCycleDetected && *pCycleDetected >= 0 ){
							(*pCycleDetected)++;
						}
					}else{
						iCount += HashmapCount(pSub,TRUE,pCycleDetected);
						if( pCycleDetected && *pCycleDetected < 0 ){
							break;
						}
					}
				}
			}
			/* Point to the next entry */
			if( !pMap->bVec ){
				pEntry = pEntry->pNext;
			}
			++n;
		}
		/* Clear the counting flag */
		pMap->iFlags &= ~HASHMAP_COUNTING;
		/* Update count */
		iCount += pMap->nEntry;
	}
	return iCount;
}
/*
 * Allocate a new hashmap node with a 64-bit integer key.
 * If something goes wrong [i.e: out of memory],this function return NULL.
 * Otherwise a fresh [ph7_hashmap_node] instance is returned.
 */
static ph7_hashmap_node * HashmapNewIntNode(ph7_hashmap *pMap,sxi64 iKey,sxu32 nHash,sxu32 nValIdx)
{
	ph7_hashmap_node *pNode;
	/* Allocate a new node */
	pNode = (ph7_hashmap_node *)SyMemBackendPoolAlloc(&pMap->pVm->sAllocator,sizeof(ph7_hashmap_node));
	if( pNode == 0 ){
		return 0;
	}
	/* Zero the stucture */
	SyZero(pNode,sizeof(ph7_hashmap_node));
	/* Fill in the structure */
	pNode->pMap  = &(*pMap);
	pNode->iType = HASHMAP_INT_NODE;
	pNode->nHash = nHash;
	pNode->xKey.iKey = iKey;
	pNode->nValIdx  = nValIdx;
	return pNode;
}
/*
 * Allocate a new hashmap node with a BLOB key.
 * If something goes wrong [i.e: out of memory],this function return NULL.
 * Otherwise a fresh [ph7_hashmap_node] instance is returned.
 */
static ph7_hashmap_node * HashmapNewBlobNode(ph7_hashmap *pMap,const void *pKey,sxu32 nKeyLen,sxu32 nHash,sxu32 nValIdx)
{
	ph7_hashmap_node *pNode;
	/* Allocate a new node */
	pNode = (ph7_hashmap_node *)SyMemBackendPoolAlloc(&pMap->pVm->sAllocator,sizeof(ph7_hashmap_node));
	if( pNode == 0 ){
		return 0;
	}
	/* Zero the stucture */
	SyZero(pNode,sizeof(ph7_hashmap_node));
	/* Fill in the structure */
	pNode->pMap  = &(*pMap);
	pNode->iType = HASHMAP_BLOB_NODE;
	pNode->nHash = nHash;
	if( nKeyLen <= sizeof(pNode->zKey) ){
		/* The key lives in the node -- see HASHMAP_NODE_INLINE_KEY. LOCKED|STATIC is
		 * what SyBlobInitFromBuf marks it, which is exactly right here: the buffer is
		 * not the allocator's to grow and not SyBlobRelease's to free, and the key is
		 * written once, right below, by an append that is guaranteed to fit. */
		SyBlobInitFromBuf(&pNode->xKey.sKey,pNode->zKey,sizeof(pNode->zKey));
	}else{
		SyBlobInit(&pNode->xKey.sKey,&pMap->pVm->sAllocator);
	}
	SyBlobAppend(&pNode->xKey.sKey,pKey,nKeyLen);
	pNode->nValIdx = nValIdx;
	return pNode;
}
/*
 * link a hashmap node to the given bucket index (last argument to this function).
 */
static void HashmapNodeLink(ph7_hashmap *pMap,ph7_hashmap_node *pNode,sxu32 nBucketIdx)
{
	/* Link */
	if( pMap->apBucket[nBucketIdx] != 0 ){
		pNode->pNextCollide = pMap->apBucket[nBucketIdx];
		pMap->apBucket[nBucketIdx]->pPrevCollide = pNode;
	}
	pMap->apBucket[nBucketIdx] = pNode;
	/* Link to the map list */
	if( pMap->pHead == 0 ){
		pMap->pHead = pMap->pTail = pNode;
		/* Point to the first inserted node */
		pMap->pCurNode = pNode;
		pMap->bCurOff = 0;
	}else{
		MACRO_LD_PUSH(pMap->pTail,pNode);
		if( pMap->pCurNode == 0 && pMap->bCurOff ){
			/* The pointer stood past the end, where this element lands (bCurOff) */
			pMap->pCurNode = pNode;
			pMap->bCurOff = 0;
		}
	}
	if( pMap->pActiveSteps ){
		/* Re-arm any live foreach cursor parked past the end: php's by-ref
		 * foreach iterates the LIVE array, so an element appended while the
		 * loop stands on the last node (worklist idiom), or after the body
		 * emptied the map, is still visited. A registered step with a NULL
		 * cursor is always mid-loop — natural exhaustion unregisters before
		 * the loop ends. */
		ph7_foreach_step *pStep;
		for( pStep = pMap->pActiveSteps ; pStep ; pStep = pStep->pNextActive ){
			if( pStep->pCursor == 0 ){
				pStep->pCursor = pNode;
			}
		}
	}
	++pMap->nEntry;
}
/*
 * Unlink a node from the hashmap.
 * If the node count reaches zero then release the whole hash-bucket.
 */
PH7_PRIVATE void PH7_HashmapUnlinkNode(ph7_hashmap_node *pNode,int bRestore)
{
	ph7_hashmap *pMap = pNode->pMap;
	ph7_vm *pVm = pMap->pVm;
	/* Unlink from the corresponding bucket */
	if( pNode->pPrevCollide == 0 ){
		pMap->apBucket[pNode->nHash & (pMap->nSize - 1)] = pNode->pNextCollide;
	}else{
		pNode->pPrevCollide->pNextCollide = pNode->pNextCollide;
	}
	if( pNode->pNextCollide ){
		pNode->pNextCollide->pPrevCollide = pNode->pPrevCollide;
	}
	if( pMap->pHead == pNode ){
		pMap->pHead = pNode->pPrev;
	}
	if( pMap->pCurNode == pNode ){
		/* Advance the node cursor */
		pMap->pCurNode = pMap->pCurNode->pPrev; /* Reverse link */
		pMap->bCurOff = pMap->pCurNode == 0;
	}
	if( pMap->pActiveSteps ){
		/* Advance any live foreach cursor parked on this node (delete during
		 * live-map iteration: by-ref foreach, $GLOBALS, snapshot fallbacks). */
		ph7_foreach_step *pStep;
		for( pStep = pMap->pActiveSteps ; pStep ; pStep = pStep->pNextActive ){
			if( pStep->pCursor == pNode ){
				pStep->pCursor = pNode->pPrev; /* Reverse link */
			}
		}
	}
	/* Unlink from the map list */
	MACRO_LD_REMOVE(pMap->pTail,pNode);
	if( bRestore ){
		/* Remove the ph7_value associated with this node from the reference table */
		PH7_VmRefObjRemove(pVm,pNode->nValIdx,0,pNode);
	}
	{
		sxu32 nValIdx = pNode->nValIdx;
		if( pNode->iType == HASHMAP_BLOB_NODE ){
			SyBlobRelease(&pNode->xKey.sKey);
		}
		SyMemBackendPoolFree(&pVm->sAllocator,pNode);
		pMap->nEntry--;
		if( pMap->nEntry < 1 && pMap != pVm->pGlobal ){
			/* Free the hash-bucket */
			SyMemBackendFree(&pVm->sAllocator,pMap->apBucket);
			pMap->apBucket = 0;
			pMap->nSize = 0;
			pMap->pHead = pMap->pTail = pMap->pCurNode = 0;
		}
		if( bRestore ){
			/* Restore to the freelist — but only if this node was the LAST holder. A
			 * node's own value can be held by a name too (`$r = &$a[0]; unset($a);`
			 * must leave $r reading 7, not destroy it), and a FOREIGN node may be the
			 * last thing holding a slot whose frame is already gone (that frame left it
			 * standing for this very node), which nothing else would ever free.
			 *
			 * LAST, once the array no longer counts the element: releasing the value
			 * can run its destructor, and php's (zend_hash_del) runs with the element
			 * already gone -- a destructor that counts or dumps the array sees it
			 * without the entry, where it used to walk a list one node shorter than
			 * the count it read. */
			PH7_VmReleaseUnheldSlot(pVm,nValIdx);
		}
	}
}
#define HASHMAP_FILL_FACTOR 3
/* Buckets an array's FIRST table is given. Sixteen pointers -- 152 bytes with the
 * allocator's block header -- was the opening bid for every array in the program,
 * and most arrays are three elements: 69,952 of them were live at the peak of a
 * 711-file lint run, 10.8 MB of bucket table for far less than that in entries.
 * Eight still holds HASHMAP_FILL_FACTOR * 8 = 24 entries before the first rehash,
 * which covers the overwhelming majority of arrays a program builds. */
#define HASHMAP_FIRST_BUCKETS 8
/*
 * Grow the hash-table and rehash all entries.
 */
static sxi32 HashmapGrowBucket(ph7_hashmap *pMap)
{
	if( pMap->nEntry >= pMap->nSize * HASHMAP_FILL_FACTOR ){
		ph7_hashmap_node **apOld = pMap->apBucket;
		ph7_hashmap_node *pEntry,**apNew;
		sxu32 nNew = pMap->nSize << 1;
		sxu32 nBucket;
		sxu32 n;
		if( nNew < 1 ){
			nNew = HASHMAP_FIRST_BUCKETS;
		}
		/* Allocate a new bucket */
		apNew = (ph7_hashmap_node **)SyMemBackendAlloc(&pMap->pVm->sAllocator,nNew * sizeof(ph7_hashmap_node *));
		if( apNew == 0 ){
			if( pMap->nSize < 1 ){
				return SXERR_MEM; /* Fatal */
			}
			/* Not so fatal here,simply a performance hit */
			return SXRET_OK;
		}
		/* Zero the table */
		SyZero((void *)apNew,nNew * sizeof(ph7_hashmap_node *));
		/* Reflect the change */
		pMap->apBucket = apNew;
		pMap->nSize = nNew;
		if( apOld == 0 ){
			/* First allocated table [i.e: no entry],return immediately */
			return SXRET_OK;
		}
		/* Rehash old entries */
		pEntry = pMap->pHead;
		n = 0;
		for( ;; ){
			if( n >= pMap->nEntry ){
				break;
			}
			/* Clear the old collision link */
			pEntry->pNextCollide = pEntry->pPrevCollide = 0;
			/* Link to the new bucket */
			nBucket = pEntry->nHash & (nNew - 1);
			if( pMap->apBucket[nBucket] != 0 ){
				pEntry->pNextCollide = pMap->apBucket[nBucket];
				pMap->apBucket[nBucket]->pPrevCollide = pEntry;
			}
			pMap->apBucket[nBucket] = pEntry;
			/* Point to the next entry */
			pEntry = pEntry->pPrev; /* Reverse link */
			n++;
		}
		/* Free the old table */
		SyMemBackendFree(&pMap->pVm->sAllocator,(void *)apOld);
	}
	return SXRET_OK;
}
/*
 * ---------------------------------------------------------------------------
 * The vector form.
 * ---------------------------------------------------------------------------
 *
 * A list -- keys exactly 0..n-1, in that order -- does not need a node per element:
 * the order is the key, and the key is the position. A map in the vector form keeps
 * only its elements' value slots, aVec[k] being key k's, which is 4 bytes an element
 * where a node is a 128-byte pool chunk plus its share of a bucket table.
 *
 * INVARIANT, while bVec is set:
 *   - the keys are exactly 0..nEntry-1 and aVec[k] is the slot of key k;
 *   - no node exists: pHead, pTail, pCurNode and apBucket are all 0;
 *   - every step on pActiveSteps is a plain by-value foreach walking by position
 *     (PH7_4EACH_STEP_BYPOS, its nVecPos in place of a node cursor, read through
 *     PH7_HashmapStepNext); turning into nodes moves each onto the node there;
 *   - the internal pointer stands on key 0, where the first append put it;
 *   - each slot carries the map's own hold as a permanent pin (PH7_VmSlotVecHold),
 *     which is what the reference table counts in place of the node word.
 * iNextIdx, bIntKeySeen and iMaxIntKey keep exactly the values the node form would
 * have given them, so leaving the form touches none of them.
 *
 * NOTHING OUTSIDE THIS FILE CAN SEE THE FORM. A door that answers a value slot, a
 * count, a copy or the next element of a plain foreach answers it from the vector; a
 * door that answers a NODE -- a lookup that finds one, either end of the list, the
 * internal pointer, any other walker's cursor --
 * turns the map into nodes first (PH7_HashmapToNodes), and so does every key that is
 * not the next position, every string key, every removal and every by-reference
 * insert. Leaving is one-way: only an emptied map (PH7_HashmapRelease's reset) and a
 * new one start out in the form.
 */
PH7_PRIVATE void PH7_HashmapToNodes(ph7_hashmap *pMap)
{
	ph7_vm *pVm = pMap->pVm;
	sxu32 *aVec = pMap->aVec;
	sxu32 n = pMap->nEntry;
	sxu32 i;
	ph7_foreach_step *pSteps = pMap->pActiveSteps;
	ph7_foreach_step *pStep;
	ph7_hashmap_node *pWalk;
	if( !pMap->bVec ){
		return;
	}
	pMap->bVec = 0;
	pMap->aVec = 0;
	pMap->nVecCap = 0;
	pMap->nEntry = 0; /* HashmapNodeLink counts them back in */
	pMap->pActiveSteps = 0; /* its re-arm is for a live append, not for this rebuild */
	for( i = 0 ; i < n ; ++i ){
		sxu32 nHash = HASHMAP_INT_HASH(pMap,(sxi64)i);
		ph7_hashmap_node *pNode = HashmapNewIntNode(&(*pMap),(sxi64)i,nHash,aVec[i]);
		if( pNode == 0 || HashmapGrowBucket(&(*pMap)) != SXRET_OK ){
			/* Out of memory: the elements that found no node are dropped, the only
			 * state that keeps the map's count and its walk in agreement */
			if( pNode ){
				SyMemBackendPoolFree(&pVm->sAllocator,pNode);
			}
			for( ; i < n ; ++i ){
				PH7_VmSlotVecRelease(pVm,aVec[i]);
			}
			break;
		}
		HashmapNodeLink(&(*pMap),pNode,nHash & (pMap->nSize - 1));
		PH7_VmSlotVecToNode(pVm,aVec[i],pNode);
	}
	if( aVec ){
		SyMemBackendFree(&pVm->sAllocator,aVec);
	}
	/* A foreach walking the vector by position (PH7_4EACH_STEP_BYPOS -- the only kind a
	 * vector carries) goes on from the node at that position */
	pMap->pActiveSteps = pSteps;
	for( pStep = pSteps ; pStep ; pStep = pStep->pNextActive ){
		pStep->pCursor = 0;
		for( i = 0, pWalk = pMap->pHead ; pWalk ; ++i, pWalk = pWalk->pPrev ){
			if( i == pStep->nVecPos ){
				pStep->pCursor = pWalk;
				break;
			}
		}
	}
}
/*
 * File slot nIdx -- reserved and filled by the caller -- as key nEntry of a map in
 * the vector form. Anything but SXRET_OK leaves the slot to the caller.
 */
static sxi32 HashmapVecAppend(ph7_hashmap *pMap,sxu32 nIdx)
{
	if( pMap->nEntry >= pMap->nVecCap ){
		sxu32 nCap = pMap->nVecCap ? pMap->nVecCap * 2 : 4;
		sxu32 *aNew;
		if( nCap <= pMap->nVecCap ){
			return SXERR_MEM;
		}
		aNew = (sxu32 *)SyMemBackendRealloc(&pMap->pVm->sAllocator,pMap->aVec,nCap * sizeof(sxu32));
		if( aNew == 0 ){
			return SXERR_MEM;
		}
		pMap->aVec = aNew;
		pMap->nVecCap = nCap;
	}
	PH7_VmSlotVecHold(pMap->pVm,nIdx);
	pMap->aVec[pMap->nEntry] = nIdx;
	if( (sxi64)pMap->nEntry > pMap->iMaxIntKey ){
		pMap->iMaxIntKey = (sxi64)pMap->nEntry; /* as HashmapInsertIntKey keeps it */
	}
	pMap->nEntry++;
	return SXRET_OK;
}
/*
 * The node at position iPos of a map that was walked as a vector and is not one any
 * more -- a walk whose own step (a comparison, a store) turned it into nodes goes on
 * from there. 0 past the end.
 */
static ph7_hashmap_node * HashmapNodeAtPos(ph7_hashmap *pMap,sxu32 iPos)
{
	ph7_hashmap_node *pNode = PH7_HashmapFirst(pMap);
	while( pNode && iPos > 0 ){
		pNode = pNode->pPrev; /* Reverse link */
		iPos--;
	}
	return pNode;
}
/* The value of key iKey in a map in the vector form, or 0 when the key is not there. */
static ph7_value * HashmapVecValue(ph7_hashmap *pMap,sxi64 iKey)
{
	if( iKey < 0 || iKey >= (sxi64)pMap->nEntry ){
		return 0;
	}
	return (ph7_value *)PH7_MemObjAt(&pMap->pVm->aMemObj,pMap->aVec[iKey]);
}
/*
 * Insert a 64-bit integer key and it's associated value (if any) in the given
 * hashmap.
 */
static sxi32 HashmapInsertIntKey(ph7_hashmap *pMap,sxi64 iKey,ph7_value *pValue,sxu32 nRefIdx,int isForeign)
{
	ph7_hashmap_node *pNode;
	sxu32 nIdx;
	sxu32 nHash;
	sxi32 rc;
	if( pMap->bVec ){
		if( isForeign || iKey != (sxi64)pMap->nEntry || (pMap->iFlags & HASHMAP_EPHEMERON) ){
			/* not the next position, or a slot that is somebody else's */
			PH7_HashmapToNodes(&(*pMap));
		}else{
			ph7_value *pObj;
			ph7_value sSafeVal;
			if( pValue ){
				sSafeVal = *pValue;
				pValue = &sSafeVal;
			}
			pObj = PH7_ReserveMemObj(pMap->pVm);
			if( pObj == 0 ){
				return SXERR_MEM;
			}
			if( pValue ){
				PH7_MemObjStore(pValue,pObj);
			}
			rc = HashmapVecAppend(&(*pMap),pObj->nIdx);
			if( rc != SXRET_OK ){
				PH7_VmUnsetMemObj(pMap->pVm,pObj->nIdx,TRUE);
			}
			return rc;
		}
	}
	if( !isForeign ){
		ph7_value *pObj;
		ph7_value sSafeVal;
		/* Snapshot the source BEFORE reserving. This guarded PH7_ReserveMemObj
		 * MOVING pVm->aMemObj under a pValue that points into the pool (e.g.
		 * get_defined_vars/func_get_args/get_class_vars/get_object_vars all pass
		 * a pool slot). Redundant since P1 -- the pool's segments are fixed, so a
		 * slot's address never moves. Left for the harvest sweep. */
		if( pValue ){
			sSafeVal = *pValue;
			pValue = &sSafeVal;
		}
		/* Reserve a ph7_value for the value */
		pObj = PH7_ReserveMemObj(pMap->pVm);
		if( pObj == 0 ){
			return SXERR_MEM;
		}
		if( pValue ){
			/* Duplicate the value */
			PH7_MemObjStore(pValue,pObj);
		}
		nIdx = pObj->nIdx;
	}else{
		nIdx = nRefIdx;
	}
	/* Hash the key */
	nHash = HASHMAP_INT_HASH(pMap,iKey);
	/* Allocate a new int node */
	pNode = HashmapNewIntNode(&(*pMap),iKey,nHash,nIdx);
	if( pNode == 0 ){
		return SXERR_MEM;
	}
	if( isForeign ){
		/* Mark as a foregin entry */
		pNode->iFlags |= HASHMAP_NODE_FOREIGN_OBJ;
	}
	/* Make sure the bucket is big enough to hold the new entry */
	rc = HashmapGrowBucket(&(*pMap));
	if( rc != SXRET_OK ){
		SyMemBackendPoolFree(&pMap->pVm->sAllocator,pNode);
		return rc;
	}
	/* Perform the insertion */
	HashmapNodeLink(&(*pMap),pNode,nHash & (pMap->nSize - 1));
	if( iKey > pMap->iMaxIntKey ){
		pMap->iMaxIntKey = iKey; /* the auto-index scan's only reason to run */
	}
	/* Install in the reference table */
	PH7_VmRefObjInstall(pMap->pVm,nIdx,0,pNode,0);
	/* All done */
	return SXRET_OK;
}
/*
 * Insert a BLOB key and it's associated value (if any) in the given
 * hashmap.
 */
static sxi32 HashmapInsertBlobKey(ph7_hashmap *pMap,const void *pKey,sxu32 nKeyLen,ph7_value *pValue,sxu32 nRefIdx,int isForeign)
{
	ph7_hashmap_node *pNode;
	sxu32 nHash;
	sxu32 nIdx;
	sxi32 rc;
	if( pMap->bVec ){
		PH7_HashmapToNodes(&(*pMap)); /* a string key is no position */
	}
	if( !isForeign ){
		ph7_value *pObj;
		ph7_value sSafeVal;
		/* Snapshot the source BEFORE reserving. This guarded PH7_ReserveMemObj
		 * MOVING pVm->aMemObj under a pValue that points into the pool (e.g.
		 * get_defined_vars/func_get_args/get_class_vars/get_object_vars all pass
		 * a pool slot). Redundant since P1 -- the pool's segments are fixed, so a
		 * slot's address never moves. Left for the harvest sweep. */
		if( pValue ){
			sSafeVal = *pValue;
			pValue = &sSafeVal;
		}
		/* Reserve a ph7_value for the value */
		pObj = PH7_ReserveMemObj(pMap->pVm);
		if( pObj == 0 ){
			return SXERR_MEM;
		}
		if( pValue ){
			/* Duplicate the value */
			PH7_MemObjStore(pValue,pObj);
		}
		nIdx = pObj->nIdx;
	}else{
		nIdx = nRefIdx;
	}
	/* Hash the key */
	nHash = HASHMAP_BLOB_HASH(pMap,pKey,nKeyLen);
	/* Allocate a new blob node */
	pNode = HashmapNewBlobNode(&(*pMap),pKey,nKeyLen,nHash,nIdx);
	if( pNode == 0 ){
		return SXERR_MEM;
	}
	if( isForeign ){
		/* Mark as a foregin entry */
		pNode->iFlags |= HASHMAP_NODE_FOREIGN_OBJ;
	}
	/* Make sure the bucket is big enough to hold the new entry */
	rc = HashmapGrowBucket(&(*pMap));
	if( rc != SXRET_OK ){
		SyMemBackendPoolFree(&pMap->pVm->sAllocator,pNode);
		return rc;
	}
	/* Perform the insertion */
	HashmapNodeLink(&(*pMap),pNode,nHash & (pMap->nSize - 1));
	/* Install in the reference table */
	PH7_VmRefObjInstall(pMap->pVm,nIdx,0,pNode,0);
	/* All done */
	return SXRET_OK;
}
/*
 * Check if a given 64-bit integer key exists in the given hashmap.
 * Write a pointer to the target node on success. Otherwise
 * SXERR_NOTFOUND is returned on failure.
 */
PH7_PRIVATE sxi32 HashmapLookupIntKey(
	ph7_hashmap *pMap,         /* Target hashmap */
	sxi64 iKey,                /* lookup key */
	ph7_hashmap_node **ppNode  /* OUT: target node on success */
	)
{
	ph7_hashmap_node *pNode;
	sxu32 nHash;
	if( pMap->nEntry < 1 ){
		/* Don't bother hashing,there is no entry anyway */
		return SXERR_NOTFOUND;
	}
	if( pMap->bVec ){
		if( iKey < 0 || iKey >= (sxi64)pMap->nEntry ){
			return SXERR_NOTFOUND;
		}
		if( ppNode == 0 ){
			return SXRET_OK; /* it is there; nobody asked for its node */
		}
		PH7_HashmapToNodes(&(*pMap));
	}
	/* Hash the key first */
	nHash = HASHMAP_INT_HASH(pMap,iKey);
	/* Point to the appropriate bucket */
	pNode = pMap->apBucket[nHash & (pMap->nSize - 1)];
	/* Perform the lookup */
	for(;;){
		if( pNode == 0 ){
			break;
		}
		if( pNode->iType == HASHMAP_INT_NODE
			&& pNode->nHash == nHash
			&& pNode->xKey.iKey == iKey ){
				/* Node found */
				if( ppNode ){
					*ppNode = pNode;
				}
				return SXRET_OK;
		}
		/* Follow the collision link */
		pNode = pNode->pNextCollide;
	}
	/* No such entry */
	return SXERR_NOTFOUND;
}
/*
 * Can this key POSSIBLY be one of php's numeric array keys? A yes still has to be
 * confirmed by HashmapIsIntKey; a no is final, and it is the answer for nearly every
 * array read a program makes -- 'code', 'content', 'type'. php's rule can only say yes
 * for a key that starts with a digit or with '-', so one byte settles it INLINE, where
 * the full rule is an out-of-line call that re-derives that same first byte before it
 * does anything else. 121 million string-key subscript reads asked it on the phpcs step
 * of record.
 */
static int HashmapKeyMayBeInt(SyBlob *pKey)
{
	const unsigned char *zIn = (const unsigned char *)SyBlobData(pKey);
	if( SyBlobLength(pKey) < 1 ){
		return FALSE;
	}
	return ( zIn[0] == '-' || (zIn[0] >= '0' && zIn[0] <= '9') ) ? TRUE : FALSE;
}
/*
 * Check if a given BLOB key exists in the given hashmap.
 * Write a pointer to the target node on success. Otherwise
 * SXERR_NOTFOUND is returned on failure.
 */
PH7_PRIVATE sxi32 HashmapLookupBlobKey(
	ph7_hashmap *pMap,          /* Target hashmap */
	const void *pKey,           /* Lookup key */
	sxu32 nKeyLen,              /* Key length in bytes */
	ph7_hashmap_node **ppNode   /* OUT: target node on success */
	)
{
	ph7_hashmap_node *pNode;
	sxu32 nHash;
	if( pMap->nEntry < 1 || pMap->bVec ){
		/* Don't bother hashing: there is no entry anyway, or no string key (a vector) */
		return SXERR_NOTFOUND;
	}
	/* Hash the key first */
	nHash = HASHMAP_BLOB_HASH(pMap,pKey,nKeyLen);
	/* Point to the appropriate bucket */
	pNode = pMap->apBucket[nHash & (pMap->nSize - 1)];
	/* Perform the lookup */
	for(;;){
		if( pNode == 0 ){
			break;
		}
		if( pNode->iType == HASHMAP_BLOB_NODE
			&& pNode->nHash == nHash
			&& SyBlobLength(&pNode->xKey.sKey) == nKeyLen ){
				/* The bytes, compared INLINE. SyMemcmp is the same loop (it is
				 * SX_MACRO_FAST_CMP either way) plus a call and two
				 * null tests, and the keys here are four or five bytes: the call
				 * costs more than the comparison it makes, tens of millions of
				 * times a run. */
				sxi32 rcCmp = 0;
				if( nKeyLen > 0 ){
					SX_MACRO_FAST_CMP(SyBlobData(&pNode->xKey.sKey),pKey,nKeyLen,rcCmp);
				}
				if( rcCmp == 0 ){
					/* Node found */
					if( ppNode ){
						*ppNode = pNode;
					}
					return SXRET_OK;
				}
		}
		/* Follow the collision link */
		pNode = pNode->pNextCollide;
	}
	/* No such entry */
	return SXERR_NOTFOUND;
}
/*
 * A STRING key exactly as given, numeric or not: php's zend_hash_str_update /
 * zend_hash_str_exists, which C code uses to build an array whose "1" stays a
 * string key (get_browser()'s properties). $a[1] and $a["1"] then miss it, as
 * they do in php. Answers SXRET_OK when the key was put; an existing one is left.
 */
PH7_PRIVATE sxi32 PH7_HashmapInsertRawStrKey(ph7_hashmap *pMap,const char *zKey,sxu32 nKey,ph7_value *pValue)
{
	ph7_hashmap_node *pNode = 0;
	if( HashmapLookupBlobKey(&(*pMap),zKey,nKey,&pNode) == SXRET_OK ){
		return SXERR_EXISTS;
	}
	return HashmapInsertBlobKey(&(*pMap),zKey,nKey,&(*pValue),0,FALSE);
}
/*
 * Check if the given BLOB key looks like a decimal number.
 * Retrurn TRUE on success.FALSE otherwise.
 */
static int HashmapIsIntKey(SyBlob *pKey)
{
	const char *zIn  = (const char *)SyBlobData(pKey);
	const char *zEnd = &zIn[SyBlobLength(pKey)];
	const char *zDigit;
	int isNeg = FALSE, nDigit;
	if( zIn >= zEnd ){
		return FALSE;
	}
	/* php's rule (_zend_handle_numeric_str_ex), byte for byte:
	 *   - a leading '-' is allowed, a leading '+' is NOT ('+1' stays a
	 *     string key)
	 *   - after the sign, a leading '0' disqualifies the key unless the
	 *     WHOLE key is the single digit "0" -- so "00", "01", "-0" and
	 *     "-01" all stay string keys. The length is measured over the key,
	 *     sign included, which is what makes "-0" fail.
	 * PH7 tested the leading zero BEFORE skipping the sign and accepted '+',
	 * so $a['-0'], $a['+0'], $a['+1'] and $a['-01'] canonicalised onto the
	 * integer keys 0/0/1/-1 -- silently COLLIDING with a genuine 0/1/-1 entry
	 * ($a = ['-0'=>'a','0'=>'d'] kept one element where php keeps two) and
	 * carrying the wrong key through array_keys/array_flip/json_decode/
	 * serialize/array_count_values alike. */
	if( zIn[0] == '-' && &zIn[1] < zEnd ){
		isNeg = TRUE;
		zIn++;
	}
	if( zIn < zEnd && zIn[0] == '0' && SyBlobLength(pKey) > 1 ){
		/* Leading zero: octal-looking, signed zero, or just padded */
		return FALSE;
	}
	zDigit = zIn;
	for(;;){
		if( zIn >= zEnd ){
			break;
		}
		if( (unsigned char)zIn[0] >= 0xc0 /* UTF-8 stream */  || !SyisDigit(zIn[0]) ){
			/* Key does not look like a decimal number */
			return FALSE;
		}
		zIn++;
	}
	/* An all-digit key that overflows the signed 64-bit range is NOT an integer
	 * key: php keeps it a string key (its (string)(int)$k === $k round-trip
	 * fails). Treating it as an int would let PH7_MemObjToInteger saturate it to
	 * PHP_INT_MAX/MIN and collide with the genuine boundary key. */
	nDigit = (int)(zEnd - zDigit);
	if( nDigit < 1 ){
		/* A lone "-" (the digit loop rejects it first; kept defensive) */
		return FALSE;
	}
	if( nDigit > 19 ||
		(nDigit == 19 && SyMemcmp(zDigit, isNeg ? "9223372036854775808" : "9223372036854775807", 19) > 0) ){
		return FALSE;
	}
	return TRUE;
}
/*
 * TRUE when this key value lands on an INTEGER key — the same fold HashmapLookup
 * and HashmapInsert perform below, exposed so a DIAGNOSTIC can name the key the
 * way the lookup saw it rather than the way it was written ($a["10"] misses the
 * integer key 10, so php's warning says `Undefined array key 10`, unquoted).
 * A non-integer key is left as a STRING with its blob ready to print — including
 * the NULL key, which folds to "" exactly as the lookup folds it.
 */
PH7_PRIVATE int PH7_HashmapKeyIsInt(ph7_value *pKey)
{
	if( pKey->iFlags & (MEMOBJ_STRING|MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES|MEMOBJ_NULL) ){
		if( (pKey->iFlags & MEMOBJ_STRING) == 0 ){
			/* Force a string cast (NULL becomes "", php's empty-string key) */
			PH7_MemObjToString(&(*pKey));
		}
		return ( HashmapKeyMayBeInt(&pKey->sBlob) && HashmapIsIntKey(&pKey->sBlob) ) ? TRUE : FALSE;
	}
	/* int / float / BOOL all reach an integer key ($a[false] is $a[0]) */
	return TRUE;
}
/*
 * Check if a given key exists in the given hashmap.
 * Write a pointer to the target node on success.
 * Otherwise SXERR_NOTFOUND is returned on failure.
 */
static sxi32 HashmapLookup(
	ph7_hashmap *pMap,          /* Target hashmap */
	ph7_value *pKey,            /* Lookup key */
	ph7_hashmap_node **ppNode   /* OUT: target node on success */
	)
{
	ph7_hashmap_node *pNode = 0; /* cc -O6 warning */
	sxi32 rc;
	if( pKey->iFlags & (MEMOBJ_STRING|MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES|MEMOBJ_NULL) ){
		if( (pKey->iFlags & MEMOBJ_STRING) == 0 ){
			/* Force a string cast (NULL becomes "", php's empty-string key) */
			PH7_MemObjToString(&(*pKey));
		}
		if( !HashmapKeyMayBeInt(&pKey->sBlob) || !HashmapIsIntKey(&pKey->sBlob) ){
			/* Blob lookup. The EMPTY string is a real key here, symmetric with the insert
			 * path: reading $a[""] must find what writing $a[""] stored, not fall through
			 * to an integer lookup for key 0. */
			rc = HashmapLookupBlobKey(&(*pMap),SyBlobData(&pKey->sBlob),SyBlobLength(&pKey->sBlob),&pNode);
			goto result;
		}
	}
	/* Perform an int lookup */
	if((pKey->iFlags & MEMOBJ_INT) == 0 ){
		/* Force an integer cast */
		PH7_MemObjToInteger(pKey);
	}
	/* Perform an int lookup. ppNode goes through as given: an existence question
	 * (no node wanted) is one a vector answers without turning into nodes. */
	rc = HashmapLookupIntKey(&(*pMap),pKey->x.iVal,ppNode ? &pNode : 0);
result:
	if( rc == SXRET_OK ){
		/* Node found */
		if( ppNode ){
			*ppNode = pNode;
		}
		return SXRET_OK;
	}
	/* No such entry */
	return SXERR_NOTFOUND;
}
/*
 * Advance the auto-index after a successful insertion of int key iKey.
 * Mirrors Zend's nNextFreeElement: saturates at PHP_INT_MAX (incrementing
 * past it is signed overflow); the occupied-slot case errors at append time
 * via HashmapAppendIndexBusy.
 */
/*
 * Walk the auto-index past any slot that is already taken. Only a key ABOVE the
 * one that moved the index can be in the way, so the whole walk is skipped
 * unless the map has held one (iMaxIntKey): the scan's first step is a hash
 * lookup that MISSES, and paying it on every int-keyed insert made `$a[$i]=$i`
 * six times slower than `$a[]=$i` over the same keys.
 */
static void HashmapSkipReservedIndex(ph7_hashmap *pMap)
{
	if( pMap->iNextIdx > pMap->iMaxIntKey ){
		return;
	}
	while( pMap->iNextIdx < SXI64_HIGH
	    && SXRET_OK == HashmapLookupIntKey(&(*pMap),pMap->iNextIdx,0) ){
		pMap->iNextIdx++;
	}
}
static void HashmapAdvanceAutoIndex(ph7_hashmap *pMap,sxi64 iKey)
{
	if( !pMap->bIntKeySeen ){
		/* php 8.3: the first integer key sets the auto-index even if it is negative */
		pMap->bIntKeySeen = 1;
		pMap->iNextIdx = iKey < SXI64_HIGH ? iKey + 1 : SXI64_HIGH;
		HashmapSkipReservedIndex(&(*pMap));
		return;
	}
	if( iKey >= pMap->iNextIdx ){
		pMap->iNextIdx = iKey < SXI64_HIGH ? iKey + 1 : SXI64_HIGH;
		/* Make sure the automatic index is not reserved */
		HashmapSkipReservedIndex(&(*pMap));
	}
}
/*
 * Insert a value under an int key it KEEPS, and move the auto-index on.
 *
 * Every builtin that rebuilds an array PRESERVING keys lands here — array_chunk,
 * array_slice, array_filter, array_reverse, array_unique, the whole diff and
 * intersect family, array_pad, and the `+` union — and none of them moved the
 * index, so the rebuilt array's next `$a[] = v` went back to 0 even though an
 * integer key was already in it. php's nNextFreeElement is one past the largest
 * integer key COPIED, whichever call built the array; twig's `batch` filter pads
 * a chunk by appending to it and wrote a `0` key into a row whose last key was
 * 123. The advance is the same one PH7_HashmapInsert's own int-key path makes,
 * so putting it beside the insert is what stops the two drifting again.
 */
static sxi32 HashmapKeepIntKey(ph7_hashmap *pMap,sxi64 iKey,ph7_value *pValue,
	sxu32 nRefIdx,int isForeign)
{
	sxi32 rc = HashmapInsertIntKey(&(*pMap),iKey,pValue,nRefIdx,isForeign);
	if( rc == SXRET_OK ){
		HashmapAdvanceAutoIndex(&(*pMap),iKey);
	}
	return rc;
}
/*
 * TRUE when an append (`$a[] = v`) cannot proceed because the saturated
 * auto-index slot (PHP_INT_MAX) is already occupied. Throws php's catchable
 * Error and stores the rc the insert function must return (PH7_EXCEPTION,
 * or PH7_ABORT when the Error class itself cannot be built).
 */
static sxi32 HashmapAppendIndexBusy(ph7_hashmap *pMap,sxi32 *pRc)
{
	if( pMap->iNextIdx == SXI64_HIGH && SXRET_OK == HashmapLookupIntKey(&(*pMap),pMap->iNextIdx,0) ){
		*pRc = PH7_VmThrowArrayNextIndexError(pMap->pVm);
		return TRUE;
	}
	return FALSE;
}
/*
 * The same question without the throw: would an append to pMap find its next index
 * taken? For the doors php lets fail in silence (spl_array's zend_hash_next_index_insert
 * result is never read).
 */
PH7_PRIVATE int PH7_HashmapAppendIsFull(ph7_hashmap *pMap)
{
	return pMap->iNextIdx == SXI64_HIGH && SXRET_OK == HashmapLookupIntKey(&(*pMap),pMap->iNextIdx,0);
}
/*
 * Insert a given key and it's associated value (if any) in the given
 * hashmap.
 * If a node with the given key already exists in the database
 * then this function overwrite the old value.
 */
PH7_PRIVATE sxi32 HashmapInsert(
	ph7_hashmap *pMap, /* Target hashmap */
	ph7_value *pKey,   /* Lookup key  */
	ph7_value *pVal    /* Node value */
	)
{
	ph7_hashmap_node *pNode = 0;
	sxi32 rc = SXRET_OK;
	if( pKey && pKey->iFlags & (MEMOBJ_STRING|MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES|MEMOBJ_NULL) ){
		if( (pKey->iFlags & MEMOBJ_STRING) == 0 ){
			/* Force a string cast. NULL casts to "": php stores $a[null] under the EMPTY
			 * STRING key, it does not treat it as an integer (PH7 fell through to the int
			 * path and filed it under 0). */
			PH7_MemObjToString(&(*pKey));
		}
		if( HashmapKeyMayBeInt(&pKey->sBlob) && HashmapIsIntKey(&pKey->sBlob) ){
			goto IntKey;
		}
		/* An empty key is a real key: $a[""] = v stores under "", it does NOT
		 * auto-index (PH7 turned it into the next integer slot, silently
		 * overwriting nothing and bumping the auto-index). */
		if( SXRET_OK == HashmapLookupBlobKey(&(*pMap),SyBlobData(&pKey->sBlob),
			SyBlobLength(&pKey->sBlob),&pNode) ){
				/* Overwrite the old value */
				ph7_value *pElem;
				pElem = (ph7_value *)PH7_MemObjAt(&pMap->pVm->aMemObj,pNode->nValIdx);
				if( pElem ){
					if( pVal ){
						PH7_MemObjStore(pVal,pElem);
					}else{
						/* Nullify the entry */
						PH7_MemObjToNull(pElem);
					}
				}
				return SXRET_OK;
		}
		if( pMap == pMap->pVm->pGlobal ){
			/* php 8.1: writing a new key into $GLOBALS creates a real global
			 * variable ($GLOBALS stays a live view of the symbol table) -- the
			 * empty name included: php has a variable named "". */
			return PH7_VmInstallGlobalVar(pMap->pVm,
				(const char *)SyBlobData(&pKey->sBlob),SyBlobLength(&pKey->sBlob),
				pVal,SXU32_HIGH);
		}
		/* Perform a blob-key insertion */
		rc = HashmapInsertBlobKey(&(*pMap),SyBlobData(&pKey->sBlob),SyBlobLength(&pKey->sBlob),&(*pVal),0,FALSE);
		return rc;
	}
IntKey:
	if( pKey ){
		sxi64 iKey;
		if( pKey->iFlags & MEMOBJ_INT ){
			iKey = pKey->x.iVal;
		}else if( pKey->iFlags & MEMOBJ_STRING ){
			/* A decimal-int string (screened above) is READ, not retyped: the key
			 * may be a caller's own element -- array_flip()/array_fill_keys() pass
			 * the source array's values -- and php leaves those strings alone. */
			iKey = 0;
			SyStrToInt64((const char *)SyBlobData(&pKey->sBlob),SyBlobLength(&pKey->sBlob),(void *)&iKey,0);
		}else{
			/* Force an integer cast */
			PH7_MemObjToInteger(pKey);
			iKey = pKey->x.iVal;
		}
		if( pMap->bVec && iKey >= 0 && iKey < (sxi64)pMap->nEntry ){
			/* Overwrite an element of a vector: its slot is all it has */
			ph7_value *pElem = HashmapVecValue(&(*pMap),iKey);
			if( pElem ){
				if( pVal ){
					PH7_MemObjStore(pVal,pElem);
				}else{
					PH7_MemObjToNull(pElem);
				}
			}
			return SXRET_OK;
		}
		if( SXRET_OK == HashmapLookupIntKey(&(*pMap),iKey,&pNode) ){
			/* Overwrite the old value */
			ph7_value *pElem;
			pElem = (ph7_value *)PH7_MemObjAt(&pMap->pVm->aMemObj,pNode->nValIdx);
			if( pElem ){
				if( pVal ){
					PH7_MemObjStore(pVal,pElem);
				}else{
					/* Nullify the entry */
					PH7_MemObjToNull(pElem);
				}
			}
			return SXRET_OK;
		}
		if( pMap == pMap->pVm->pGlobal ){
			/* php 8.1: an int key creates the global named by its decimal
			 * form ($GLOBALS[7] = ... behaves like $GLOBALS['7'] = ...). */
			char zKey[24];
			sxu32 nKey = SyBufferFormat(zKey,sizeof(zKey),"%qd",iKey);
			return PH7_VmInstallGlobalVar(pMap->pVm,zKey,nKey,pVal,SXU32_HIGH);
		}
		/* Perform a 64-bit-int-key insertion */
		rc = HashmapKeepIntKey(&(*pMap),iKey,&(*pVal),0,FALSE);
	}else{
		if( pMap == pMap->pVm->pGlobal ){
			/* php's catchable Error: Cannot append to $GLOBALS */
			return PH7_VmThrowGlobalsAppendError(pMap->pVm);
		}
		if( HashmapAppendIndexBusy(&(*pMap),&rc) ){
			return rc; /* PH7_EXCEPTION/PH7_ABORT: php's catchable Error was thrown */
		}
		/* Assign an automatic index -- an int key like any other, so a negative
		 * key inserted later no longer counts as the first (php: [1, 2] then
		 * $a[-5] leaves the next index at 2) */
		rc = HashmapInsertIntKey(&(*pMap),pMap->iNextIdx,&(*pVal),0,FALSE);
		if( rc == SXRET_OK ){
			pMap->bIntKeySeen = 1;
			if( pMap->iNextIdx < SXI64_HIGH ){
				++pMap->iNextIdx;
			}
		}
	}
	/* Insertion result */
	return rc;
}
/*
 * Insert a given key and it's associated value (foreign index) in the given
 * hashmap.
 * This is insertion by reference so be careful to mark the node
 * with the HASHMAP_NODE_FOREIGN_OBJ flag being set.
 * The insertion by reference is triggered when the following
 * expression is encountered.
 * $var = 10;
 *  $a = array(&var);
 * OR
 *  $a[] =& $var;
 * That is,$var is a foreign ph7_value and the $a array have no control
 * over it's contents.
 * Note that the node that hold the foreign ph7_value is automatically
 * removed when the foreign ph7_value is unset.
 * Example:
 *  $var = 10;
 *  $a[] =& $var;
 *  echo count($a).PHP_EOL; //1
 *  //Unset the foreign ph7_value now
 *  unset($var);
 *  echo count($a); //0
 * Note that this is a PH7 eXtension.
 * Refer to the official documentation for more information.
 * If a node with the given key already exists in the database
 * then this function overwrite the old value.
 */
static sxi32 HashmapInsertByRef(
	ph7_hashmap *pMap,   /* Target hashmap */
	ph7_value *pKey,     /* Lookup key */
	sxu32 nRefIdx        /* Foreign ph7_value index */
	)
{
	ph7_hashmap_node *pNode = 0;
	sxi32 rc = SXRET_OK;
	if( pKey && pKey->iFlags & (MEMOBJ_STRING|MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES|MEMOBJ_NULL) ){
		if( (pKey->iFlags & MEMOBJ_STRING) == 0 ){
			/* Force a string cast. NULL casts to "": `$a[null] =& $x` binds under the
			 * EMPTY STRING key, symmetric with HashmapInsert (the by-value path). */
			PH7_MemObjToString(&(*pKey));
		}
		if( HashmapKeyMayBeInt(&pKey->sBlob) && HashmapIsIntKey(&pKey->sBlob) ){
			goto IntKey;
		}
		/* An empty key is a REAL key: `$a[""] =& $x` binds (and OVERWRITES an existing
		 * "" element) under "", it does NOT auto-index. The legacy path turned "" into
		 * the next integer slot — `$a[""] =& $x` filed under 0 and a second write added
		 * a duplicate rather than rebinding. A genuine auto-index caller passes
		 * pKey == 0 (a literal null pointer), handled at IntKey below, never a "" blob. */
		if( SXRET_OK == HashmapLookupBlobKey(&(*pMap),SyBlobData(&pKey->sBlob),
			SyBlobLength(&pKey->sBlob),&pNode) ){
				/* Overwrite */
				PH7_VmRefObjRemove(pMap->pVm,pNode->nValIdx,0,pNode);
				pNode->nValIdx = nRefIdx;
				/* Install in the reference table */
				PH7_VmRefObjInstall(pMap->pVm,nRefIdx,0,pNode,0);
				return SXRET_OK;
		}
		/* Perform a blob-key insertion */
		rc = HashmapInsertBlobKey(&(*pMap),SyBlobData(&pKey->sBlob),SyBlobLength(&pKey->sBlob),0,nRefIdx,TRUE);
		return rc;
	}
IntKey:
	if( pKey ){
		if((pKey->iFlags & MEMOBJ_INT) == 0 ){
			/* Force an integer cast */
			PH7_MemObjToInteger(pKey);
		}
		if( SXRET_OK == HashmapLookupIntKey(&(*pMap),pKey->x.iVal,&pNode) ){
			/* Overwrite */
			PH7_VmRefObjRemove(pMap->pVm,pNode->nValIdx,0,pNode);
			pNode->nValIdx = nRefIdx;
			/* Install in the reference table */
			PH7_VmRefObjInstall(pMap->pVm,nRefIdx,0,pNode,0);
			return SXRET_OK;
		}
		/* Perform a 64-bit-int-key insertion */
		rc = HashmapKeepIntKey(&(*pMap),pKey->x.iVal,0,nRefIdx,TRUE);
	}else{
		if( HashmapAppendIndexBusy(&(*pMap),&rc) ){
			return rc; /* PH7_EXCEPTION/PH7_ABORT: php's catchable Error was thrown */
		}
		/* Assign an automatic index (an int key: see PH7_HashmapInsert) */
		rc = HashmapInsertIntKey(&(*pMap),pMap->iNextIdx,0,nRefIdx,TRUE);
		if( rc == SXRET_OK ){
			pMap->bIntKeySeen = 1;
			if( pMap->iNextIdx < SXI64_HIGH ){
				++pMap->iNextIdx;
			}
		}
	}
	/* Insertion result */
	return rc;
}
/*
 * Is this element a php REFERENCE — that is, does the value it points at have a
 * holder BESIDES this node?
 *
 * php's answer is a refcount: an element is a reference while at least two things
 * share the value, and the marker (and the shared-through-a-copy behaviour that
 * goes with it) disappears with the second-to-last holder. Every node is filed in
 * its own slot's reference record, so "another holder" is simply a holder count of
 * two or more — a name bound to the value (`$r = &$a[1]`), a second array node
 * (`$b = [&$x]; $c = [&$x]`), or the variable a FOREIGN node points at.
 *
 * Reading the FOREIGN flag instead answered "was this element created by `&`",
 * which stops being true the moment the other side goes away: `$v = 10; $a = [&$v];
 * unset($v);` left the element marked `&int(10)` where php says `int(10)`, and — the
 * half that was not cosmetic — a COPY of that array still shared the slot, so
 * `$j = $i; $j[0] = 99;` wrote through to `$i[0]`.
 */
PH7_PRIVATE int PH7_HashmapNodeIsRef(ph7_hashmap_node *pNode)
{
	return PH7_VmSlotHolderCount(pNode->pMap->pVm,pNode->nValIdx) >= 2;
}
/*
 * Does this node point at the very map it lives in?
 *
 * `$a[0] = &$a` leaves exactly that, and it is the one reference an element can hold
 * whose slot has no OTHER holder to count: once the name `$a` goes -- an unset, or the
 * return that ends the function that built it -- the cycle IS the only holder, so
 * PH7_HashmapNodeIsRef correctly answers "nobody else refers to this value" and a COPY
 * acting on that answer flattens the element into a value copy of the same map. That
 * copy contains the same node, so reading it makes one more level, for ever: a
 * by-reference walk never revisits the same array, php's recursion guards (a marker
 * pair written through a reference, `count()`'s detector) never fire, and a data
 * provider that yields such an array hangs the interpreter instead of printing
 * `*RECURSION*`. php keeps the element a reference regardless of the count, so the copy
 * shares the cycle and the walk comes back round.
 */
static int HashmapNodeIsSelfCycle(ph7_hashmap_node *pNode)
{
	ph7_value *pVal = HashmapExtractNodeValue(&(*pNode));
	return pVal != 0 && (pVal->iFlags & MEMOBJ_HASHMAP) != 0
		&& (ph7_hashmap *)pVal->x.pOther == pNode->pMap;
}
/*
 * Extract node value.
 */
PH7_PRIVATE ph7_value * HashmapExtractNodeValue(ph7_hashmap_node *pNode)
{
	/* Point to the desired object */
	ph7_value *pObj;
	pObj = (ph7_value *)PH7_MemObjAt(&pNode->pMap->pVm->aMemObj,pNode->nValIdx);
	return pObj;
}
/*
 * Insert a node in the given hashmap.
 * If a node with the given key already exists in the database
 * then this function overwrite the old value.
 */
PH7_PRIVATE sxi32 HashmapInsertNode(ph7_hashmap *pMap,ph7_hashmap_node *pNode,int bPreserve)
{
	ph7_value *pObj;
	sxi32 rc;
	/* Extract the node value */
	pObj = HashmapExtractNodeValue(&(*pNode));
	if( pObj == 0 ){
		return SXERR_EMPTY;
	}
	if( PH7_HashmapNodeIsRef(&(*pNode)) || HashmapNodeIsSelfCycle(&(*pNode)) ){
		/* A referenced element keeps its reference through the copy (php: array_slice()
		 * of an array holding `$r = &$a[1]` still var_dumps that element as &int(2)).
		 * Same rule HashmapDuplicateNode applies for array_merge()/spread. */
		sxu32 nRefIdx = pNode->nValIdx;
		ph7_value sKey;
		if( pNode->iType == HASHMAP_INT_NODE ){
			if( !bPreserve ){
				return HashmapInsertByRef(&(*pMap),0 /* auto index */,nRefIdx);
			}
			PH7_MemObjInitFromInt(pMap->pVm,&sKey,pNode->xKey.iKey);
		}else{
			if( !bPreserve ){
				return HashmapInsertByRef(&(*pMap),0 /* auto index */,nRefIdx);
			}
			PH7_MemObjInitFromString(pMap->pVm,&sKey,0);
			PH7_MemObjStringAppend(&sKey,(const char *)SyBlobData(&pNode->xKey.sKey),
				SyBlobLength(&pNode->xKey.sKey));
		}
		rc = HashmapInsertByRef(&(*pMap),&sKey,nRefIdx);
		PH7_MemObjRelease(&sKey);
		return rc;
	}
	/* Preserve key */
	if( pNode->iType == HASHMAP_INT_NODE){
		/* Int64 key */
		if( !bPreserve ){
			/* Assign an automatic index */
			rc = HashmapInsert(&(*pMap),0,pObj);
		}else{
			rc = HashmapKeepIntKey(&(*pMap),pNode->xKey.iKey,pObj,0,FALSE);
		}
	}else{
		/* Blob key */
		if( !bPreserve ){
			/* treat it like an automatically-indexed element, drop the
			 * original string key entirely */
			rc = HashmapInsert(&(*pMap),0,pObj);
		}else{
			rc = HashmapInsertBlobKey(&(*pMap),SyBlobData(&pNode->xKey.sKey),
				SyBlobLength(&pNode->xKey.sKey),pObj,0,FALSE);
		}
	}
	return rc;
}
/*
 * Compare two node values.
 * Return 0 if the node values are equals, > 0 if pLeft is greater than pRight
 * or < 0 if pRight is greater than pLeft.
 * For a full description on ph7_values comparison,refer to the implementation
 * of the [PH7_MemObjCmp()] function defined in memobj.c or the official
 * documenation.
 */
PH7_PRIVATE sxi32 HashmapNodeCmp(ph7_hashmap_node *pLeft,ph7_hashmap_node *pRight,int bStrict,int iNest)
{
	ph7_value sObj1,sObj2;
	sxi32 rc;
	if( pLeft == pRight ){
		/*
		 * Same node.Refer to the sort() implementation defined
		 * below for more information on this sceanario.
		 */
		return 0;
	}
	/* Do the comparison */
	PH7_MemObjInit(pLeft->pMap->pVm,&sObj1);
	PH7_MemObjInit(pLeft->pMap->pVm,&sObj2);
	PH7_HashmapExtractNodeValue(pLeft,&sObj1,FALSE);
	PH7_HashmapExtractNodeValue(pRight,&sObj2,FALSE);
	rc = PH7_MemObjCmp(&sObj1,&sObj2,bStrict,iNest);
	PH7_MemObjRelease(&sObj1);
	PH7_MemObjRelease(&sObj2);
	return rc;
}
/*
 * Rehash a node with a 64-bit integer key.
 * Refer to [merge_sort(),array_shift()] implementations for more information.
 */
PH7_PRIVATE void HashmapRehashIntNode(ph7_hashmap_node *pEntry)
{
	ph7_hashmap *pMap = pEntry->pMap;
	sxu32 nBucket;
	/* Remove old collision links */
	if( pEntry->pPrevCollide ){
		pEntry->pPrevCollide->pNextCollide = pEntry->pNextCollide;
	}else{
		pMap->apBucket[pEntry->nHash & (pMap->nSize - 1)] = pEntry->pNextCollide;
	}
	if( pEntry->pNextCollide ){
		pEntry->pNextCollide->pPrevCollide = pEntry->pPrevCollide;
	}
	pEntry->pNextCollide = pEntry->pPrevCollide = 0;
	/* Compute the new hash */
	pEntry->nHash = HASHMAP_INT_HASH(pMap,pMap->iNextIdx);
	pEntry->xKey.iKey = pMap->iNextIdx;
	pMap->bIntKeySeen = 1;
	if( pMap->iNextIdx > pMap->iMaxIntKey ){
		pMap->iMaxIntKey = pMap->iNextIdx;
	}
	nBucket = pEntry->nHash & (pMap->nSize - 1);
	/* Link to the new bucket */
	pEntry->pNextCollide = pMap->apBucket[nBucket];
	if( pMap->apBucket[nBucket] ){
		pMap->apBucket[nBucket]->pPrevCollide = pEntry;
	}
	pEntry->pNextCollide = pMap->apBucket[nBucket];
	pMap->apBucket[nBucket] = pEntry;
	/* Increment the automatic index (saturating, like every other advance —
	 * unreachable in practice since renumbering assigns 0..nEntry-1, but keep
	 * the no-overflow invariant uniform). */
	if( pMap->iNextIdx < SXI64_HIGH ){
		pMap->iNextIdx++;
	}
}
/*
 * Perform a linear search on a given hashmap.
 * Write a pointer to the target node on success.
 * Otherwise SXERR_NOTFOUND is returned on failure.
 * Refer to [array_intersect(),array_diff(),in_array(),...] implementations
 * for more information.
 */
PH7_PRIVATE int HashmapFindValue(
	ph7_hashmap *pMap,   /* Target hashmap */
	ph7_value *pNeedle,  /* Lookup key */
	ph7_hashmap_node **ppNode, /* OUT: target node on success  */
	int bStrict      /* TRUE for strict comparison */
	)
{
	ph7_hashmap_node *pEntry;
	ph7_value sVal,*pVal;
	ph7_value sNeedle;
	sxi32 rc;
	sxu32 n;
	/* Perform a linear search since we cannot sort the hashmap based on values */
	PH7_MemObjInit(pMap->pVm,&sVal);
	PH7_MemObjInit(pMap->pVm,&sNeedle);
	n = 0;
	if( pMap->bVec && ppNode == 0 ){
		/* A vector answers from its slots -- while it stays one: a comparison can
		 * run code that needs its nodes */
		for( ; n < pMap->nEntry && pMap->bVec ; ++n ){
			pVal = HashmapVecValue(&(*pMap),(sxi64)n);
			if( pVal ){
				PH7_MemObjLoad(pVal,&sVal);
				PH7_MemObjLoad(pNeedle,&sNeedle);
				rc = PH7_MemObjCmp(&sNeedle,&sVal,bStrict,0);
				PH7_MemObjRelease(&sVal);
				PH7_MemObjRelease(&sNeedle);
				if( rc == 0 ){
					return SXRET_OK;
				}
			}
		}
		if( n >= pMap->nEntry ){
			return SXERR_NOTFOUND;
		}
	}
	pEntry = n > 0 ? HashmapNodeAtPos(&(*pMap),n) : PH7_HashmapFirst(pMap);
	n = pMap->nEntry - n;
	for(;;){
		if( n < 1 ){
			break;
		}
		/* Extract node value */
		pVal = HashmapExtractNodeValue(pEntry);
		if( pVal ){
			/* Compare on duplicates (PH7_MemObjCmp converts its operands in
			 * place). PH7_MemObjCmp implements php's full comparison table for
			 * null too — loose null == ""/0/false, strict null === null only —
			 * so null needles/values take the same path as everything else
			 * (the historical null-to-null shortcut here made
			 * in_array(null, [""]) false where php says true). */
			PH7_MemObjLoad(pVal,&sVal);
			PH7_MemObjLoad(pNeedle,&sNeedle);
			rc = PH7_MemObjCmp(&sNeedle,&sVal,bStrict,0);
			PH7_MemObjRelease(&sVal);
			PH7_MemObjRelease(&sNeedle);
			if( rc == 0 ){
				if( ppNode ){
					*ppNode = pEntry;
				}
				/* Match found*/
				return SXRET_OK;
			}
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
		n--;
	}
	/* No such entry */
	return SXERR_NOTFOUND;
}
/*
 * The element comparison array_diff()/array_intersect() and their _assoc pair
 * use, which is NOT the engine's value comparison: php's manual defines all four
 * as
 *     (string)$elem1 === (string)$elem2
 * a PURE string comparison — not numeric-string aware, so array_diff(["10"],
 * ["1e1"]) keeps "10" — where PHL used to call PH7_MemObjCmp with bStrict. That
 * made no int ever match its own decimal string, so array_diff([1,2,3],
 * ["1","2"]) answered the whole first array instead of [2=>3].
 *
 * bUserVisible picks the coercion: TRUE emits php's user-visible diagnostics (an
 * ARRAY element warns "Array to string conversion", an object with no
 * __toString() throws the catchable "could not be converted to string" Error,
 * reported through *pRc so the builtin answers the throw instead of a result),
 * FALSE renders silently. The _assoc pair converts LAZILY, only when a key
 * matched, so it coerces user-visibly right here; array_diff() renders each
 * value where php does (see ph7_hashmap_diff) and array_intersect() on every
 * comparison of its sort (HashmapValueStrCmp).
 *
 * Both operands are coerced on COPIES: these are live array elements, and a
 * diff must not rewrite the caller's array.
 */
PH7_PRIVATE int HashmapValueStrEq(ph7_value *pA,ph7_value *pB,int bUserVisible,sxi32 *pRc)
{
	ph7_value sA,sB;
	int bEq = FALSE;
	sxi32 rc;
	*pRc = SXRET_OK;
	/* Two fast paths that need no rendering at all, because each type's string
	 * form is canonical and injective: two STRINGS already ARE their string form,
	 * and two INTS are string-equal exactly when they are equal. Without them
	 * array_diff() over a pair of integer ranges formatted both operands of every
	 * one of its O(n*m) comparisons (~4x slower than the strict compare it
	 * replaced). A value carrying MEMOBJ_INT alongside MEMOBJ_REAL is an integral
	 * FLOAT, whose "1" can equal an int's — the mask sends it down the slow path
	 * rather than comparing rVal-derived iVal, and bools/null/resources likewise. */
	if( (pA->iFlags & MEMOBJ_STRING) && (pB->iFlags & MEMOBJ_STRING) ){
		return SyBlobLength(&pA->sBlob) == SyBlobLength(&pB->sBlob)
		    && ( SyBlobLength(&pA->sBlob) == 0
		      || SyMemcmp(SyBlobData(&pA->sBlob),SyBlobData(&pB->sBlob),
		                  SyBlobLength(&pA->sBlob)) == 0 );
	}
	if( (pA->iFlags & (MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_STRING)) == MEMOBJ_INT
	 && (pB->iFlags & (MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_STRING)) == MEMOBJ_INT ){
		return pA->x.iVal == pB->x.iVal;
	}
	PH7_MemObjInit(pA->pVm,&sA);
	PH7_MemObjInit(pA->pVm,&sB);
	PH7_MemObjLoad(pA,&sA);
	PH7_MemObjLoad(pB,&sB);
	rc = bUserVisible ? PH7_MemObjToStringUV(&sA) : PH7_MemObjToString(&sA);
	if( rc == SXRET_OK ){
		rc = bUserVisible ? PH7_MemObjToStringUV(&sB) : PH7_MemObjToString(&sB);
	}
	if( rc != SXRET_OK ){
		*pRc = rc;
	}else if( SyBlobLength(&sA.sBlob) == SyBlobLength(&sB.sBlob) ){
		bEq = SyBlobLength(&sA.sBlob) == 0
		   || SyMemcmp(SyBlobData(&sA.sBlob),SyBlobData(&sB.sBlob),SyBlobLength(&sA.sBlob)) == 0;
	}
	PH7_MemObjRelease(&sA);
	PH7_MemObjRelease(&sB);
	return bEq;
}
/*
 * php's string_compare_function, the ORDER array_intersect() sorts and merges
 * by: two strings compare as they stand, anything else is rendered -- user-
 * visibly, so an array warns and a __toString() runs -- on EVERY comparison,
 * which is how often php converts. Byte order, then the shorter first. Works
 * on copies, as HashmapValueStrEq does.
 */
PH7_PRIVATE sxi32 HashmapValueStrCmp(ph7_value *pA,ph7_value *pB,sxi32 *pRc)
{
	ph7_value sA,sB;
	sxu32 nA,nB;
	sxi32 rc,iCmp = 0;
	*pRc = SXRET_OK;
	PH7_MemObjInit(pA->pVm,&sA);
	PH7_MemObjInit(pA->pVm,&sB);
	PH7_MemObjLoad(pA,&sA);
	PH7_MemObjLoad(pB,&sB);
	rc = (sA.iFlags & MEMOBJ_STRING) ? SXRET_OK : PH7_MemObjToStringUV(&sA);
	if( rc == SXRET_OK && (sB.iFlags & MEMOBJ_STRING) == 0 ){
		rc = PH7_MemObjToStringUV(&sB);
	}
	if( rc != SXRET_OK ){
		*pRc = rc;
	}else{
		nA = SyBlobLength(&sA.sBlob);
		nB = SyBlobLength(&sB.sBlob);
		if( nA > 0 && nB > 0 ){
			iCmp = SyMemcmp(SyBlobData(&sA.sBlob),SyBlobData(&sB.sBlob),nA < nB ? nA : nB);
		}
		if( iCmp == 0 ){
			iCmp = nA < nB ? -1 : (nA > nB ? 1 : 0);
		}
	}
	PH7_MemObjRelease(&sA);
	PH7_MemObjRelease(&sB);
	return iCmp;
}
/*
 * Compare two hashmaps.
 * Return 0 if the hashmaps are equals.Any other value indicates inequality.
 * Note on array comparison operators.
 *  According to the PHP language reference manual.
 *  Array Operators Example 	Name 	Result
 *  $a + $b 	Union 	Union of $a and $b.
 *  $a == $b 	Equality 	TRUE if $a and $b have the same key/value pairs.
 *  $a === $b 	Identity 	TRUE if $a and $b have the same key/value pairs in the same
 *                          order and of the same types.
 *  $a != $b 	Inequality 	TRUE if $a is not equal to $b.
 *  $a <> $b 	Inequality 	TRUE if $a is not equal to $b.
 *  $a !== $b 	Non-identity 	TRUE if $a is not identical to $b.
 * The + operator returns the right-hand array appended to the left-hand array;
 * For keys that exist in both arrays, the elements from the left-hand array will be used
 * and the matching elements from the right-hand array will be ignored.
 * <?php
 * $a = array("a" => "apple", "b" => "banana");
 * $b = array("a" => "pear", "b" => "strawberry", "c" => "cherry");
 * $c = $a + $b; // Union of $a and $b
 * echo "Union of \$a and \$b: \n";
 * var_dump($c);
 * $c = $b + $a; // Union of $b and $a
 * echo "Union of \$b and \$a: \n";
 * var_dump($c);
 * ?>
 * When executed, this script will print the following:
 * Union of $a and $b:
 * array(3) {
 *  ["a"]=>
 *  string(5) "apple"
 *  ["b"]=>
 * string(6) "banana"
 *  ["c"]=>
 * string(6) "cherry"
 * }
 * Union of $b and $a:
 * array(3) {
 * ["a"]=>
 * string(4) "pear"
 * ["b"]=>
 * string(10) "strawberry"
 * ["c"]=>
 * string(6) "cherry"
 * }
 * Elements of arrays are equal for the comparison if they have the same key and value.
 *
 * This is the walk. PH7_HashmapCmp() below is the entry point every caller uses: it
 * holds the identity shortcut and php's recursion mark, so that every `return` here
 * can stay a plain `return`.
 */
static sxi32 HashmapCmpWalk(
	ph7_hashmap *pLeft,  /* Left hashmap */
	ph7_hashmap *pRight, /* Right hashmap */
	int bStrict,         /* TRUE for strict comparison */
	int iNest            /* Nesting depth counter */
	)
{
	ph7_hashmap_node *pLe,*pRe;
	sxi32 rc;
	sxu32 n;
	if( pLeft->nEntry != pRight->nEntry ){
		/* Must have the same number of entries */
		return pLeft->nEntry > pRight->nEntry ? 1 : -1;
	}
	if( bStrict ){
		/* PHP's '===' on arrays is ORDER-SENSITIVE: the two maps must hold the
		 * same key/value pairs, with identical key types, in the same insertion
		 * order. Walk both in insertion order (pFirst, then the pPrev chain, per
		 * this file's forward-iteration convention) in lockstep and compare each
		 * position's key then value. (Loose '==' below stays order-insensitive,
		 * matching each left key by lookup into the right map.) */
		ph7_hashmap_node *pLs = PH7_HashmapFirst(pLeft);
		ph7_hashmap_node *pRs = PH7_HashmapFirst(pRight);
		for( n = pLeft->nEntry ; n > 0 ; n-- ){
			/* Keys must match in type and value at this position */
			if( pLs->iType != pRs->iType ){
				return 1;
			}
			if( pLs->iType == HASHMAP_INT_NODE ){
				if( pLs->xKey.iKey != pRs->xKey.iKey ){
					return 1;
				}
			}else{
				SyBlob *pLk = &pLs->xKey.sKey;
				SyBlob *pRk = &pRs->xKey.sKey;
				if( SyBlobLength(pLk) != SyBlobLength(pRk)
				 || (SyBlobLength(pLk) > 0
				  && SyMemcmp(SyBlobData(pLk),SyBlobData(pRk),SyBlobLength(pLk)) != 0) ){
					return 1;
				}
			}
			/* Values must be strictly identical */
			if( HashmapNodeCmp(pLs,pRs,TRUE,iNest+1) != 0 ){
				return 1;
			}
			pLs = pLs->pPrev; /* Reverse link = insertion order */
			pRs = pRs->pPrev;
		}
		return 0; /* Same pairs, same order */
	}
	/* Point to the first inserted entry of the left hashmap */
	pLe = PH7_HashmapFirst(pLeft);
	pRe = 0; /* cc warning */
	/* Perform the comparison */
	n = pLeft->nEntry;
	for(;;){
		if( n < 1 ){
			break;
		}
		if( pLe->iType == HASHMAP_INT_NODE){
			/* Int key */
			rc = HashmapLookupIntKey(&(*pRight),pLe->xKey.iKey,&pRe);
		}else{
			SyBlob *pKey = &pLe->xKey.sKey;
			/* Blob key */
			rc = HashmapLookupBlobKey(&(*pRight),SyBlobData(pKey),SyBlobLength(pKey),&pRe);
		}
		if( rc != SXRET_OK ){
			/* No such entry in the right side */
			return 1;
		}
		rc = 0;
		if( bStrict ){
			/* Make sure,the keys are of the same type */
			if( pLe->iType != pRe->iType ){
				rc = 1;
			}
		}
		if( !rc ){
			/* Compare nodes */
			rc = HashmapNodeCmp(pLe,pRe,bStrict,iNest+1);
		}
		if( rc != 0 ){
			/* Nodes key/value differ */
			return rc;
		}
		/* Point to the next entry */
		pLe = pLe->pPrev; /* Reverse link */
		n--;
	}
	return 0; /* Hashmaps are equals */
}
PH7_PRIVATE sxi32 PH7_HashmapCmp(
	ph7_hashmap *pLeft,  /* Left hashmap */
	ph7_hashmap *pRight, /* Right hashmap */
	int bStrict,         /* TRUE for strict comparison */
	int iNest            /* Nesting depth counter */
	)
{
	sxi32 rc;
	if( pLeft == pRight ){
		/* Same hashmap instance. This can easily happen since hashmaps are passed by reference.
		 * Unlike the zend engine.
		 * php tests this FIRST too, above its own recursion guard, and that order is
		 * observable: `$a[] = &$a; $a == $a` is TRUE, not a refusal.
		 */
		return 0;
	}
	if( (pLeft->iFlags & HASHMAP_COMPARING) || iNest > PH7_CMP_MAX_DEPTH ){
		/* Either this map is its own descendant -- php's GC_IS_RECURSIVE(ht1) test, an
		 * ANCESTOR question that a depth counter cannot answer: a counter refuses data
		 * that is merely deep, and only notices a cycle once it has walked 31 levels of
		 * it -- or the finite-nesting backstop tripped. Both are php's catchable
		 * Error, recorded here and raised by whichever door onto the comparator can
		 * throw (an operator, a switch arm, a builtin's own context). */
		PH7_CmpRefusalNesting(pLeft->pVm);
		return 1;
	}
	pLeft->iFlags |= HASHMAP_COMPARING;
	rc = HashmapCmpWalk(&(*pLeft),&(*pRight),bStrict,iNest);
	pLeft->iFlags &= ~HASHMAP_COMPARING;
	return rc;
}
/*
 * php's SEPARATE_ZVAL on one element: a node bound to a REFERENCE (`['k' => &$v]`
 * carried into a copy) is given a private slot holding a copy of the value,
 * installed in place so the node keeps its key and its position. A write to the
 * node then lands in the copy instead of in the caller's variable. Returns the
 * node's own value, or 0 if it has none.
 */
PH7_PRIVATE ph7_value * HashmapNodeUnbind(ph7_vm *pVm,ph7_hashmap_node *pNode)
{
	ph7_value *pOld = HashmapExtractNodeValue(pNode);
	ph7_value *pNew;
	ph7_value sSafe;
	if( pOld == 0 ){
		return 0;
	}
	if( !PH7_HashmapNodeIsRef(pNode) ){
		/* Already this node's own value. */
		return pOld;
	}
	/* Shallow snapshot first: reserving used to grow (move) pVm->aMemObj, and
	 * pOld points into it -- the same rule HashmapInsertIntKey follows. Redundant
	 * now the table is segmented; left for the harvest sweep. */
	sSafe = *pOld;
	pNew = PH7_ReserveMemObj(pVm);
	if( pNew == 0 ){
		return 0;
	}
	PH7_MemObjStore(&sSafe,pNew);
	PH7_VmRefObjRemove(pVm,pNode->nValIdx,0,pNode);
	pNode->iFlags &= ~HASHMAP_NODE_FOREIGN_OBJ;
	pNode->nValIdx = pNew->nIdx;
	return pNew;
}
/*
 * Duplicate a hashmap node.
 * This function is used by HashmapMerge, HashmapOverwrite and PH7_HashmapDup.
 */
static sxi32 HashmapDuplicateNode(
	ph7_hashmap *pDest,
	ph7_hashmap_node *pEntry,
	ph7_value *pVal,
	int iAction /* 0: Merge, 1: Overwrite, 2: Dup */
	)
{
	ph7_value sSafeVal;
	ph7_value sKey;
	sxi32 rc;

	if( PH7_HashmapNodeIsRef(&(*pEntry)) || HashmapNodeIsSelfCycle(&(*pEntry)) ){
		/* The source node is a reference — either a FOREIGN one (`[&$x]`, the node points
		 * at an outside slot) or, the case PH7 missed, an element somebody took a
		 * reference TO (`$r = &$a[1]`). php carries an element's reference bit through
		 * array COPIES, so array_merge()/array_slice()/array_replace()/spread all keep
		 * var_dump'ing it as `&int(2)`; flattening it to a value copy lost that. */
		sxu32 nRefIdx = pEntry->nValIdx;
		if( pEntry->iType == HASHMAP_BLOB_NODE ){
			PH7_MemObjInitFromString(pDest->pVm,&sKey,0);
			PH7_MemObjStringAppend(&sKey,(const char *)SyBlobData(&pEntry->xKey.sKey),SyBlobLength(&pEntry->xKey.sKey));
			rc = HashmapInsertByRef(pDest,&sKey,nRefIdx);
			PH7_MemObjRelease(&sKey);
		}else{
			if( iAction == 0 ){ /* Merge: automatic index assign */
				rc = HashmapInsertByRef(pDest,0,nRefIdx);
			}else if( iAction == 1 ){ /* Overwrite: keep the int key */
				PH7_MemObjInitFromInt(pDest->pVm,&sKey,pEntry->xKey.iKey);
				rc = HashmapInsertByRef(pDest,&sKey,nRefIdx);
				PH7_MemObjRelease(&sKey);
			}else{ /* Dup: preserve the int key */
				rc = HashmapKeepIntKey(pDest,pEntry->xKey.iKey,0,nRefIdx,TRUE);
			}
		}
		return rc;
	}
	sSafeVal = *pVal;
	if( iAction != 2 ){
		/* A key pDest already holds is REPLACED, as php's zend_hash_update replaces
		 * the bucket: a referenced element there (`array_replace(['a' => &$y], ...)`)
		 * is unbound first, or the store below would write through it into $y. */
		ph7_hashmap_node *pOld = 0;
		if( pEntry->iType == HASHMAP_BLOB_NODE ){
			HashmapLookupBlobKey(pDest,SyBlobData(&pEntry->xKey.sKey),SyBlobLength(&pEntry->xKey.sKey),&pOld);
		}else if( iAction == 1 ){
			HashmapLookupIntKey(pDest,pEntry->xKey.iKey,&pOld);
		}
		if( pOld && PH7_HashmapNodeIsRef(pOld) ){
			HashmapNodeUnbind(pDest->pVm,pOld);
		}
	}

	if( pEntry->iType == HASHMAP_BLOB_NODE ){
		/* Blob key insertion */
		PH7_MemObjInitFromString(pDest->pVm,&sKey,0);
		PH7_MemObjStringAppend(&sKey,(const char *)SyBlobData(&pEntry->xKey.sKey),SyBlobLength(&pEntry->xKey.sKey));
		rc = PH7_HashmapInsert(pDest,&sKey,&sSafeVal);
		PH7_MemObjRelease(&sKey);
	}else{
		/* Int key */
		if( iAction == 0 ){ /* Merge */
			rc = HashmapInsert(pDest,0/* Automatic index assign */,&sSafeVal);
		}else if( iAction == 1 ){ /* Overwrite */
			PH7_MemObjInitFromInt(pDest->pVm,&sKey,pEntry->xKey.iKey);
			rc = PH7_HashmapInsert(pDest,&sKey,&sSafeVal);
			PH7_MemObjRelease(&sKey);
		}else{ /* Dup */
			rc = HashmapKeepIntKey(pDest,pEntry->xKey.iKey,&sSafeVal,0,FALSE);
		}
	}
	return rc;
}
/*
 * Merge two hashmaps.
 * Note on the merge process
 * According to the PHP language reference manual.
 *  Merges the elements of two arrays together so that the values of one are appended
 *  to the end of the previous one. It returns the resulting array (pDest).
 *  If the input arrays have the same string keys, then the later value for that key
 *  will overwrite the previous one. If, however, the arrays contain numeric keys
 *  the later value will not overwrite the original value, but will be appended.
 *  Values in the input array with numeric keys will be renumbered with incrementing
 *  keys starting from zero in the result array.
 */
PH7_PRIVATE sxi32 HashmapMerge(ph7_hashmap *pSrc,ph7_hashmap *pDest)
{
	ph7_hashmap_node *pEntry;
	ph7_value *pVal;
	sxi32 rc;
	sxu32 n;
	if( pSrc == pDest ){
		/* Same map. This can easily happen since hashmaps are passed by reference.
		 * Unlike the zend engine.
		 */
		return SXRET_OK;
	}
	n = 0;
	if( pSrc->bVec ){
		/* A vector source appends slot by slot, as HashmapDuplicateNode appends an
		 * int-keyed element -- up to an element that is a reference or the map
		 * itself, which goes through the copy by reference and needs the node */
		for( ; n < pSrc->nEntry && pSrc->bVec ; ++n ){
			pVal = HashmapVecValue(&(*pSrc),(sxi64)n);
			if( pVal == 0 ){
				continue;
			}
			if( PH7_VmSlotHolderCount(pSrc->pVm,pSrc->aVec[n]) >= 2
			 || ((pVal->iFlags & MEMOBJ_HASHMAP) && (ph7_hashmap *)pVal->x.pOther == pSrc) ){
				break;
			}else{
				ph7_value sSafeVal = *pVal;
				rc = HashmapInsert(&(*pDest),0,&sSafeVal);
				if( rc != SXRET_OK ){
					return rc;
				}
			}
		}
		if( n >= pSrc->nEntry ){
			return SXRET_OK;
		}
	}
	/* Point to the first entry not yet merged in the source */
	pEntry = n > 0 ? HashmapNodeAtPos(&(*pSrc),n) : PH7_HashmapFirst(pSrc);
	/* Perform the merge */
	for( ; n < pSrc->nEntry ; ++n ){
		/* Extract the node value */
		pVal = HashmapExtractNodeValue(pEntry);
		if( pVal ){
			/* Make a local copy of the value.
			 * The insertion call below may trigger a memory pool reallocation
			 * which will invalidate the 'pVal' pointer since it points
			 * to the old pool.
			 */
			rc = HashmapDuplicateNode(pDest,pEntry,pVal,0);
		}else{
			rc = SXRET_OK;
		}
		if( rc != SXRET_OK ){
			return rc;
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
	}
	return SXRET_OK;
}
/*
 * Overwrite entries with the same key.
 * Refer to the [array_replace()] implementation for more information.
 *  According to the PHP language reference manual.
 *  array_replace() replaces the values of the first array with the same values
 *  from all the following arrays. If a key from the first array exists in the second
 *  array, its value will be replaced by the value from the second array. If the key
 *  exists in the second array, and not the first, it will be created in the first array.
 *  If a key only exists in the first array, it will be left as is. If several arrays
 *  are passed for replacement, they will be processed in order, the later arrays
 *  overwriting the previous values.
 *  array_replace() is not recursive : it will replace values in the first array
 *  by whatever type is in the second array.
 */
PH7_PRIVATE sxi32 HashmapOverwrite(ph7_hashmap *pSrc,ph7_hashmap *pDest)
{
	ph7_hashmap_node *pEntry;
	ph7_value *pVal;
	sxi32 rc;
	sxu32 n;
	if( pSrc == pDest ){
		/* Same map. This can easily happen since hashmaps are passed by reference.
		 * Unlike the zend engine.
		 */
		return SXRET_OK;
	}
	/* Point to the first inserted entry in the source */
	pEntry = PH7_HashmapFirst(pSrc);
	/* Perform the merge */
	for( n = 0 ; n < pSrc->nEntry ; ++n ){
		/* Extract the node value */
		pVal = HashmapExtractNodeValue(pEntry);
		if( pVal ){
			rc = HashmapDuplicateNode(pDest,pEntry,pVal,1);
		}else{
			rc = SXRET_OK;
		}
		if( rc != SXRET_OK ){
			return rc;
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
	}
	return SXRET_OK;
}
/*
 * Duplicate the contents of a hashmap. Store the copy in pDest.
 * Refer to the [array_pad(),array_copy(),...] implementation for more information.
 */
PH7_PRIVATE sxi32 PH7_HashmapDup(ph7_hashmap *pSrc,ph7_hashmap *pDest)
{
	ph7_hashmap_node *pEntry;
	ph7_value *pVal;
	sxi32 rc;
	sxu32 n;
	if( pSrc == pDest ){
		/* Same map. This can easily happen since hashmaps are passed by reference.
		 * Unlike the zend engine.
		 */
		return SXRET_OK;
	}
	if( pSrc->bVec ){
		/* A vector copies slot by slot -- unless one of its elements is a reference
		 * or the map itself, which HashmapDuplicateNode carries through the copy
		 * by reference and which only the node form can say. */
		for( n = 0 ; n < pSrc->nEntry ; ++n ){
			pVal = HashmapVecValue(&(*pSrc),(sxi64)n);
			if( pVal && (PH7_VmSlotHolderCount(pSrc->pVm,pSrc->aVec[n]) >= 2
			 || ((pVal->iFlags & MEMOBJ_HASHMAP) && (ph7_hashmap *)pVal->x.pOther == pSrc)) ){
				break;
			}
		}
		if( n >= pSrc->nEntry ){
			for( n = 0 ; n < pSrc->nEntry ; ++n ){
				pVal = HashmapVecValue(&(*pSrc),(sxi64)n);
				if( pVal ){
					ph7_value sSafeVal = *pVal;
					rc = HashmapKeepIntKey(&(*pDest),(sxi64)n,&sSafeVal,0,FALSE);
					if( rc != SXRET_OK ){
						return rc;
					}
				}
			}
			return SXRET_OK;
		}
		PH7_HashmapToNodes(&(*pSrc));
	}
	/* Point to the first inserted entry in the source */
	pEntry = pSrc->pHead;
	/* Perform the duplication */
	for( n = 0 ; n < pSrc->nEntry ; ++n ){
		/* Extract the node value */
		pVal = HashmapExtractNodeValue(pEntry);
		if( pVal ){
			rc = HashmapDuplicateNode(pDest,pEntry,pVal,2);
		}else{
			rc = SXRET_OK;
		}
		if( rc != SXRET_OK ){
			return rc;
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
	}
	return SXRET_OK;
}
/*
 * Replace (or add) one element of pDest with pEntry's, as array_replace() does for
 * each element: a referenced source element is bound by reference, any other is
 * copied, and an element pDest already holds under that key is replaced, not
 * written through.
 */
PH7_PRIVATE sxi32 HashmapOverwriteNode(ph7_hashmap *pDest,ph7_hashmap_node *pEntry)
{
	ph7_value *pVal = HashmapExtractNodeValue(pEntry);
	if( pVal == 0 ){
		return SXRET_OK;
	}
	return HashmapDuplicateNode(pDest,pEntry,pVal,1);
}
/*
 * Duplicate a hashmap, flattening every foreign (by-reference) node into a
 * plain value copy. php 8.1 gives a COPY of $GLOBALS pure value semantics
 * ($snap = $GLOBALS snapshots the symbol table: later writes on either side
 * never affect the other) — unlike ordinary array copies, where reference
 * elements stay live — so the $GLOBALS store path (PH7_MemObjStore) uses
 * this instead of PH7_HashmapDup.
 */
PH7_PRIVATE sxi32 PH7_HashmapDupMaterialized(ph7_hashmap *pSrc,ph7_hashmap *pDest)
{
	ph7_hashmap_node *pEntry;
	ph7_value *pVal;
	sxi32 rc;
	sxu32 n;
	if( pSrc == pDest ){
		return SXRET_OK;
	}
	pEntry = PH7_HashmapFirst(pSrc);
	for( n = 0 ; n < pSrc->nEntry ; ++n ){
		/* Extract the node value (resolves foreign references) */
		pVal = HashmapExtractNodeValue(pEntry);
		if( pVal && (pVal->iFlags & MEMOBJ_HASHMAP)
		 && (ph7_hashmap *)pVal->x.pOther == pSrc->pVm->pGlobal ){
			/* A global still holding the live $GLOBALS map is the snapshot's
			 * own destination mid-store ($snap = $GLOBALS registers $snap
			 * before the value lands). php's snapshot — taken when $GLOBALS
			 * is READ, before the assignment — has no such entry, so skip it
			 * (also breaks the would-be infinite recursion). */
			pVal = 0;
		}
		if( pVal ){
			if( pEntry->iType == HASHMAP_BLOB_NODE ){
				rc = HashmapInsertBlobKey(&(*pDest),SyBlobData(&pEntry->xKey.sKey),
					SyBlobLength(&pEntry->xKey.sKey),pVal,0,FALSE);
			}else{
				rc = HashmapKeepIntKey(&(*pDest),pEntry->xKey.iKey,pVal,0,FALSE);
			}
			if( rc != SXRET_OK ){
				return rc;
			}
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
	}
	return SXRET_OK;
}
/*
 * Count the map references held by BY-REFERENCE foreach steps iterating the
 * given hashmap. php's `foreach ($a as &$v)` iterates the LIVE array —
 * appends/deletes inside the body are visited — so a by-ref step's retain
 * must not make writes through the source variable COW-separate away from
 * the loop's map. By-VALUE steps are deliberately NOT discounted: their
 * retain is exactly what makes an in-loop write separate, which is php's
 * iterate-a-snapshot semantic.
 */
static sxi32 HashmapByRefStepRefs(ph7_hashmap *pMap)
{
	ph7_foreach_step *pStep;
	sxi32 nRef = 0;
	for( pStep = pMap->pActiveSteps ; pStep ; pStep = pStep->pNextActive ){
		if( pStep->iFlags & PH7_4EACH_STEP_REF ){
			nRef++;
		}
	}
	return nRef;
}
/*
 * Copy-on-write separation for arrays.
 * If the hashmap inside pValue has iRef > 1 (shared), duplicate it so that
 * pValue owns a private copy. The original map's refcount is decremented.
 * Returns the (possibly new) hashmap pointer.
 * References held by active by-ref foreach steps do not count as sharers
 * (see HashmapByRefStepRefs): writes during `foreach ($a as &$v)` must land
 * on the live map the loop is walking, like php.
 */
/*
 * php's zend_array_dup keeps nInternalPointer: the separated copy's cursor sits on
 * the element at the same POSITION as the original's -- and on the FIRST one when
 * the original's stands past the end, which the dup resets to 0. The dup itself
 * always left it on the first element, so a copy that next() had moved, or that
 * end() was about to move, started over.
 */
static void HashmapCowCopyCursor(ph7_hashmap *pSrc,ph7_hashmap *pDst)
{
	ph7_hashmap_node *pS,*pD;
	sxu32 n;
	if( pSrc->bVec ){
		return; /* its pointer is on key 0, and so is the copy's */
	}
	if( pDst->bVec ){
		if( pSrc->pCurNode == 0 || pSrc->pCurNode == pSrc->pHead ){
			return; /* the copy's pointer already stands where the loop below puts it */
		}
		PH7_HashmapToNodes(&(*pDst));
	}
	pS = pSrc->pHead;
	pD = pDst->pHead;
	for( n = 0 ; pS && pD && n < pSrc->nEntry ; n++ ){
		if( pS == pSrc->pCurNode ){
			pDst->pCurNode = pD;
			pDst->bCurOff = 0;
			return;
		}
		pS = pS->pPrev; /* Reverse link */
		pD = pD->pPrev;
	}
	pDst->pCurNode = pDst->pHead;
	pDst->bCurOff = 0;
}
/*
 * php's by-reference walk FOLLOWS its variable through a copy-on-write separation:
 * `$b = $a` inside `foreach ($a as &$v)` and then a write to $a give $a a copy of its
 * own, and the walk goes on in that copy from the same place, while $b keeps the
 * array it shared. Move every step walking the separated variable's slot nIdx
 * (PH7_4EACH_STEP_VARSRC) from pOld to pNew, its cursor onto the copy's node at the
 * same position; a step that holds its map (a foreach) takes its reference along.
 */
static void HashmapCowMoveSteps(ph7_hashmap *pOld,ph7_hashmap *pNew,sxu32 nIdx)
{
	ph7_foreach_step **ppLink = &pOld->pActiveSteps;
	if( nIdx == SXU32_HIGH ){
		return;
	}
	while( *ppLink ){
		ph7_foreach_step *pStep = *ppLink;
		if( (pStep->iFlags & PH7_4EACH_STEP_VARSRC) && pStep->nSrcSlot == nIdx
		 && ((pStep->iFlags & PH7_4EACH_STEP_NOHOLD) || pOld->iRef > 1) ){
			ph7_hashmap_node *pS = PH7_HashmapFirst(pOld),*pD = PH7_HashmapFirst(pNew),*pCur = 0;
			while( pS && pD && pStep->pCursor ){
				if( pS == pStep->pCursor ){
					pCur = pD;
					break;
				}
				pS = pS->pPrev; /* Reverse link */
				pD = pD->pPrev;
			}
			*ppLink = pStep->pNextActive;
			pStep->pNextActive = pNew->pActiveSteps;
			pNew->pActiveSteps = pStep;
			pStep->pCursor = pCur;
			pStep->xIter.pMap = pNew;
			if( (pStep->iFlags & PH7_4EACH_STEP_NOHOLD) == 0 ){
				pOld->iRef--;
				pNew->iRef++;
			}
			continue;
		}
		ppLink = &pStep->pNextActive;
	}
}
/*
 * TRUE when PH7_HashmapCowSeparate would COPY this value's map: another holder
 * shares it, counted the way the separation counts (a stack copy of a variable
 * does not count, nor does a by-reference foreach walking it).
 */
PH7_PRIVATE int PH7_HashmapCowShared(ph7_vm *pVm,ph7_value *pValue)
{
	ph7_hashmap *pMap = (ph7_hashmap *)pValue->x.pOther;
	sxi32 nRef;
	if( pMap == 0 || pMap == pVm->pGlobal ){
		return FALSE;
	}
	nRef = pMap->iRef - (pMap->pActiveSteps ? HashmapByRefStepRefs(pMap) : 0);
	if( pValue->nIdx != SXU32_HIGH ){
		ph7_value *pBacking = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pValue->nIdx);
		if( pBacking && pBacking != pValue && (pBacking->iFlags & MEMOBJ_HASHMAP)
		 && (ph7_hashmap *)pBacking->x.pOther == pMap ){
			nRef--;
		}
	}
	return nRef >= 2;
}
PH7_PRIVATE ph7_hashmap * PH7_HashmapCowSeparate(ph7_vm *pVm,ph7_value *pValue)
{
	ph7_hashmap *pMap = (ph7_hashmap *)pValue->x.pOther;
	ph7_hashmap *pNew;
	ph7_value *pBacking;
	sxu32 nValIdx;
	int bValueInPool;
	sxi32 nByRefSteps = pMap->pActiveSteps ? HashmapByRefStepRefs(pMap) : 0;
	if( pMap->iRef - nByRefSteps < 2 ){
		/* Sole owner, no separation needed */
		return pMap;
	}
	if( pMap == pVm->pGlobal ){
		/* Never separate $GLOBALS — it is a live view of the symbol table.
		 * (A COPY of $GLOBALS never shares this map: PH7_MemObjStore
		 * materializes a by-value snapshot at assignment, php 8.1.) */
		return pMap;
	}
	/* If this value is a stack copy of a named variable, separate the
	 * backing variable instead so the change persists after the stack
	 * frame is popped. */
	if( pValue->nIdx != SXU32_HIGH ){
		pBacking = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pValue->nIdx);
		if( pBacking && pBacking != pValue
			&& (pBacking->iFlags & MEMOBJ_HASHMAP)
			&& (ph7_hashmap *)pBacking->x.pOther == pMap ){
			/* Undo the stack ref to reveal true sharing count */
			pMap->iRef--;
			if( pMap->iRef - nByRefSteps < 2 ){
				/* After undoing stack ref, sole owner — no separation */
				pMap->iRef++;
				return pMap;
			}
			pNew = PH7_NewHashmap(pVm,0,0);
			if( pNew == 0 ){
				pMap->iRef++;
				return pMap;
			}
			if( PH7_HashmapDup(pMap,pNew) != SXRET_OK ){
				/* Dup failed (OOM) — discard partial copy, restore state */
				PH7_HashmapRelease(pNew,TRUE);
				pMap->iRef++;
				return pMap;
			}
			pNew->iNextIdx = pMap->iNextIdx;
			HashmapCowCopyCursor(pMap,pNew);
			HashmapCowMoveSteps(pMap,pNew,pValue->nIdx);
			pMap->iRef--;  /* Backing variable no longer references old map */
			/* PH7_HashmapDup reserves a memory object per duplicated entry, which
			 * used to grow — and therefore reallocate (move) — pVm->aMemObj and
			 * invalidate the pBacking pointer captured above; the stale pointer
			 * was a hard SIGSEGV once the table was big enough to be mmap-backed.
			 * Redundant since P1 -- the pool's segments are fixed, so a slot's
			 * address never moves. Left for the harvest sweep. */
			pBacking = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pValue->nIdx);
			if( pBacking ){
				pBacking->x.pOther = pNew;
			}
			/* Update the stack value to match */
			pValue->x.pOther = pNew;
			pNew->iRef++;  /* +1 for stack (pValue); iRef=1 from NewHashmap covers pBacking */
			return pNew;
		}
	}
	/* Some callers (e.g. OP_STORE_IDX, by-ref foreach) pass a pValue that points
	 * directly into pVm->aMemObj, and PH7_HashmapDup below reserves a memory
	 * object per duplicated entry — which used to reallocate (move) the table and
	 * leave such a pValue dangling, so the slot identity is captured here and the
	 * write-back re-resolves from the index. Redundant since P1 -- the pool's
	 * segments are fixed, so a slot's address never moves. Left for the harvest
	 * sweep. */
	nValIdx = pValue->nIdx;
	bValueInPool = ( nValIdx != SXU32_HIGH
		&& (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nValIdx) == pValue );
	pNew = PH7_NewHashmap(pVm,0,0);
	if( pNew == 0 ){
		/* Allocation failure — fall through with shared map */
		return pMap;
	}
	if( PH7_HashmapDup(pMap,pNew) != SXRET_OK ){
		/* Dup failed (OOM) — discard partial copy, keep original */
		PH7_HashmapRelease(pNew,TRUE);
		return pMap;
	}
	pNew->iNextIdx = pMap->iNextIdx;
	HashmapCowCopyCursor(pMap,pNew);
	HashmapCowMoveSteps(pMap,pNew,nValIdx);
	pMap->iRef--;
	if( bValueInPool ){
		/* Re-resolve pValue's slot. Redundant since P1 (see above): the dup can no
		 * longer move it. Left for the harvest sweep. */
		pValue = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nValIdx);
		if( pValue == 0 ){
			return pNew;
		}
	}
	pValue->x.pOther = pNew;
	return pNew;
}
/*
 * Perform the union of two hashmaps.
 * This operation is performed only if the user uses the '+' operator
 * with a variable holding an array as follows:
 * <?php
 * $a = array("a" => "apple", "b" => "banana");
 * $b = array("a" => "pear", "b" => "strawberry", "c" => "cherry");
 * $c = $a + $b; // Union of $a and $b
 * echo "Union of \$a and \$b: \n";
 * var_dump($c);
 * $c = $b + $a; // Union of $b and $a
 * echo "Union of \$b and \$a: \n";
 * var_dump($c);
 * ?>
 * When executed, this script will print the following:
 * Union of $a and $b:
 * array(3) {
 *  ["a"]=>
 *  string(5) "apple"
 *  ["b"]=>
 * string(6) "banana"
 *  ["c"]=>
 * string(6) "cherry"
 * }
 * Union of $b and $a:
 * array(3) {
 * ["a"]=>
 * string(4) "pear"
 * ["b"]=>
 * string(10) "strawberry"
 * ["c"]=>
 * string(6) "cherry"
 * }
 * The + operator returns the right-hand array appended to the left-hand array;
 * For keys that exist in both arrays, the elements from the left-hand array will be used
 * and the matching elements from the right-hand array will be ignored.
 */
PH7_PRIVATE sxi32 PH7_HashmapUnion(ph7_hashmap *pLeft,ph7_hashmap *pRight)
{
	ph7_hashmap_node *pEntry;
	sxi32 rc = SXRET_OK;
	ph7_value *pObj;
	sxu32 n;
	if( pLeft == pRight ){
		/* Same map. This can easily happen since hashmaps are passed by reference.
		 * Unlike the zend engine.
		 */
		return SXRET_OK;
	}
	/* Perform the union */
	pEntry = PH7_HashmapFirst(pRight);
	for(n = 0 ; n < pRight->nEntry ; ++n ){
		/* Make sure the given key does not exists in the left array */
		if( pEntry->iType == HASHMAP_BLOB_NODE ){
			/* BLOB key */
			if( SXRET_OK !=
				HashmapLookupBlobKey(&(*pLeft),SyBlobData(&pEntry->xKey.sKey),SyBlobLength(&pEntry->xKey.sKey),0) ){
					pObj = HashmapExtractNodeValue(pEntry);
					if( pObj ){
						ph7_value sSafeVal = *pObj;
						/* Perform the insertion */
						rc = HashmapInsertBlobKey(&(*pLeft),SyBlobData(&pEntry->xKey.sKey),SyBlobLength(&pEntry->xKey.sKey),
							&sSafeVal,0,FALSE);
						if( rc != SXRET_OK ){
							return rc;
						}
					}
			}
		}else{
			/* INT key */
			if( SXRET_OK != HashmapLookupIntKey(&(*pLeft),pEntry->xKey.iKey,0) ){
				pObj = HashmapExtractNodeValue(pEntry);
				if( pObj ){
					ph7_value sSafeVal = *pObj;
					/* Perform the insertion */
					rc = HashmapKeepIntKey(&(*pLeft),pEntry->xKey.iKey,&sSafeVal,0,FALSE);
					if( rc != SXRET_OK ){
						return rc;
					}
				}
			}
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
	}
	return SXRET_OK;
}
/*
 * Allocate a new hashmap.
 * Return a pointer to the freshly allocated hashmap on success.NULL otherwise.
 */
PH7_PRIVATE ph7_hashmap * PH7_NewHashmap(
	ph7_vm *pVm,              /* VM that trigger the hashmap creation */
	sxu32 (*xIntHash)(sxi64), /* Hash function for int keys.NULL otherwise*/
	sxu32 (*xBlobHash)(const void *,sxu32) /* Hash function for BLOB keys.NULL otherwise */
	)
{
	ph7_hashmap *pMap;
	/* Allocate a new instance */
	pMap = (ph7_hashmap *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(ph7_hashmap));
	if( pMap == 0 ){
		return 0;
	}
	/* Zero the structure */
	SyZero(pMap,sizeof(ph7_hashmap));
	/* Fill in the structure */
	pMap->pVm = &(*pVm);
	pMap->iRef = 1;
	pMap->bVec = 1; /* every array starts out a list: see "The vector form" */
	/* Default hash functions */
	pMap->xIntHash  = xIntHash ? xIntHash : IntHash;
	pMap->xBlobHash = xBlobHash ? xBlobHash : BinHash;
	return pMap;
}
/*
 * Install superglobals in the given virtual machine.
 * Note on superglobals.
 *  According to the PHP language reference manual.
 *  Superglobals are built-in variables that are always available in all scopes.
*   Description
*   Several predefined variables in PHP are "superglobals", which means they
*   are available in all scopes throughout a script. There is no need to do
*   global $variable; to access them within functions or methods.
*   These superglobal variables are:
*    $GLOBALS
*    $_SERVER
*    $_GET
*    $_POST
*    $_FILES
*    $_COOKIE
*    $_SESSION
*    $_REQUEST
*    $_ENV
*/
PH7_PRIVATE sxi32 PH7_HashmapCreateSuper(ph7_vm *pVm)
{
	static const char * azSuper[] = {
		"_SERVER",   /* $_SERVER */
		"_GET",      /* $_GET */
		"_POST",     /* $_POST */
		"_FILES",    /* $_FILES */
		"_COOKIE",   /* $_COOKIE */
		"_SESSION",  /* $_SESSION */
		"_REQUEST",  /* $_REQUEST */
		"_ENV"       /* $_ENV */
	};
	ph7_hashmap *pMap;
	ph7_value *pObj;
	SyString *pFile;
	sxi32 rc;
	sxu32 n;
	/* Allocate a new hashmap for the $GLOBALS array */
	pMap = PH7_NewHashmap(&(*pVm),0,0);
	if( pMap == 0 ){
		return SXERR_MEM;
	}
	PH7_HashmapToNodes(pMap); /* $GLOBALS is a symbol table, never a list */
	pVm->pGlobal = pMap;
	pVm->bGlobalsArranged = 0;
	/* Reserve a ph7_value for the $GLOBALS array*/
	pObj = PH7_ReserveMemObj(&(*pVm));
	if( pObj == 0 ){
		return SXERR_MEM;
	}
	/* Record object index -- before the init below zeroes it. It used to be read
	 * after, which answered 0 whatever the slot: right only while $GLOBALS was
	 * the pool's first slot, and a compile that freed two slots (a nested array
	 * literal as a default) put $_SERVER there instead. */
	pVm->nGlobalIdx = pObj->nIdx;
	PH7_MemObjInitFromArray(&(*pVm),pObj,pMap);
	pObj->nIdx = pVm->nGlobalIdx;
	/* Install the special $GLOBALS array */
	rc = SyHashInsert(&pVm->hSuper,(const void *)"GLOBALS",sizeof("GLOBALS")-1,SX_INT_TO_PTR(pVm->nGlobalIdx));
	if( rc != SXRET_OK ){
		return rc;
	}
	PH7_VmSuperNote(&(*pVm),"GLOBALS",sizeof("GLOBALS")-1);
	/* Install superglobals now */
	for( n =  0 ; n < SX_ARRAYSIZE(azSuper)  ; n++ ){
		ph7_value *pSuper;
		/* Request an empty array */
		pSuper = ph7_new_array(&(*pVm));
		if( pSuper == 0 ){
			return SXERR_MEM;
		}
		/* Install */
		rc = ph7_vm_config(&(*pVm),PH7_VM_CONFIG_CREATE_SUPER,azSuper[n]/* Super-global name*/,pSuper/* Super-global value */);
		if( rc != SXRET_OK ){
			return rc;
		}
		/* Release the value now it have been installed */
		ph7_release_value(&(*pVm),pSuper);
	}
	/* $_SESSION is not defined until a session starts or code writes it. */
	{
		SyHashEntry *pSess = PH7_VmSuperGet(&(*pVm),"_SESSION",sizeof("_SESSION")-1);
		pVm->nSuperUndef = 0;
		if( pSess ){
			ph7_value *pVal = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,(sxu32)SX_PTR_TO_INT(pSess->pUserData));
			if( pVal ){
				PH7_MemObjRelease(pVal);
			}
			PH7_VmSuperSetUndef(&(*pVm),(sxu32)SX_PTR_TO_INT(pSess->pUserData),1);
		}
	}
	/* Set some $_SERVER entries */
	pFile = (SyString *)SySetPeek(&pVm->aFiles);
	/*
	 * 'SCRIPT_FILENAME'
	 * The absolute pathname of the currently executing script.
	 */
	ph7_vm_config(pVm,PH7_VM_CONFIG_SERVER_ATTR,
		"SCRIPT_FILENAME",
		pFile ? pFile->zString : ":Memory:",
		pFile ? pFile->nByte : sizeof(":Memory:") - 1
		);
	/* All done,all super-global are installed now */
	return SXRET_OK;
}
/*
 * Release a hashmap.
 */
PH7_PRIVATE sxi32 PH7_HashmapRelease(ph7_hashmap *pMap,int FreeDS)
{
	ph7_hashmap_node *pEntry,*pNext;
	ph7_vm *pVm = pMap->pVm;
	sxu32 n;
	sxu32 nFenceIn;
	ph7_class_instance *pExcIn;
	ph7_class_instance *pThrown = 0; /* what this release's destructors threw, newest */
	if( pMap == pVm->pGlobal ){
		/* Cannot delete the $GLOBALS array */
		PH7_VmThrowError(pMap->pVm,0,PH7_CTX_NOTICE,"$GLOBALS is a read-only array,deletion is forbidden");
		return SXRET_OK;
	}
	if( pMap->pActiveSteps && pMap->bVec ){
		PH7_HashmapToNodes(&(*pMap)); /* the parking below is written for node cursors */
	}
	if( pMap->pActiveSteps ){
		/* Every node is about to be freed WITHOUT going through
		 * PH7_HashmapUnlinkNode, so its cursor fixup never runs. Park any
		 * live foreach cursor on this map (reachable: array_erase() on the
		 * live map of a by-ref foreach — the CowSeparate discount keeps the
		 * loop's map writable). A NULL cursor ends the loop cleanly at the
		 * next step, or resumes on a fresh insert via the link-time re-arm. */
		ph7_foreach_step *pStep;
		for( pStep = pMap->pActiveSteps ; pStep ; pStep = pStep->pNextActive ){
			pStep->pCursor = 0;
		}
	}
	/* Start the release process. Every element is destroyed even when a destructor
	 * throws: php runs each one with the exception before it pending and chains the
	 * next throw onto it (zend_objects_destroy_object), then the newest one leaves
	 * the release. A throw finding no handler inside its own destructor parks at
	 * the fence instead of running an outer catch in the middle of the release. */
	nFenceIn = pVm->nThrowFence;
	pExcIn = pVm->pFencedExc;
	pVm->pFencedExc = 0;
	pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
	n = 0;
	if( pMap->bVec ){
		/* The vector form: the slots are taken off the map before the first value
		 * goes, so a destructor that reaches it sees it empty rather than half
		 * released (and cannot move the array the walk is reading) */
		sxu32 *aVec = pMap->aVec;
		sxu32 nVec = pMap->nEntry;
		pMap->aVec = 0;
		pMap->nVecCap = 0;
		pMap->nEntry = 0;
		for( n = 0 ; n < nVec ; ++n ){
			PH7_VmSlotVecRelease(pVm,aVec[n]);
			if( pVm->pFencedExc ){
				ph7_class_instance *pNew = pVm->pFencedExc;
				pVm->pFencedExc = 0;
				if( pThrown ){
					PH7_VmExceptionChainPrevious(pNew,pThrown);
					PH7_ClassInstanceUnref(pThrown);
				}
				pThrown = pNew; /* (the fence's reference) */
			}
		}
		if( aVec ){
			SyMemBackendFree(&pVm->sAllocator,aVec);
		}
	}
	pEntry = pMap->pHead;
	for(;;){
		if( n >= pMap->nEntry || pEntry == 0 ){
			break;
		}
		pNext = pEntry->pPrev; /* Reverse link */
		/* Remove the reference from the foreign table */
		PH7_VmRefObjRemove(pVm,pEntry->nValIdx,0,pEntry);
		/* Restore the ph7_value to the free list if this node was its last holder
		 * (PH7_HashmapUnlinkNode explains both halves) */
		PH7_VmReleaseUnheldSlot(pVm,pEntry->nValIdx);
		if( pVm->pFencedExc ){
			ph7_class_instance *pNew = pVm->pFencedExc;
			pVm->pFencedExc = 0;
			if( pThrown ){
				PH7_VmExceptionChainPrevious(pNew,pThrown);
				PH7_ClassInstanceUnref(pThrown);
			}
			pThrown = pNew; /* (the fence's reference) */
		}
		/* Release the node */
		if( pEntry->iType == HASHMAP_BLOB_NODE ){
			SyBlobRelease(&pEntry->xKey.sKey);
		}
		SyMemBackendPoolFree(&pVm->sAllocator,pEntry);
		/* Point to the next entry */
		pEntry = pNext;
		n++;
	}
	pVm->nThrowFence = nFenceIn;
	pVm->pFencedExc = pExcIn;
	if( pMap->nEntry > 0 ){
		/* Release the hash bucket */
		SyMemBackendFree(&pVm->sAllocator,pMap->apBucket);
	}
	if( pThrown ){
		/* Raised after the map is gone from under the caller's feet but before its
		 * storage is reused: the throw is the release's own, from where it ran. */
		/* (parked for the executor's fetch-point router, as a destructor's own
		 * throw out of a release is: nothing here can route it) */
		VmBoundaryPark(pVm,VmThrowException(pVm,pThrown));
		PH7_ClassInstanceUnref(pThrown);
	}
	if( FreeDS ){
		/* Free the whole instance -- and stop the collector's root buffer naming
		 * memory that is going back to the pool. */
		PH7_GcForget(pVm,(void *)pMap,1);
		SyMemBackendPoolFree(&pVm->sAllocator,pMap);
	}else{
		/* Keep the instance but reset it's fields */
		pMap->apBucket = 0;
		pMap->iNextIdx = 0;
	pMap->bIntKeySeen = 0;
		pMap->nEntry = pMap->nSize = 0;
		pMap->pHead = pMap->pTail = pMap->pCurNode = 0;
	}
	return SXRET_OK;
}
/*
 * Decrement the reference count of a given hashmap.
 * If the count reaches zero which mean no more variables
 * are pointing to this hashmap,then release the whole instance.
 */
PH7_PRIVATE void  PH7_HashmapUnref(ph7_hashmap *pMap)
{
	ph7_vm *pVm = pMap->pVm;
	/* TICKET 1432-49: $GLOBALS is not subject to garbage collection */
	pMap->iRef--;
	if( pMap->iRef < 1 && pMap != pVm->pGlobal){
		PH7_HashmapRelease(pMap,TRUE);
	}else if( pMap->iRef >= 1 ){
		/* Still held -- but by whom? A drop that does NOT reach zero is the only
		 * event that can strand a cycle, so it is what the collector buffers. */
		PH7_GcPossibleRoot(pVm,(void *)pMap,1);
	}
}
/*
 * Check if a given key exists in the given hashmap.
 * Write a pointer to the target node on success.
 * Otherwise SXERR_NOTFOUND is returned on failure.
 */
PH7_PRIVATE sxi32 PH7_HashmapLookup(
	ph7_hashmap *pMap,        /* Target hashmap */
	ph7_value *pKey,          /* Lookup key */
	ph7_hashmap_node **ppNode /* OUT: Target node on success */
	)
{
	sxi32 rc;
	if( pMap->nEntry < 1 ){
		/* TICKET 1433-25: Don't bother hashing,the hashmap is empty anyway.
		 */
		return SXERR_NOTFOUND;
	}
	rc = HashmapLookup(&(*pMap),&(*pKey),ppNode);
	return rc;
}
/*
 * The same lookup, answering the VALUE SLOT rather than the node: what a read
 * that only wants the element needs, and all a storage form with no nodes
 * could hand out without turning its array back into them.
 */
PH7_PRIVATE sxi32 PH7_HashmapLookupSlot(ph7_hashmap *pMap,ph7_value *pKey,sxu32 *pnSlot)
{
	ph7_hashmap_node *pNode = 0;
	sxi32 rc;
	if( pMap->nEntry < 1 ){
		return SXERR_NOTFOUND;
	}
	if( pMap->bVec ){
		/* HashmapLookup's key rule, answered from the vector: no string key is
		 * there, and an integer one is when it is a position */
		if( HashmapLookup(&(*pMap),&(*pKey),0) != SXRET_OK ){
			return SXERR_NOTFOUND;
		}
		*pnSlot = pMap->aVec[pKey->x.iVal]; /* found means an int key: pKey holds it */
		return SXRET_OK;
	}
	rc = HashmapLookup(&(*pMap),&(*pKey),&pNode);
	if( rc != SXRET_OK || pNode == 0 ){
		return SXERR_NOTFOUND;
	}
	*pnSlot = pNode->nValIdx;
	return SXRET_OK;
}
/* ...and the slot of the LAST element, for a door that has just appended it. */
PH7_PRIVATE sxi32 PH7_HashmapLastSlot(ph7_hashmap *pMap,sxu32 *pnSlot)
{
	if( pMap->nEntry < 1 ){
		return SXERR_NOTFOUND;
	}
	if( pMap->bVec ){
		*pnSlot = pMap->aVec[pMap->nEntry - 1];
		return SXRET_OK;
	}
	if( pMap->pTail == 0 ){
		return SXERR_NOTFOUND;
	}
	*pnSlot = pMap->pTail->nValIdx;
	return SXRET_OK;
}
/*
 * Insert a given key and it's associated value (if any) in the given
 * hashmap.
 * If a node with the given key already exists in the database
 * then this function overwrite the old value.
 */
PH7_PRIVATE sxi32 PH7_HashmapInsert(
	ph7_hashmap *pMap, /* Target hashmap */
	ph7_value *pKey,   /* Lookup key */
	ph7_value *pVal    /* Node value.NULL otherwise */
	)
{
	sxi32 rc;
	/* Storing the $GLOBALS array itself as a VALUE is fine in php ($a[] =
	 * $GLOBALS copies the symbol table); the old TICKET 1433-35 guard that
	 * forbade it was a PH7-ism. Writes INTO $GLOBALS are handled inside
	 * HashmapInsert (they create real global variables, php 8.1). */
	rc = HashmapInsert(&(*pMap),&(*pKey),&(*pVal));
	return rc;
}
/*
 * Insert (or overwrite) an entry under a RAW string key: php's zend_hash_update()
 * as opposed to the zend_symtable_update() every array subscript goes through, so
 * a numeric-looking NAME is kept as a string key instead of folding to the integer
 * one. php reaches for this where a name comes from OUTSIDE the language — the
 * session store's `7|i:1;` really does become a string key "7" that no `$_SESSION[7]`
 * or `$_SESSION["7"]` can then reach. Only such a name-carrying reader should use it.
 */
PH7_PRIVATE sxi32 PH7_HashmapInsertRawKey(
	ph7_hashmap *pMap,   /* Target hashmap */
	const char *zKey,    /* Raw key bytes */
	sxu32 nKey,          /* Key length */
	ph7_value *pVal      /* Node value */
	)
{
	ph7_hashmap_node *pNode = 0;
	if( SXRET_OK == HashmapLookupBlobKey(&(*pMap),zKey,nKey,&pNode) && pNode ){
		ph7_value *pElem = (ph7_value *)PH7_MemObjAt(&pMap->pVm->aMemObj,pNode->nValIdx);
		if( pElem ){
			if( pVal ){
				PH7_MemObjStore(pVal,pElem);
			}else{
				PH7_MemObjToNull(pElem);
			}
		}
		return SXRET_OK;
	}
	return HashmapInsertBlobKey(&(*pMap),zKey,nKey,&(*pVal),0,FALSE);
}
/*
 * Merge entries of pSrc into pDest using PHP merge semantics:
 *   - String keys overwrite same-key entries in pDest.
 *   - Integer keys are renumbered with the destination's auto-index.
 * This is the same routine that backs array_merge().
 */
PH7_PRIVATE sxi32 PH7_HashmapMerge(ph7_hashmap *pSrc,ph7_hashmap *pDest)
{
	return HashmapMerge(&(*pSrc),&(*pDest));
}
/*
 * Copy one element of a map into pDest under pKey (0: the next index), keeping it a
 * REFERENCE when it is one, as php's own copy of an array does (HashmapDuplicateNode):
 * array_values(), array_combine(), array_map(null, ...) and iterator_to_array() over
 * an array build their answer from the elements themselves, and a value copy lost
 * the reference `['k' => &$x]` held.
 */
static sxi32 HashmapCopySlot(ph7_hashmap *pDest,ph7_value *pKey,sxu32 nSlot,int bRef)
{
	ph7_value *pVal = (ph7_value *)PH7_MemObjAt(&pDest->pVm->aMemObj,nSlot);
	ph7_hashmap_node *pOld = 0;
	ph7_value sSafeVal,sKey,*pK = 0;
	sxi32 rc;
	if( pVal == 0 ){
		return SXRET_OK;
	}
	if( pKey ){
		/* Inserting canonicalizes the key IN PLACE; the caller's may be an element. */
		PH7_MemObjInit(pDest->pVm,&sKey);
		PH7_MemObjLoad(pKey,&sKey);
		pK = &sKey;
		if( PH7_HashmapLookup(&(*pDest),pK,&pOld) == SXRET_OK && PH7_HashmapNodeIsRef(pOld) ){
			/* A key this answer already holds as a REFERENCE: php REPLACES the element
			 * (`array_combine([1, true], [&$x, 5])` leaves $x alone), where storing
			 * into it would write through. Rebind it to a slot of its own first. */
			ph7_value *pFresh = PH7_ReserveMemObj(pDest->pVm);
			if( pFresh ){
				HashmapInsertByRef(&(*pDest),pK,pFresh->nIdx);
			}
		}
	}
	if( bRef ){
		rc = HashmapInsertByRef(&(*pDest),pK,nSlot);
	}else{
		/* A local copy: the insertion may reallocate the pool pVal points into. */
		sSafeVal = *pVal;
		rc = PH7_HashmapInsert(&(*pDest),pK,&sSafeVal);
	}
	if( pK ){
		PH7_MemObjRelease(&sKey);
	}
	return rc;
}
PH7_PRIVATE sxi32 PH7_HashmapCopyElem(ph7_hashmap *pDest,ph7_value *pKey,ph7_hashmap_node *pEntry)
{
	return HashmapCopySlot(&(*pDest),pKey,pEntry->nValIdx,
		PH7_HashmapNodeIsRef(&(*pEntry)) || HashmapNodeIsSelfCycle(&(*pEntry)));
}
/*
 * Is a vector element one HashmapDuplicateNode and HashmapInsertNode would carry by
 * reference? Their node test, asked of the slot: somebody else holds it too, or it
 * holds the very map it is in.
 */
static int HashmapVecSlotIsRef(ph7_hashmap *pMap,sxu32 nSlot)
{
	ph7_value *pVal = (ph7_value *)PH7_MemObjAt(&pMap->pVm->aMemObj,nSlot);
	return PH7_VmSlotHolderCount(pMap->pVm,nSlot) >= 2
		|| (pVal && (pVal->iFlags & MEMOBJ_HASHMAP) && (ph7_hashmap *)pVal->x.pOther == pMap);
}
/*
 * ---------------------------------------------------------------------------
 * The cursor: a walk that works on either storage form (see ph7int.h).
 * ---------------------------------------------------------------------------
 */
PH7_PRIVATE void PH7_HashmapCursorInit(ph7_hashmap_cursor *pCur,ph7_hashmap *pMap,int bReverse)
{
	pCur->pMap = pMap;
	pCur->nPos = 0;
	pCur->bReverse = (sxu8)(bReverse ? 1 : 0);
	pCur->bVec = pMap->bVec;
	pCur->pNext = pMap->bVec ? 0 : (bReverse ? pMap->pTail : pMap->pHead);
}
PH7_PRIVATE int PH7_HashmapCursorNext(ph7_hashmap_cursor *pCur,ph7_hashmap_elem *pElem)
{
	ph7_hashmap *pMap = pCur->pMap;
	ph7_hashmap_node *pNode;
	if( pCur->bVec ){
		sxu32 iPos;
		if( pMap->bVec ){
			if( pCur->nPos >= pMap->nEntry ){
				return 0;
			}
			iPos = pCur->bReverse ? pMap->nEntry - 1 - pCur->nPos : pCur->nPos;
			pCur->nPos++;
			pElem->pNode = 0;
			pElem->nSlot = pMap->aVec[iPos];
			pElem->iKey = (sxi64)iPos;
			return 1;
		}
		/* turned into nodes since the last step: on from the same position */
		pCur->bVec = 0;
		if( pCur->nPos >= pMap->nEntry ){
			pCur->pNext = 0;
		}else{
			pCur->pNext = HashmapNodeAtPos(&(*pMap),
				pCur->bReverse ? pMap->nEntry - 1 - pCur->nPos : pCur->nPos);
		}
	}
	pNode = pCur->pNext;
	if( pNode == 0 ){
		return 0;
	}
	pCur->pNext = pCur->bReverse ? pNode->pNext : pNode->pPrev; /* (the links run backwards) */
	pCur->nPos++;
	pElem->pNode = pNode;
	pElem->nSlot = pNode->nValIdx;
	pElem->iKey = pNode->iType == HASHMAP_INT_NODE ? pNode->xKey.iKey : 0;
	return 1;
}
PH7_PRIVATE ph7_value * PH7_HashmapElemValue(ph7_hashmap *pMap,ph7_hashmap_elem *pElem)
{
	return (ph7_value *)PH7_MemObjAt(&pMap->pVm->aMemObj,pElem->nSlot);
}
PH7_PRIVATE void PH7_HashmapElemKey(ph7_hashmap_elem *pElem,ph7_value *pKey)
{
	PH7_HashmapStepKey(pElem->pNode,pElem->iKey,pKey);
}
/* Is the element's slot held by its array and nothing else (the cycle collector's question)? */
PH7_PRIVATE int PH7_HashmapElemOwned(ph7_hashmap *pMap,ph7_hashmap_elem *pElem)
{
	if( pElem->pNode ){
		return -1; /* the node form: the caller asks the table about the node */
	}
	return PH7_VmSlotVecSole(pMap->pVm,pElem->nSlot);
}
/* PH7_HashmapCopyElem for an element of either form. */
PH7_PRIVATE sxi32 PH7_HashmapCopyElemOf(ph7_hashmap *pDest,ph7_value *pKey,ph7_hashmap *pSrc,ph7_hashmap_elem *pElem)
{
	if( pElem->pNode ){
		return PH7_HashmapCopyElem(&(*pDest),pKey,pElem->pNode);
	}
	if( PH7_MemObjAt(&pSrc->pVm->aMemObj,pElem->nSlot) == 0 ){
		return SXRET_OK;
	}
	return HashmapCopySlot(&(*pDest),pKey,pElem->nSlot,HashmapVecSlotIsRef(&(*pSrc),pElem->nSlot));
}
/* HashmapInsertNode for an element of either form. */
PH7_PRIVATE sxi32 PH7_HashmapInsertElem(ph7_hashmap *pDest,ph7_hashmap *pSrc,ph7_hashmap_elem *pElem,int bPreserve)
{
	ph7_value *pObj;
	if( pElem->pNode ){
		return HashmapInsertNode(&(*pDest),pElem->pNode,bPreserve);
	}
	pObj = (ph7_value *)PH7_MemObjAt(&pSrc->pVm->aMemObj,pElem->nSlot);
	if( pObj == 0 ){
		return SXERR_EMPTY;
	}
	if( HashmapVecSlotIsRef(&(*pSrc),pElem->nSlot) ){
		ph7_value sKey;
		sxi32 rc;
		if( !bPreserve ){
			return HashmapInsertByRef(&(*pDest),0 /* auto index */,pElem->nSlot);
		}
		PH7_MemObjInitFromInt(pDest->pVm,&sKey,pElem->iKey);
		rc = HashmapInsertByRef(&(*pDest),&sKey,pElem->nSlot);
		PH7_MemObjRelease(&sKey);
		return rc;
	}
	if( !bPreserve ){
		return HashmapInsert(&(*pDest),0,pObj);
	}
	return HashmapKeepIntKey(&(*pDest),pElem->iKey,pObj,0,FALSE);
}
/*
 * array_pop(): the last element goes, its value handed to pCtx's result first.
 * php GIVES THE INDEX BACK: when the popped element carries the highest
 * auto-assigned int key, nNextFreeElement steps down with it, so the next `$a[] =`
 * reuses the slot just vacated. Without it a push/pop stack -- `$stack[] = $n` on
 * the way in, `array_pop($stack)` on the way out -- grows a hole on every cycle:
 * after one pop, `$stack[count($stack)-1]` reads a key that is not there any more
 * (nikic/php-parser's ParentConnectingVisitor is exactly that stack, and every
 * traversal warned). Only the top index is given back, and only when it IS the
 * top: `unset($a[2])` leaves the counter alone in php too. A vector stays one --
 * without its last element its keys are still 0..n-1 -- and its pointer, on key 0,
 * is where php's rewind puts it.
 */
PH7_PRIVATE void PH7_HashmapPopLast(ph7_context *pCtx,ph7_hashmap *pMap)
{
	ph7_hashmap_node *pLast;
	ph7_value *pObj;
	if( pMap->nEntry < 1 ){
		ph7_result_null(pCtx);
		return;
	}
	if( pMap->bVec ){
		sxu32 nSlot = pMap->aVec[pMap->nEntry - 1];
		pObj = (ph7_value *)PH7_MemObjAt(&pMap->pVm->aMemObj,nSlot);
		if( pObj ){
			ph7_result_value(pCtx,pObj);
		}else{
			ph7_result_null(pCtx);
		}
		if( (sxi64)pMap->nEntry - 1 == pMap->iNextIdx - 1 ){
			pMap->iNextIdx--;
		}
		/* the element leaves the array before its value goes (PH7_HashmapUnlinkNode) */
		pMap->nEntry--;
		PH7_VmSlotVecRelease(pMap->pVm,nSlot);
		return;
	}
	pLast = pMap->pTail;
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
	pMap->pCurNode = PH7_HashmapFirst(pMap);
}
/*
 * Insert a given key and it's associated value (foreign index) in the given
 * hashmap.
 * This is insertion by reference so be careful to mark the node
 * with the HASHMAP_NODE_FOREIGN_OBJ flag being set.
 * The insertion by reference is triggered when the following
 * expression is encountered.
 * $var = 10;
 *  $a = array(&var);
 * OR
 *  $a[] =& $var;
 * That is,$var is a foreign ph7_value and the $a array have no control
 * over it's contents.
 * Note that the node that hold the foreign ph7_value is automatically
 * removed when the foreign ph7_value is unset.
 * Example:
 *  $var = 10;
 *  $a[] =& $var;
 *  echo count($a).PHP_EOL; //1
 *  //Unset the foreign ph7_value now
 *  unset($var);
 *  echo count($a); //0
 * Note that this is a PH7 eXtension.
 * Refer to the official documentation for more information.
 * If a node with the given key already exists in the database
 * then this function overwrite the old value.
 */
PH7_PRIVATE sxi32 PH7_HashmapInsertByRef(
	ph7_hashmap *pMap, /* Target hashmap */
	ph7_value *pKey,   /* Lookup key */
	sxu32 nRefIdx      /* Foreign ph7_value index */
	)
{
	sxi32 rc;
	if( nRefIdx == pMap->pVm->nGlobalIdx ){
		/* php's non-catchable fatal: $a[] =& $GLOBALS is forbidden (8.1) */
		PH7_VmThrowError(pMap->pVm,0,PH7_CTX_ERR,"Cannot acquire reference to $GLOBALS");
		PH7_VmFatalHalt(pMap->pVm);
		return PH7_ABORT;
	}
	rc = HashmapInsertByRef(&(*pMap),&(*pKey),nRefIdx);
	return rc;
}
/*
 * Register a foreach step as an active iterator of the given hashmap.
 * Each foreach owns a PRIVATE cursor (pStep->pCursor) — php semantics:
 * nested loops over the same array never disturb each other. The map keeps
 * the list of active steps so PH7_HashmapUnlinkNode can advance any cursor
 * parked on a node being deleted (live-map iteration: by-ref foreach,
 * $GLOBALS, OOM snapshot fallbacks).
 */
PH7_PRIVATE void PH7_HashmapRegisterForeachStep(ph7_hashmap *pMap,ph7_foreach_step *pStep)
{
	if( pMap->bVec && (pStep->iFlags & PH7_4EACH_STEP_BYPOS) ){
		/* walks a list by position: the map stays a vector */
		pStep->pCursor = 0;
		pStep->nVecPos = 0;
	}else{
		pStep->pCursor = PH7_HashmapFirst(pMap);
	}
	pStep->pNextActive = pMap->pActiveSteps;
	pMap->pActiveSteps = pStep;
}
/*
 * The element a foreach step stands on, and the step moved past it: its value slot,
 * its node -- 0 while the map is a vector, where *piKey is its key -- or 0 at the end.
 */
PH7_PRIVATE int PH7_HashmapStepNext(ph7_foreach_step *pStep,sxu32 *pnSlot,ph7_hashmap_node **ppNode,sxi64 *piKey)
{
	ph7_hashmap *pMap = pStep->xIter.pMap;
	ph7_hashmap_node *pNode;
	if( pMap->bVec ){
		if( pStep->nVecPos >= pMap->nEntry ){
			return 0;
		}
		*piKey = (sxi64)pStep->nVecPos;
		*pnSlot = pMap->aVec[pStep->nVecPos++];
		*ppNode = 0;
		return 1;
	}
	pNode = pStep->pCursor;
	if( pNode == 0 ){
		return 0;
	}
	pStep->pCursor = pNode->pPrev; /* Reverse link */
	*pnSlot = pNode->nValIdx;
	*ppNode = pNode;
	return 1;
}
/* ...and the key of what it answered. */
PH7_PRIVATE void PH7_HashmapStepKey(ph7_hashmap_node *pNode,sxi64 iKey,ph7_value *pKey)
{
	if( pNode ){
		PH7_HashmapExtractNodeKey(pNode,pKey);
		return;
	}
	if( SyBlobLength(&pKey->sBlob) > 0 ){
		SyBlobRelease(&pKey->sBlob);
	}
	pKey->x.iVal = iKey;
	MemObjSetType(pKey,MEMOBJ_INT);
}
/*
 * Unregister a foreach step from the map's active-iterator list. Must run
 * before the step is freed AND before the step's map reference is dropped —
 * a step left on the list after its pool slot is recycled is a use-after-free
 * on the next unlink fixup (the SyHash-layout incident class).
 */
PH7_PRIVATE void PH7_HashmapUnregisterForeachStep(ph7_hashmap *pMap,ph7_foreach_step *pStep)
{
	ph7_foreach_step **ppLink = &pMap->pActiveSteps;
	while( *ppLink ){
		if( *ppLink == pStep ){
			*ppLink = pStep->pNextActive;
			pStep->pNextActive = 0;
			return;
		}
		ppLink = &(*ppLink)->pNextActive;
	}
}
/*
 * Return a pointer to the node currently pointed by the node cursor.
 * If the cursor reaches the end of the list,then this function
 * return NULL.
 * Note that the node cursor is automatically advanced by this function.
 */
PH7_PRIVATE ph7_hashmap_node * PH7_HashmapGetNextEntry(ph7_hashmap *pMap)
{
	ph7_hashmap_node *pCur = PH7_HashmapCur(pMap);
	if( pCur == 0 ){
		/* End of the list,return null */
		return 0;
	}
	/* Advance the node cursor */
	pMap->pCurNode = pCur->pPrev; /* Reverse link */
	return pCur;
}
/*
 * Extract a node value.
 */
PH7_PRIVATE void PH7_HashmapExtractNodeValue(ph7_hashmap_node *pNode,ph7_value *pValue,int bStore)
{
	ph7_value *pEntry = HashmapExtractNodeValue(pNode);
	if( pEntry ){
		if( bStore ){
			PH7_MemObjStore(pEntry,pValue);
		}else{
			PH7_MemObjLoad(pEntry,pValue);
		}
	}else{
		PH7_MemObjRelease(pValue);
	}
}
/* ...and the value at a slot PH7_HashmapLookupSlot() answered. */
PH7_PRIVATE void PH7_HashmapExtractSlotValue(ph7_hashmap *pMap,sxu32 nSlot,ph7_value *pValue,int bStore)
{
	ph7_value *pEntry = (ph7_value *)PH7_MemObjAt(&pMap->pVm->aMemObj,nSlot);
	if( pEntry ){
		if( bStore ){
			PH7_MemObjStore(pEntry,pValue);
		}else{
			PH7_MemObjLoad(pEntry,pValue);
		}
	}else{
		PH7_MemObjRelease(pValue);
	}
}
/*
 * Extract a node key.
 */
PH7_PRIVATE void PH7_HashmapExtractNodeKey(ph7_hashmap_node *pNode,ph7_value *pKey)
{
	/* Fill with the current key */
	if( pNode->iType == HASHMAP_INT_NODE ){
		if( SyBlobLength(&pKey->sBlob) > 0 ){
			SyBlobRelease(&pKey->sBlob);
		}
		pKey->x.iVal = pNode->xKey.iKey;
		MemObjSetType(pKey,MEMOBJ_INT);
	}else{
		SyBlobReset(&pKey->sBlob);
		SyBlobAppend(&pKey->sBlob,SyBlobData(&pNode->xKey.sKey),SyBlobLength(&pNode->xKey.sKey));
		MemObjSetType(pKey,MEMOBJ_STRING);
	}
}
#ifndef PH7_DISABLE_DISK_IO
/*
 * Store the address of nodes value in the given container.
 * Refer to the [vfprintf(),vprintf(),vsprintf()] implementations
 * defined in 'builtin.c' for more information.
 */
PH7_PRIVATE int PH7_HashmapValuesToSet(ph7_hashmap *pMap,SySet *pOut)
{
	ph7_hashmap_node *pEntry = PH7_HashmapFirst(pMap);
	ph7_value *pValue;
	sxu32 n;
	/* Initialize the container */
	SySetInit(pOut,&pMap->pVm->sAllocator,sizeof(ph7_value *));
	for(n = 0 ; n < pMap->nEntry ; n++ ){
		/* Extract node value */
		pValue = HashmapExtractNodeValue(pEntry);
		if( pValue ){
			SySetPut(pOut,(const void *)&pValue);
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
	}
	/* Total inserted entries */
	return (int)SySetUsed(pOut);
}
#endif /* PH7_DISABLE_BUILTIN_FUNC || PH7_DISABLE_DISK_IO */
/*
 * Table of hashmap functions.
 */
static const ph7_builtin_func aHashmapFunc[] = {
	{"iterator_to_array",  ph7_iterator_to_array },
	{"iterator_count",     ph7_iterator_count },
	{"iterator_apply",     ph7_iterator_apply },
	{"count",             ph7_hashmap_count },
	{"sizeof",            ph7_hashmap_count },
	{"array_key_exists",  ph7_hashmap_key_exists },
	{"key_exists",        ph7_hashmap_key_exists },
	{"array_pop",         ph7_hashmap_pop     },
	{"array_push",        ph7_hashmap_push    },
	{"array_shift",       ph7_hashmap_shift   },
	{"array_unshift",     ph7_hashmap_unshift },
	{"array_product",     ph7_hashmap_product },
	{"array_sum",         ph7_hashmap_sum     },
	{"max",               ph7_hashmap_max     },
	{"min",               ph7_hashmap_min     },
	{"array_keys",        ph7_hashmap_keys    },
	{"array_values",      ph7_hashmap_values  },
	{"array_merge",       ph7_hashmap_merge   },
	{"array_merge_recursive", ph7_hashmap_merge_recursive },
	{"array_slice",       ph7_hashmap_slice   },
	{"array_splice",      ph7_hashmap_splice  },
	{"array_search",      ph7_hashmap_search  },
	{"array_diff",        ph7_hashmap_diff    },
	{"array_udiff",       ph7_hashmap_udiff   },
	{"array_udiff_assoc", ph7_hashmap_udiff_assoc },
	{"array_udiff_uassoc",ph7_hashmap_udiff_uassoc },
	{"array_diff_assoc",  ph7_hashmap_diff_assoc },
	{"array_diff_uassoc", ph7_hashmap_diff_uassoc },
	{"array_diff_key",    ph7_hashmap_diff_key },
	{"array_diff_ukey",   ph7_hashmap_diff_ukey },
	{"array_intersect",   ph7_hashmap_intersect},
	{"array_intersect_assoc", ph7_hashmap_intersect_assoc},
	{"array_intersect_uassoc", ph7_hashmap_intersect_uassoc},
	{"array_uintersect",  ph7_hashmap_uintersect},
	{"array_uintersect_assoc", ph7_hashmap_uintersect_assoc},
	{"array_uintersect_uassoc", ph7_hashmap_uintersect_uassoc},
	{"array_intersect_key",   ph7_hashmap_intersect_key},
	{"array_multisort",   ph7_hashmap_multisort },
	{"array_intersect_ukey",  ph7_hashmap_intersect_ukey},
	{"array_fill",        ph7_hashmap_fill    },
	{"array_fill_keys",   ph7_hashmap_fill_keys},
	{"array_combine",     ph7_hashmap_combine },
	{"array_reverse",     ph7_hashmap_reverse },
	{"array_unique",      ph7_hashmap_unique  },
	{"array_flip",        ph7_hashmap_flip    },
	{"array_rand",        ph7_hashmap_rand    },
	{"array_chunk",       ph7_hashmap_chunk   },
	{"array_pad",         ph7_hashmap_pad     },
	{"array_replace",     ph7_hashmap_replace },
	{"array_replace_recursive", ph7_hashmap_replace_recursive },
	{"array_filter",      ph7_hashmap_filter  },
	{"array_map",         ph7_hashmap_map     },
	{"array_column",      ph7_hashmap_column  },
	{"array_is_list",     ph7_hashmap_is_list },
	{"array_first",       ph7_hashmap_first   },
	{"array_last",        ph7_hashmap_last    },
	{"array_key_first",   ph7_hashmap_key_first },
	{"array_key_last",    ph7_hashmap_key_last  },
	{"array_find",        ph7_hashmap_find    },
	{"array_find_key",    ph7_hashmap_find_key},
	{"array_any",         ph7_hashmap_any     },
	{"array_all",         ph7_hashmap_all     },
	{"array_reduce",      ph7_hashmap_reduce  },
	{"array_walk",        ph7_hashmap_walk    },
	{"array_walk_recursive", ph7_hashmap_walk_recursive },
	{"in_array",          ph7_hashmap_in_array},
	{"sort",              ph7_hashmap_sort    },
	{"asort",             ph7_hashmap_asort   },
	{"natsort",           ph7_hashmap_natsort },
	{"natcasesort",       ph7_hashmap_natsort },
	{"arsort",            ph7_hashmap_arsort  },
	{"ksort",             ph7_hashmap_ksort   },
	{"krsort",            ph7_hashmap_krsort  },
	{"rsort",             ph7_hashmap_rsort   },
	{"usort",             ph7_hashmap_usort   },
	{"uasort",            ph7_hashmap_uasort  },
	{"uksort",            ph7_hashmap_uksort  },
	{"shuffle",           ph7_hashmap_shuffle },
	{"range",             ph7_hashmap_range   },
	{"current",           ph7_hashmap_current },
	{"pos",               ph7_hashmap_current },
	{"next",              ph7_hashmap_next    },
	{"prev",              ph7_hashmap_prev    },
	{"end",               ph7_hashmap_end     },
	{"reset",             ph7_hashmap_reset   },
	{"key",               ph7_hashmap_simple_key }
};
/*
 * Register the built-in hashmap functions defined above.
 */
PH7_PRIVATE void PH7_RegisterHashmapFunctions(ph7_vm *pVm)
{
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aHashmapFunc) ; n++ ){
		ph7_create_function(&(*pVm),aHashmapFunc[n].zName,aHashmapFunc[n].xFunc,0);
	}
}
/*
 * Dump a hashmap instance and it's entries and the store the dump in
 * the BLOB given as the first argument.
 * This function is typically invoked when the user issue a call to
 * [var_dump(),var_export(),print_r(),...]
 * This function SXRET_OK on success. Any other return value including
 * SXERR_LIMIT(infinite recursion) indicates failure.
 */
/*
 * Dump the entries of a hashmap [i.e: the key/value lines between the opening
 * '{' and the closing '}'] in the var_dump/print_r style. Factored out of
 * PH7_HashmapDump so the var_dump object renderer can reuse it for a
 * __debugInfo() array body (which carries an object header, not "array(N)").
 * Returns SXERR_LIMIT if a nested value hit the depth cap.
 *
 * bProp says the entries are an object's PROPERTIES: php then reads each key
 * through zend_unmangle_property_name, so "\0C\0p" prints as `["p":"C":private]`
 * and "\0*\0p" as `["p":protected]`. That is how a get_debug_info handler (and a
 * userland __debugInfo()) labels a non-public slot, and it is the ONLY place the
 * decode happens — `var_dump((array)$obj)` shows the mangled key raw.
 */
PH7_PRIVATE sxi32 PH7_HashmapDumpEntries(SyBlob *pOut,ph7_hashmap *pMap,int ShowType,int nTab,int nDepth,int bProp)
{
	ph7_hashmap_node *pEntry = PH7_HashmapFirst(pMap);
	ph7_value *pObj;
	sxu32 n = 0;
	int isRef;
	sxi32 rc = SXRET_OK;
	int i;
	for(;;){
		if( n >= pMap->nEntry ){
			break;
		}
		pObj = HashmapExtractNodeValue(pEntry);
		/* '&' marks an element ANY other holder refers to: a foreign node (array(&$x))
		 * or, the case PH7 missed, an element someone took a reference to ($r = &$a[1]). */
		isRef = PH7_HashmapNodeIsRef(pEntry);
		if( ShowType ){
			/* var_dump entry: `[key]=>` on its own line at nTab+2, the value
			 * on the next line at the same indent (php). */
			for( i = 0 ; i < nTab + 2 ; i++ ){
				SyBlobAppend(&(*pOut)," ",sizeof(char));
			}
			if( pEntry->iType == HASHMAP_INT_NODE){
				SyBlobFormat(&(*pOut),"[%qd]=>",pEntry->xKey.iKey);
			}else{
				SyString sCls,sNm;
				if( bProp && PH7_UnmangleAttrName((const char *)SyBlobData(&pEntry->xKey.sKey),
					SyBlobLength(&pEntry->xKey.sKey),&sCls,&sNm) ){
					SyBlobFormat(&(*pOut),"[\"%z\"",&sNm);
					if( sCls.nByte > 0 ){
						if( sCls.zString[0] == '*' ){
							SyBlobAppend(&(*pOut),":protected",sizeof(":protected")-1);
						}else{
							SyBlobFormat(&(*pOut),":\"%z\":private",&sCls);
						}
					}
					SyBlobAppend(&(*pOut),"]=>",sizeof("]=>")-1);
				}else{
					SyBlobFormat(&(*pOut),"[\"%.*s\"]=>",
						SyBlobLength(&pEntry->xKey.sKey),SyBlobData(&pEntry->xKey.sKey));
				}
			}
			SyBlobAppend(&(*pOut),"\n",sizeof(char));
			if( pObj ){
				rc = PH7_MemObjDump(&(*pOut),pObj,TRUE,nTab+2,nDepth,isRef);
				if( rc == SXERR_LIMIT ){
					break;
				}
			}
		}else{
			/* print_r entry: `[key] => value` at nTab+4; a container value
			 * renders its block inline (its parens at nTab+8) followed by
			 * php's extra blank line. References carry no marker. */
			for( i = 0 ; i < nTab + 4 ; i++ ){
				SyBlobAppend(&(*pOut)," ",sizeof(char));
			}
			if( pEntry->iType == HASHMAP_INT_NODE){
				SyBlobFormat(&(*pOut),"[%qd] => ",pEntry->xKey.iKey);
			}else{
				SyString sCls,sNm;
				if( bProp && PH7_UnmangleAttrName((const char *)SyBlobData(&pEntry->xKey.sKey),
					SyBlobLength(&pEntry->xKey.sKey),&sCls,&sNm) ){
					SyBlobFormat(&(*pOut),"[%z",&sNm);
					if( sCls.nByte > 0 ){
						if( sCls.zString[0] == '*' ){
							SyBlobAppend(&(*pOut),":protected",sizeof(":protected")-1);
						}else{
							SyBlobFormat(&(*pOut),":%z:private",&sCls);
						}
					}
					SyBlobAppend(&(*pOut),"] => ",sizeof("] => ")-1);
				}else{
					SyBlobFormat(&(*pOut),"[%.*s] => ",
						SyBlobLength(&pEntry->xKey.sKey),SyBlobData(&pEntry->xKey.sKey));
				}
			}
			if( pObj && (pObj->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ))
			 && (pObj->iFlags & MEMOBJ_NULL) == 0 ){
				rc = PH7_MemObjDump(&(*pOut),pObj,FALSE,nTab+8,nDepth,0);
				SyBlobAppend(&(*pOut),"\n",sizeof(char));
				if( rc == SXERR_LIMIT ){
					break;
				}
			}else{
				if( pObj ){
					PH7_MemObjPrintRInline(&(*pOut),pObj);
				}
				SyBlobAppend(&(*pOut),"\n",sizeof(char));
			}
		}
		/* Point to the next entry */
		n++;
		pEntry = pEntry->pPrev; /* Reverse link */
	}
	return rc;
}
PH7_PRIVATE sxi32 PH7_HashmapDump(SyBlob *pOut,ph7_hashmap *pMap,int ShowType,int nTab,int nDepth)
{
	sxi32 rc;
	int i;
	if( nDepth > PH7_DUMP_MAX_DEPTH ){
		static const char zInfinite[] = "Nesting limit reached: Infinite recursion?";
		/* Nesting limit reached */
		SyBlobAppend(&(*pOut),zInfinite,sizeof(zInfinite)-1);
		return SXERR_LIMIT;
	}
	if( ShowType ){
		/* var_dump: `array(N) {\n … \n<nTab>}` — the caller adds the final
		 * newline (a nested array is itself an entry value line). A map that is
		 * its own descendant never reaches here: PH7_MemObjDump, the only caller,
		 * prints php's marker in place of the whole value. */
		SyBlobFormat(&(*pOut),"array(%u) {",pMap->nEntry);
		SyBlobAppend(&(*pOut),"\n",sizeof(char));
		pMap->iFlags |= HASHMAP_DUMPING;
		rc = PH7_HashmapDumpEntries(&(*pOut),pMap,TRUE,nTab,nDepth,0);
		pMap->iFlags &= ~HASHMAP_DUMPING;
		for( i = 0 ; i < nTab ; i++ ){
			SyBlobAppend(&(*pOut)," ",sizeof(char));
		}
		SyBlobAppend(&(*pOut),"}",sizeof(char));
		return rc;
	}
	/* print_r: `Array\n<nTab>(\n … <nTab>)\n` */
	SyBlobAppend(&(*pOut),"Array\n",sizeof("Array\n")-1);
	if( pMap->iFlags & HASHMAP_DUMPING ){
		/* php prints the header, then the marker in place of the body, and the
		 * entry line the caller is writing supplies the newline after it. */
		SyBlobAppend(&(*pOut)," *RECURSION*",sizeof(" *RECURSION*")-1);
		return SXRET_OK;
	}
	for( i = 0 ; i < nTab ; i++ ){
		SyBlobAppend(&(*pOut)," ",sizeof(char));
	}
	SyBlobAppend(&(*pOut),"(\n",sizeof("(\n")-1);
	pMap->iFlags |= HASHMAP_DUMPING;
	rc = PH7_HashmapDumpEntries(&(*pOut),pMap,FALSE,nTab,nDepth,0);
	pMap->iFlags &= ~HASHMAP_DUMPING;
	for( i = 0 ; i < nTab ; i++ ){
		SyBlobAppend(&(*pOut)," ",sizeof(char));
	}
	SyBlobAppend(&(*pOut),")\n",sizeof(")\n")-1);
	return rc;
}
/*
 * Iterate throw hashmap entries and invoke the given callback [i.e: xWalk()] for each
 * retrieved entry.
 * Note that argument are passed to the callback by copy. That is,any modification to
 * the entry value in the callback body will not alter the real value.
 * If the callback wishes to abort processing [i.e: it's invocation] it must return
 * a value different from PH7_OK.
 * Refer to [ph7_array_walk()] for more information.
 */
PH7_PRIVATE sxi32 PH7_HashmapWalk(
	ph7_hashmap *pMap, /* Target hashmap */
	int (*xWalk)(ph7_value *,ph7_value *,void *), /* Walker callback */
	void *pUserData /* Last argument to xWalk() */
	)
{
	ph7_hashmap_node *pEntry;
	ph7_value sKey,sValue;
	sxi32 rc;
	sxu32 n;
	/* Initialize walker parameter */
	rc = SXRET_OK;
	PH7_MemObjInit(pMap->pVm,&sKey);
	PH7_MemObjInit(pMap->pVm,&sValue);
	n = pMap->nEntry;
	pEntry = PH7_HashmapFirst(pMap);
	/* Start the iteration process */
	for(;;){
		if( n < 1 ){
			break;
		}
		/* Extract a copy of the key and a copy the current value */
		PH7_HashmapExtractNodeKey(pEntry,&sKey);
		PH7_HashmapExtractNodeValue(pEntry,&sValue,FALSE);
		/* Invoke the user callback */
		rc = xWalk(&sKey,&sValue,pUserData);
		/* Release the copy of the key and the value */
		PH7_MemObjRelease(&sKey);
		PH7_MemObjRelease(&sValue);
		if( rc != PH7_OK ){
			/* Callback request an operation abort */
			return SXERR_ABORT;
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
		n--;
	}
	/* All done */
	return SXRET_OK;
}

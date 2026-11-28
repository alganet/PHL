/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
/*
 * The cycle collector.
 *
 * PHL frees a value when the last reference to it goes, which is exact for
 * everything except a CYCLE: two objects that hold each other, an array holding
 * itself, a closure capturing the object that holds the closure. Nothing ever
 * drops those to zero, so a long-running program grew without bound where php
 * holds flat -- phpcs over one project spent ~4.9 MB per file and reached
 * 3976 MB against php's 50.
 *
 * The algorithm is php's, and Bacon & Rajan's before it: TRIAL DELETION. When a
 * container's refcount drops WITHOUT reaching zero it becomes a possible root and
 * is buffered -- that is the only event that can strand a cycle, which is what
 * lets this work with no root set at all (this engine has no registry of live
 * objects, so a mark-and-sweep was never available). A collection then runs over
 * the buffered subgraph only:
 *
 *   mark    -- subtract every reference that comes from INSIDE the subgraph;
 *   scan    -- whatever still has a count is held from outside, so put its
 *              references back and blacken everything under it;
 *   collect -- what counted zero is a cycle nothing outside holds.
 *
 * WHAT AN EDGE IS. A container's refcount is the number of ph7_value structs
 * pointing at it, and every value a container owns is a slot in the VM's aMemObj
 * set (a hashmap node's nValIdx, an object property's VmClassAttr::nIdx). One
 * owned slot is one edge. A slot can be SHARED, which is what a PHP reference is,
 * and subtracting an edge somebody else also holds would free a live value.
 * VmGcSlotOwned is the guard: it subtracts only what it can prove this container
 * holds alone and treats anything it cannot prove as an outside hold. That costs
 * a cycle it cannot collect; it never costs correctness.
 *
 * WHEN IT RUNS. Only from the VM's fetch-point safe check, between two
 * instructions, where the operand stack is consistent and no C builtin holds a
 * raw ph7_value* across it -- never from inside the refcount drop that buffered
 * the root, which is the middle of an opcode's C body.
 *
 * WHAT PROVES IT. Before anything is freed the collector re-derives the answer:
 * it subtracts the edges INSIDE the dead set and requires every member to fall to
 * exactly the one reference the collector itself is holding. A destructor that
 * resurrected something, or an edge this file cannot see, shows up as a member
 * that does not, and the whole round is abandoned with every count restored. A
 * round that collects nothing is a missed reclaim; a round that collects
 * something live is a crash, so the check is unconditional.
 */
#include "ph7int.h"

/* Buffered roots before the VM is asked to collect. php's own starting point is
 * 10001, and like php's it MOVES: a program with no cycles in it buffers a root on
 * every refcount drop that does not reach zero -- which is most of them -- and
 * would otherwise pay a full mark-and-scan over ten thousand live containers, over
 * and over, to find nothing. A run that reclaims little doubles the threshold; one
 * that reclaims a real share of what it looked at puts it back. */
#define VM_GC_THRESHOLD_MIN 10000
/*
 * ...and the ceiling, which is OURS and not php's million. A root buffer holds
 * at most one row per live container -- PH7_GcPossibleRoot dedupes on nGcRoot --
 * so a threshold above the number of collectable containers alive just means
 * "never collect", and the rows are not free: a VmGcRef is 16 bytes, and a SySet
 * doubles, so a million-root threshold is a THIRTY-TWO megabyte buffer. The gate's
 * phpcs step has ~110,000 live collectable containers at its peak, so most of that
 * million is buffer for roots that cannot exist -- and it costs: engine-reported
 * peak went from 153.18 to 184.93 MB under php's ceiling and to 156.93 under this
 * one (those two figures are exact and repeatable; the wall-clock win that came
 * with them is not, this box is shared and cannot be timed). A hundred thousand is ~2 MB
 * and still turns that run's 523 collections into about fifty, which is the ratio
 * the choice actually rests on.
 */
#define VM_GC_THRESHOLD_MAX 100000

/*
 * Is this slot held by nothing except the container that owns it?
 *
 * The reference table records the holders it can NAME -- frame variables and
 * array nodes -- plus a count of the ones it cannot (a static's storage, a
 * `use (&$x)` capture, a reference-bound property). A slot with NO record has
 * never been shared with anything, which is exactly the ordinary declared
 * property and the ordinary array element nobody aliased.
 *
 * pNode is the node the walk arrived through, or 0 for an object property (which
 * files no row of its own, so any node row at all means somebody else holds it).
 */
static int VmGcSlotOwned(ph7_vm *pVm,sxu32 nIdx,ph7_hashmap_node *pNode)
{
	if( nIdx == SXU32_HIGH ){
		return 0;
	}
	if( !PH7_VmSlotRegistered(&(*pVm),nIdx) ){
		return 1;
	}
	if( PH7_VmSlotPinCount(&(*pVm),nIdx) > 0 ){
		return 0; /* counted pin: the slot is BOUND to somebody else (`$o->p =& $x`) */
	}
	if( PH7_VmSlotEntryCount(&(*pVm),nIdx) > 0 ){
		return 0; /* a NAME holds it too */
	}
	if( pNode == 0 ){
		/* A property. Its slot is pinned VM_REF_IDX_KEEP from the moment the object
		 * is built -- that pin IS the property's own hold, which is why it is not
		 * disqualifying here and is for an element. Any node row on top of it is
		 * somebody else pointing at the same slot. */
		return PH7_VmSlotNodeCount(&(*pVm),nIdx) == 0;
	}
	if( PH7_VmSlotKeepPinned(&(*pVm),nIdx) ){
		return 0; /* an element pinned past its frame: a by-ref return, a capture */
	}
	return PH7_VmSlotSoleNodeIs(&(*pVm),nIdx,pNode);
}
/*
 * May the collector touch this container's refcount at all?
 *
 * $GLOBALS is never collected -- the engine holds it directly and its release
 * path refuses. Neither is a container with a walk in flight over it: a `foreach`
 * step or an array_walk holds a cursor into its table that no refcount names, so
 * freeing it under one leaves the walk on a dead node. Both are simply invisible
 * to the traversal: no decrement, no restore, nothing pushed. They act as outside
 * roots, which is what they are.
 */
static int VmGcCollectable(ph7_vm *pVm,void *pCont,int bMap)
{
	if( bMap ){
		ph7_hashmap *pMap = (ph7_hashmap *)pCont;
		return pMap != pVm->pGlobal && pMap->pActiveSteps == 0;
	}else{
		ph7_class_instance *pThis = (ph7_class_instance *)pCont;
		/* DESTROYED: the object is already mid-release and its table is being torn
		 * down under us. */
		return pThis->pActiveIters == 0
			&& (pThis->iFlags & CLASS_INSTANCE_DESTROYED) == 0;
	}
}
static sxu8 VmGcColor(void *pCont,int bMap)
{
	return bMap ? ((ph7_hashmap *)pCont)->iGcColor
	            : ((ph7_class_instance *)pCont)->iGcColor;
}
static void VmGcSetColor(void *pCont,int bMap,sxu8 iColor)
{
	if( bMap ){
		((ph7_hashmap *)pCont)->iGcColor = iColor;
	}else{
		((ph7_class_instance *)pCont)->iGcColor = iColor;
	}
}
static sxi32 VmGcRefCount(void *pCont,int bMap)
{
	return bMap ? ((ph7_hashmap *)pCont)->iRef : ((ph7_class_instance *)pCont)->iRef;
}
static void VmGcAddRef(void *pCont,int bMap,sxi32 iDelta)
{
	if( bMap ){
		((ph7_hashmap *)pCont)->iRef += iDelta;
	}else{
		((ph7_class_instance *)pCont)->iRef += iDelta;
	}
}
/* The container a value holds, or 0 when it holds none. */
static void * VmGcValueTarget(ph7_value *pVal,int *pbMap)
{
	if( pVal == 0 || pVal->x.pOther == 0 ){
		return 0;
	}
	if( pVal->iFlags & MEMOBJ_HASHMAP ){
		*pbMap = 1;
		return pVal->x.pOther;
	}
	if( pVal->iFlags & MEMOBJ_OBJ ){
		*pbMap = 0;
		return pVal->x.pOther;
	}
	return 0;
}
/*
 * Walk every container this one holds through a slot it owns outright.
 *
 * The instance side walks hAttr through SyHashFirstEntry/SyHashEntryNext rather
 * than the table's embedded loop cursor: that cursor belongs to whoever else may
 * be walking, and a collection has to leave every other walk where it found it.
 */
typedef struct VmGcCtx VmGcCtx;
struct VmGcCtx
{
	ph7_vm *pVm;
	SySet *pWork;  /* the worklist this phase is draining */
	SySet *pDead;  /* where the collect phase files what it found */
	SyHash *pClaim; /* WeakMap entry node -> VmGcClaim (see VmGcEntryVisit) */
	int iEph;       /* VM_GC_EPH_*: what a walk does with a WeakMap entry this phase */
};
#define VM_GC_EPH_CLAIM 0 /* mark: subtract an entry once, from the first walk over it */
#define VM_GC_EPH_PUSH  1 /* scan / collect: a white side hands its entries on */
#define VM_GC_EPH_SKIP  2 /* everything else: entries are settled from the claim table */
/* One WeakMap entry the mark phase subtracted, and the two sides that hold it. */
typedef struct VmGcClaim VmGcClaim;
struct VmGcClaim
{
	ph7_hashmap_node *pNode;  /* also the claim table's key bytes (SyHash keeps the pointer) */
	ph7_hashmap *pVals;       /* the map side: the value array the entry lives in */
	ph7_class_instance *pKey; /* the key side, or 0: no walk reached it, so it is held */
	sxi64 iId;                /* the entry's key in pVals */
	int bRestored;            /* the subtraction has been put back */
	int bValsDead, bKeyDead;  /* sides in the dead set: pinned, so still safe to read */
	ph7_value *pCut;          /* proof: the dead value's slot, uncounted and then cut */
};
typedef void (*ProcGcVisit)(VmGcCtx *pCtx,void *pChild,int bChildMap,ph7_value *pVal);

/*
 * A Closure object's captures: the by-value `use ($x)` values and the `$this` it
 * was made under. They live on the per-instantiation function copy its `$__fn`
 * names, not in the property table, so a closure stored on the object it closes
 * over -- `$this->cb = function () { ... }` inside a method -- was a cycle the
 * walk never saw, and everything the object held stayed alive with it.
 *
 * The copy's values are this object's edges only while this object is the copy's
 * one holder: a second Closure naming it (a clone, a bindTo) or an activation
 * running it is an outside hold on the same values, and the walk then reports
 * none of them. A by-reference capture holds a slot, not a value, and is never
 * one.
 */
static void VmGcWalkClosureEnv(VmGcCtx *pCtx,ph7_class_instance *pThis,ProcGcVisit xVisit)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_vm_func_closure_env *aEnv;
	ph7_vm_func *pFunc;
	ph7_value *pFn;
	SyString sAttr;
	sxu32 n;
	if( pVm->pClosureClass == 0 || pThis->pClass != pVm->pClosureClass ){
		return;
	}
	SyStringInitFromBuf(&sAttr,"__fn",4);
	pFn = PH7_ClassInstanceFetchAttr(pThis,&sAttr);
	if( pFn == 0 || (pFn->iFlags & MEMOBJ_STRING) == 0 ){
		return;
	}
	pFunc = PH7_VmRuntimeClosure(&(*pVm),(const char *)SyBlobData(&pFn->sBlob),SyBlobLength(&pFn->sBlob));
	if( pFunc == 0 || pFunc->nRef != 1 ){
		return;
	}
	aEnv = (ph7_vm_func_closure_env *)SySetBasePtr(&pFunc->aClosureEnv);
	for( n = 0 ; n < SySetUsed(&pFunc->aClosureEnv) ; ++n ){
		int bChildMap = 0;
		void *pChild;
		if( aEnv[n].nIdx != SXU32_HIGH ){
			continue;
		}
		pChild = VmGcValueTarget(&aEnv[n].sValue,&bChildMap);
		if( pChild && VmGcCollectable(&(*pVm),pChild,bChildMap) ){
			xVisit(pCtx,pChild,bChildMap,&aEnv[n].sValue);
		}
	}
}
/*
 * A WeakMap entry is an EPHEMERON (php's own rule): its value lives only while the
 * map AND the key both do. `$map[$o] = $o` is garbage once nothing else holds the key,
 * `$map[$o] = $map` once nothing else holds the map -- so the entry's one hold on its
 * value is an edge of BOTH sides, subtracted once, and put back only if both sides
 * survive. That is php's GC_FROM_WEAKMAP / GC_FROM_WEAKMAP_KEY pair, done here with a
 * claim table:
 *
 *   mark     the first walk over an entry (the key's, or the map's value array, which
 *            is HASHMAP_EPHEMERON) subtracts it and files a claim; the other side only
 *            adds its name to it;
 *   scan     a black side never puts an entry back by itself (VM_GC_EPH_SKIP), and a
 *            white side hands it on to be scanned; afterwards VmGcEntrySettle puts
 *            back every entry whose two sides both stayed black;
 *   the rest the dead set's own walks skip entries, and the claim table settles them
 *            once each: restored before the destructors, re-found by key afterwards
 *            (a destructor may have unlinked one), uncounted and cut only when the
 *            value is dead and so is one of its sides.
 *
 * Anything the table cannot account for is an outside hold: a missed reclaim, never a
 * wrong one.
 */
static void VmGcEntryVisit(VmGcCtx *pCtx,ph7_hashmap *pVals,ph7_hashmap_node *pNode,
	ph7_class_instance *pKey,ProcGcVisit xVisit)
{
	ph7_vm *pVm = pCtx->pVm;
	SyHashEntry *pEntry;
	VmGcClaim *pRec;
	ph7_value *pVal;
	int bChildMap = 0;
	void *pChild;
	if( pCtx->iEph == VM_GC_EPH_SKIP || pCtx->pClaim == 0 ){
		return;
	}
	pEntry = SyHashGet(pCtx->pClaim,(const void *)&pNode,sizeof(void *));
	if( pCtx->iEph == VM_GC_EPH_CLAIM ){
		if( pEntry ){
			pRec = (VmGcClaim *)pEntry->pUserData;
			if( pKey && pRec->pKey == 0 ){
				pRec->pKey = pKey;
			}
			return;
		}
		if( !VmGcSlotOwned(&(*pVm),pNode->nValIdx,pNode) ){
			return;
		}
	}else if( pEntry == 0 ){
		return;
	}
	pVal = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pNode->nValIdx);
	pChild = VmGcValueTarget(pVal,&bChildMap);
	if( pChild == 0 || !VmGcCollectable(&(*pVm),pChild,bChildMap) ){
		return;
	}
	if( pCtx->iEph == VM_GC_EPH_CLAIM ){
		pRec = (VmGcClaim *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(VmGcClaim));
		if( pRec == 0 ){
			return;
		}
		SyZero(pRec,sizeof(VmGcClaim));
		pRec->pNode = pNode;
		pRec->pVals = pVals;
		pRec->pKey = pKey;
		pRec->iId = pNode->xKey.iKey;
		if( SyHashInsert(pCtx->pClaim,(const void *)&pRec->pNode,sizeof(void *),pRec) != SXRET_OK ){
			SyMemBackendFree(&pVm->sAllocator,pRec);
			return;
		}
	}
	xVisit(pCtx,pChild,bChildMap,pVal);
}
/* The entries this object holds alive as a KEY, in every WeakMap that has one. A
 * clone shares its original's value array until either writes, and one shared node
 * is one entry, not two. */
static void VmGcWalkEphemerons(VmGcCtx *pCtx,ph7_class_instance *pKey,ProcGcVisit xVisit)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance **apMap = (ph7_class_instance **)SySetBasePtr(&pVm->aWeakMap);
	sxu32 n, k, nMap = SySetUsed(&pVm->aWeakMap);
	if( pCtx->iEph == VM_GC_EPH_SKIP ){
		return;
	}
	for( n = 0 ; n < nMap ; ++n ){
		ph7_hashmap *pVals = 0, *pSeen = 0;
		ph7_hashmap_node *pNode = PH7_WeakMapValueNode(&(*pVm),apMap[n],pKey,&pVals);
		if( pNode == 0 ){
			continue;
		}
		for( k = 0 ; k < n ; ++k ){
			if( PH7_WeakMapValueNode(&(*pVm),apMap[k],pKey,&pSeen) && pSeen == pVals ){
				break;
			}
		}
		if( k == n ){
			VmGcEntryVisit(pCtx,pVals,pNode,pKey,xVisit);
		}
	}
}
/* The value a claim's node holds, as a container (no PHP may have run since the mark). */
static void * VmGcClaimTarget(VmGcCtx *pCtx,VmGcClaim *pRec,int *pbMap)
{
	ph7_value *pVal = (ph7_value *)PH7_MemObjAt(&pCtx->pVm->aMemObj,pRec->pNode->nValIdx);
	return VmGcValueTarget(pVal,pbMap);
}
static void VmGcScanBlack(VmGcCtx *pCtx,void *pRoot,int bMap);
/* After the scan: put back every entry both of whose sides stayed black. Blackening
 * its value can blacken another entry's side, so run to a fixpoint. */
static void VmGcEntrySettle(VmGcCtx *pCtx)
{
	int bChanged;
	do{
		SyHashEntry *pEntry;
		bChanged = 0;
		for( pEntry = SyHashFirstEntry(pCtx->pClaim) ; pEntry ; pEntry = SyHashEntryNext(pEntry) ){
			VmGcClaim *pRec = (VmGcClaim *)pEntry->pUserData;
			int bChildMap = 0;
			void *pChild;
			if( pRec->bRestored || VmGcColor(pRec->pVals,1) == PH7_GC_WHITE
			 || (pRec->pKey && VmGcColor(pRec->pKey,0) == PH7_GC_WHITE) ){
				continue;
			}
			pRec->bRestored = 1;
			bChanged = 1;
			pChild = VmGcClaimTarget(pCtx,pRec,&bChildMap);
			if( pChild ){
				VmGcAddRef(pChild,bChildMap,1);
				if( VmGcColor(pChild,bChildMap) != PH7_GC_BLACK ){
					VmGcScanBlack(pCtx,pChild,bChildMap);
				}
			}
		}
	}while( bChanged );
}
/* Before the destructors: put back what is still subtracted, and note which sides are
 * in the dead set -- the only ones the proof may read once PHP has run. */
static void VmGcEntryRestore(VmGcCtx *pCtx)
{
	SyHashEntry *pEntry;
	for( pEntry = SyHashFirstEntry(pCtx->pClaim) ; pEntry ; pEntry = SyHashEntryNext(pEntry) ){
		VmGcClaim *pRec = (VmGcClaim *)pEntry->pUserData;
		pRec->bValsDead = VmGcColor(pRec->pVals,1) == PH7_GC_DEAD;
		pRec->bKeyDead = pRec->pKey && VmGcColor(pRec->pKey,0) == PH7_GC_DEAD;
		if( !pRec->bRestored ){
			int bChildMap = 0;
			void *pChild = VmGcClaimTarget(pCtx,pRec,&bChildMap);
			pRec->bRestored = 1;
			if( pChild ){
				VmGcAddRef(pChild,bChildMap,1);
			}
		}
	}
}
/* The proof's view of an entry: if its value is dead and so is one of its sides, the
 * slot holding it (found again from a side that cannot have been freed), else 0. */
static ph7_value * VmGcEntryDeadSlot(VmGcCtx *pCtx,VmGcClaim *pRec,void **ppChild,int *pbMap)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_hashmap_node *pNode = 0;
	ph7_value *pVal;
	if( pRec->bValsDead ){
		ph7_value sKey;
		PH7_MemObjInitFromInt(pVm,&sKey,pRec->iId);
		if( PH7_HashmapLookup(pRec->pVals,&sKey,&pNode) != SXRET_OK ){
			pNode = 0;
		}
		PH7_MemObjRelease(&sKey);
	}else if( pRec->bKeyDead ){
		ph7_class_instance **apMap = (ph7_class_instance **)SySetBasePtr(&pVm->aWeakMap);
		sxu32 n;
		for( n = 0 ; n < SySetUsed(&pVm->aWeakMap) ; ++n ){
			ph7_hashmap *pVals = 0;
			ph7_hashmap_node *pFound = PH7_WeakMapValueNode(&(*pVm),apMap[n],pRec->pKey,&pVals);
			if( pFound == pRec->pNode ){
				pNode = pFound;
				break;
			}
		}
	}
	if( pNode == 0 || pNode != pRec->pNode || !VmGcSlotOwned(&(*pVm),pNode->nValIdx,pNode) ){
		return 0;
	}
	pVal = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pNode->nValIdx);
	*ppChild = VmGcValueTarget(pVal,pbMap);
	if( *ppChild == 0 || VmGcColor(*ppChild,*pbMap) != PH7_GC_DEAD ){
		return 0;
	}
	return pVal;
}
static void VmGcClaimRelease(VmGcCtx *pCtx)
{
	SyHashEntry *pEntry;
	if( pCtx->pClaim == 0 ){
		return;
	}
	for( pEntry = SyHashFirstEntry(pCtx->pClaim) ; pEntry ; pEntry = SyHashEntryNext(pEntry) ){
		SyMemBackendFree(&pCtx->pVm->sAllocator,pEntry->pUserData);
	}
	SyHashRelease(pCtx->pClaim);
	pCtx->pClaim = 0;
}
static void VmGcWalkChildren(VmGcCtx *pCtx,void *pCont,int bMap,ProcGcVisit xVisit)
{
	ph7_vm *pVm = pCtx->pVm;
	int bChildMap = 0;
	void *pChild;
	if( bMap ){
		ph7_hashmap *pMap = (ph7_hashmap *)pCont;
		ph7_hashmap_cursor sCur;
		ph7_hashmap_elem sElem;
		sxu32 n = pMap->nEntry;
		/* insertion order, over either storage form: a list is walked by its slots */
		PH7_HashmapCursorInit(&sCur,pMap,0);
		while( n > 0 && PH7_HashmapCursorNext(&sCur,&sElem) ){
			int bOwned;
			if( (pMap->iFlags & HASHMAP_EPHEMERON) && sElem.pNode ){
				/* a WeakMap's value array: each element is an entry */
				VmGcEntryVisit(pCtx,pMap,sElem.pNode,0,xVisit);
				n--;
				continue;
			}
			bOwned = sElem.pNode ? VmGcSlotOwned(&(*pVm),sElem.nSlot,sElem.pNode)
				: PH7_HashmapElemOwned(pMap,&sElem);
			if( bOwned ){
				ph7_value *pVal = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,sElem.nSlot);
				pChild = VmGcValueTarget(pVal,&bChildMap);
				if( pChild && VmGcCollectable(&(*pVm),pChild,bChildMap) ){
					xVisit(pCtx,pChild,bChildMap,pVal);
				}
			}
			n--;
		}
	}else{
		ph7_class_instance *pThis = (ph7_class_instance *)pCont;
		SyHashEntry *pEntry = SyHashFirstEntry(&pThis->hAttr);
		while( pEntry ){
			VmClassAttr *pVmAttr = (VmClassAttr *)pEntry->pUserData;
			SyHashEntry *pNext = SyHashEntryNext(pEntry);
			/* pInst == 0 is a class STATIC or a class constant: one slot shared by
			 * every instance, so it appears in every instance's table and is not
			 * this object's edge at all. Counting it once per instance would
			 * subtract a reference per instance for a value held once. */
			if( pVmAttr && PH7_VmAttrInst(pVmAttr) == pThis && VmGcSlotOwned(&(*pVm),pVmAttr->nIdx,0) ){
				ph7_value *pVal = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pVmAttr->nIdx);
				pChild = VmGcValueTarget(pVal,&bChildMap);
				if( pChild && VmGcCollectable(&(*pVm),pChild,bChildMap) ){
					xVisit(pCtx,pChild,bChildMap,pVal);
				}
			}
			pEntry = pNext;
		}
		VmGcWalkClosureEnv(pCtx,pThis,xVisit);
		if( SySetUsed(&pVm->aWeakMap) > 0
		 && SyHashGet(&pVm->hWeakCell,(const void *)&pThis,sizeof(void *)) != 0 ){
			VmGcWalkEphemerons(pCtx,pThis,xVisit);
		}
		if( pThis->iFlags & (VM_INSTANCE_LAZY_GHOST|VM_INSTANCE_LAZY_PROXY) ){
			/* A lazy object's record: its initializer and a proxy's real instance
			 * are this object's own edges, held nowhere else on its behalf. */
			ph7_value *apLz[2];
			int nLz = PH7_ClassInstanceLazyEdges(&(*pVm),pThis,apLz);
			int i;
			for( i = 0 ; i < nLz ; ++i ){
				pChild = VmGcValueTarget(apLz[i],&bChildMap);
				if( pChild && VmGcCollectable(&(*pVm),pChild,bChildMap) ){
					xVisit(pCtx,pChild,bChildMap,apLz[i]);
				}
			}
		}
	}
}
/* ------------------------------------------------------------------- buffering */
/*
 * A container whose refcount just dropped WITHOUT reaching zero: the only event
 * that can strand a cycle, and so the only one worth remembering.
 */
PH7_PRIVATE void PH7_GcPossibleRoot(ph7_vm *pVm,void *pCont,int bMap)
{
	VmGcRef sRef;
	if( pVm->bGcEnabled == 0 || pVm->bGcRunning || pVm->bInReset ){
		return;
	}
	if( !VmGcCollectable(&(*pVm),pCont,bMap) ){
		return;
	}
	if( bMap ){
		ph7_hashmap *pMap = (ph7_hashmap *)pCont;
		if( pMap->nGcRoot != 0 ){
			return; /* already buffered */
		}
		pMap->iGcColor = PH7_GC_PURPLE;
		pMap->nGcRoot = SySetUsed(&pVm->aGcRoot) + 1;
	}else{
		ph7_class_instance *pThis = (ph7_class_instance *)pCont;
		if( pThis->nGcRoot != 0 ){
			return;
		}
		pThis->iGcColor = PH7_GC_PURPLE;
		pThis->nGcRoot = SySetUsed(&pVm->aGcRoot) + 1;
	}
	sRef.pPtr = pCont;
	sRef.bMap = (sxu8)bMap;
	if( SySetPut(&pVm->aGcRoot,(const void *)&sRef) != SXRET_OK ){
		/* No room to remember it: forget it rather than record it wrong */
		if( bMap ){
			((ph7_hashmap *)pCont)->nGcRoot = 0;
		}else{
			((ph7_class_instance *)pCont)->nGcRoot = 0;
		}
		return;
	}
	if( SySetUsed(&pVm->aGcRoot) >= pVm->nGcThreshold ){
		/* Ask the VM to collect at its next fetch point -- NOT here, which is the
		 * middle of somebody's refcount drop and so the middle of an opcode. */
		pVm->bGcWanted = 1;
	}
}
/*
 * A buffered container is dying. Its row has to stop naming it before the memory
 * goes back to the pool, or the next collection walks freed memory.
 */
PH7_PRIVATE void PH7_GcForget(ph7_vm *pVm,void *pCont,int bMap)
{
	sxu32 nRoot = bMap ? ((ph7_hashmap *)pCont)->nGcRoot
	                   : ((ph7_class_instance *)pCont)->nGcRoot;
	if( nRoot != 0 && nRoot <= SySetUsed(&pVm->aGcRoot) ){
		VmGcRef *aRoot = (VmGcRef *)SySetBasePtr(&pVm->aGcRoot);
		if( aRoot[nRoot-1].pPtr == pCont ){
			sxu32 nLast = SySetUsed(&pVm->aGcRoot);
			if( pVm->bGcRunning ){
				/* the collection walks the buffer by position: only blank it */
				aRoot[nRoot-1].pPtr = 0;
			}else{
				/* php takes a freed container OUT of its buffer. Blanking the row
				 * left it counted: `$o = new X; unset($o);` in a loop buffered a
				 * dead row per object, which ran empty collections, inflated the
				 * threshold and grew the buffer for good (65536 rows, 1 MiB, for a
				 * loop php buffers nothing for). The last row takes its place. */
				if( nRoot != nLast ){
					VmGcRef sMove = aRoot[nLast-1];
					aRoot[nRoot-1] = sMove;
					if( sMove.pPtr ){
						if( sMove.bMap ){
							((ph7_hashmap *)sMove.pPtr)->nGcRoot = nRoot;
						}else{
							((ph7_class_instance *)sMove.pPtr)->nGcRoot = nRoot;
						}
					}
				}
				(void)SySetPop(&pVm->aGcRoot);
			}
		}
	}
	if( bMap ){
		((ph7_hashmap *)pCont)->nGcRoot = 0;
	}else{
		((ph7_class_instance *)pCont)->nGcRoot = 0;
	}
}
/* --------------------------------------------------------------- the traversal */

/* The worklists are VM-owned, so a collection allocates nothing per run. */
static void VmGcPush(SySet *pWork,void *pCont,int bMap)
{
	VmGcRef sRef;
	sRef.pPtr = pCont;
	sRef.bMap = (sxu8)bMap;
	SySetPut(pWork,(const void *)&sRef);
}
static void VmGcMarkVisit(VmGcCtx *pCtx,void *pChild,int bChildMap,ph7_value *pVal)
{
	SXUNUSED(pVal);
	VmGcAddRef(pChild,bChildMap,-1);
	if( VmGcColor(pChild,bChildMap) != PH7_GC_GREY ){
		VmGcSetColor(pChild,bChildMap,PH7_GC_GREY);
		VmGcPush(pCtx->pWork,pChild,bChildMap);
	}
}
static void VmGcDrain(VmGcCtx *pCtx,ProcGcVisit xVisit)
{
	for(;;){
		VmGcRef *pTop = (VmGcRef *)SySetPop(pCtx->pWork);
		VmGcRef sCur;
		if( pTop == 0 ){
			break;
		}
		sCur = *pTop;
		VmGcWalkChildren(pCtx,sCur.pPtr,sCur.bMap,xVisit);
	}
}
static void VmGcMarkGrey(VmGcCtx *pCtx,void *pRoot,int bMap)
{
	if( VmGcColor(pRoot,bMap) == PH7_GC_GREY ){
		return;
	}
	VmGcSetColor(pRoot,bMap,PH7_GC_GREY);
	pCtx->pWork = &pCtx->pVm->aGcWork;
	SySetReset(pCtx->pWork);
	VmGcPush(pCtx->pWork,pRoot,bMap);
	VmGcDrain(pCtx,VmGcMarkVisit);
}
static void VmGcBlackVisit(VmGcCtx *pCtx,void *pChild,int bChildMap,ph7_value *pVal)
{
	SXUNUSED(pVal);
	VmGcAddRef(pChild,bChildMap,1);
	if( VmGcColor(pChild,bChildMap) != PH7_GC_BLACK ){
		VmGcSetColor(pChild,bChildMap,PH7_GC_BLACK);
		VmGcPush(pCtx->pWork,pChild,bChildMap);
	}
}
/* Runs on its OWN worklist: the scan below is mid-drain of the primary one. */
static void VmGcScanBlack(VmGcCtx *pCtx,void *pRoot,int bMap)
{
	VmGcCtx sSub;
	sSub.pVm = pCtx->pVm;
	sSub.pDead = pCtx->pDead;
	sSub.pWork = &pCtx->pVm->aGcAux;
	sSub.pClaim = pCtx->pClaim;
	sSub.iEph = VM_GC_EPH_SKIP; /* an entry comes back only through VmGcEntrySettle */
	SySetReset(sSub.pWork);
	VmGcSetColor(pRoot,bMap,PH7_GC_BLACK);
	VmGcPush(sSub.pWork,pRoot,bMap);
	VmGcDrain(&sSub,VmGcBlackVisit);
}
static void VmGcPushVisit(VmGcCtx *pCtx,void *pChild,int bChildMap,ph7_value *pVal)
{
	SXUNUSED(pVal);
	VmGcPush(pCtx->pWork,pChild,bChildMap);
}
static void VmGcScan(VmGcCtx *pCtx,void *pRoot,int bMap)
{
	pCtx->pWork = &pCtx->pVm->aGcWork;
	SySetReset(pCtx->pWork);
	VmGcPush(pCtx->pWork,pRoot,bMap);
	for(;;){
		VmGcRef *pTop = (VmGcRef *)SySetPop(pCtx->pWork);
		VmGcRef sCur;
		if( pTop == 0 ){
			break;
		}
		sCur = *pTop;
		if( VmGcColor(sCur.pPtr,sCur.bMap) != PH7_GC_GREY ){
			continue;
		}
		/* A count left over is an outside hold -- and so is a state the traversal
		 * cannot see through. A container that acquired a walk in flight between
		 * being buffered and being scanned is held by that cursor, which no
		 * refcount names, so it is put back exactly like one that still counts. */
		if( VmGcRefCount(sCur.pPtr,sCur.bMap) > 0
		 || !VmGcCollectable(pCtx->pVm,sCur.pPtr,sCur.bMap) ){
			VmGcScanBlack(pCtx,sCur.pPtr,sCur.bMap);
		}else{
			VmGcSetColor(sCur.pPtr,sCur.bMap,PH7_GC_WHITE);
			VmGcWalkChildren(pCtx,sCur.pPtr,sCur.bMap,VmGcPushVisit);
		}
	}
}
/* Everything still white is garbage: move it to the dead list, once. */
static void VmGcCollectWhite(VmGcCtx *pCtx,void *pRoot,int bMap)
{
	pCtx->pWork = &pCtx->pVm->aGcWork;
	SySetReset(pCtx->pWork);
	VmGcPush(pCtx->pWork,pRoot,bMap);
	for(;;){
		VmGcRef *pTop = (VmGcRef *)SySetPop(pCtx->pWork);
		VmGcRef sCur;
		if( pTop == 0 ){
			break;
		}
		sCur = *pTop;
		if( VmGcColor(sCur.pPtr,sCur.bMap) != PH7_GC_WHITE ){
			continue;
		}
		VmGcSetColor(sCur.pPtr,sCur.bMap,PH7_GC_DEAD);
		SySetPut(pCtx->pDead,(const void *)&sCur);
		VmGcWalkChildren(pCtx,sCur.pPtr,sCur.bMap,VmGcPushVisit);
	}
}
/* --------------------------------------------------------- proof, and the free */

static void VmGcUncountVisit(VmGcCtx *pCtx,void *pChild,int bChildMap,ph7_value *pVal)
{
	SXUNUSED(pCtx); SXUNUSED(pVal);
	if( VmGcColor(pChild,bChildMap) == PH7_GC_DEAD ){
		VmGcAddRef(pChild,bChildMap,-1);
	}
}
static void VmGcRecountVisit(VmGcCtx *pCtx,void *pChild,int bChildMap,ph7_value *pVal)
{
	SXUNUSED(pCtx); SXUNUSED(pVal);
	if( VmGcColor(pChild,bChildMap) == PH7_GC_DEAD ){
		VmGcAddRef(pChild,bChildMap,1);
	}
}
static void VmGcCutVisit(VmGcCtx *pCtx,void *pChild,int bChildMap,ph7_value *pVal)
{
	SXUNUSED(pCtx);
	if( VmGcColor(pChild,bChildMap) == PH7_GC_DEAD ){
		/* The child is pinned for the duration, so this drops the edge and nothing else */
		PH7_MemObjRelease(pVal);
	}
}
/*
 * Put back the edges the MARK phase subtracted and nothing has put back.
 *
 * Mark decremented every child of every grey node. Scan restored the children of
 * the ones that turned out BLACK; the ones that stayed white did not, so this
 * walks the dead set and restores ALL of their children -- the ones that are dead
 * too AND the live ones they point at. Restoring only the dead ones left a live
 * child short by one for each dead parent naming it, and the parent's ordinary
 * release then decremented it a SECOND time: a live value freed on a count that
 * was never real.
 *
 * From here on ordinary refcounting is exact for the dead set: a destructor may
 * add a reference, drop one, or rewire the graph, and the count follows.
 */
static void VmGcRestoreVisit(VmGcCtx *pCtx,void *pChild,int bChildMap,ph7_value *pVal)
{
	SXUNUSED(pCtx); SXUNUSED(pVal);
	VmGcAddRef(pChild,bChildMap,1);
}
static void VmGcRestoreDead(VmGcCtx *pCtx)
{
	VmGcRef *aDead = (VmGcRef *)SySetBasePtr(pCtx->pDead);
	sxu32 n, nDead = SySetUsed(pCtx->pDead);
	for( n = 0 ; n < nDead ; ++n ){
		VmGcWalkChildren(pCtx,aDead[n].pPtr,aDead[n].bMap,VmGcRestoreVisit);
	}
}
/*
 * Re-derive the answer before acting on it: subtract the edges INSIDE the dead
 * set and require every member to fall to exactly the one reference the collector
 * itself is holding. Anything else -- a destructor that took a new reference, an
 * edge this file cannot see -- and the round is abandoned with every count put
 * back. Missing a reclaim is a missed reclaim; freeing something live is a crash,
 * so the check is unconditional.
 *
 * It runs on the graph as it stands NOW, which is what makes it robust to a
 * destructor that rewired something: refcounting stayed exact through the
 * destructor, so subtracting the edges that exist now is the right subtraction.
 */
static int VmGcVerifyDead(VmGcCtx *pCtx)
{
	VmGcRef *aDead = (VmGcRef *)SySetBasePtr(pCtx->pDead);
	sxu32 n, nDead = SySetUsed(pCtx->pDead);
	int bOk = TRUE;
	SyHashEntry *pEntry;
	for( n = 0 ; n < nDead ; ++n ){
		VmGcWalkChildren(pCtx,aDead[n].pPtr,aDead[n].bMap,VmGcUncountVisit);
	}
	for( pEntry = SyHashFirstEntry(pCtx->pClaim) ; pEntry ; pEntry = SyHashEntryNext(pEntry) ){
		VmGcClaim *pRec = (VmGcClaim *)pEntry->pUserData;
		void *pChild = 0;
		int bChildMap = 0;
		pRec->pCut = VmGcEntryDeadSlot(pCtx,pRec,&pChild,&bChildMap);
		if( pRec->pCut ){
			VmGcAddRef(pChild,bChildMap,-1);
		}
	}
	for( n = 0 ; n < nDead ; ++n ){
		if( VmGcRefCount(aDead[n].pPtr,aDead[n].bMap) != 1 ){
			bOk = FALSE;
			break;
		}
	}
	for( n = 0 ; n < nDead ; ++n ){
		VmGcWalkChildren(pCtx,aDead[n].pPtr,aDead[n].bMap,VmGcRecountVisit);
	}
	for( pEntry = SyHashFirstEntry(pCtx->pClaim) ; pEntry ; pEntry = SyHashEntryNext(pEntry) ){
		VmGcClaim *pRec = (VmGcClaim *)pEntry->pUserData;
		if( pRec->pCut ){
			int bChildMap = 0;
			void *pChild = VmGcValueTarget(pRec->pCut,&bChildMap);
			VmGcAddRef(pChild,bChildMap,1);
		}
	}
	return bOk;
}
/* ---------------------------------------------------------------- the collection */

/*
 * What a round cost, against what it bought. Rewarding a productive run with the
 * low threshold keeps a cycle-heavy program collecting often; doubling after a
 * barren one is what stops a cycle-FREE program paying for the search.
 *
 * EVERY round has to come through here, and the BARREN ones most of all -- they
 * are the entire reason the rule exists. This used to be written inline at the
 * end of PH7_GcCollect, past the `nDead < 1` early return, so the one case it
 * was for was the one case that never reached it: a program with no reclaimable
 * cycles rescanned ten thousand live containers for nothing, over and over, with
 * the throttle pinned at its minimum for the life of the process. The ecosystem
 * gate's phpcs step ran the collector 523 times, collected NOTHING, and finished
 * with the threshold still at 10000 (143rd session). Those three counters are the
 * evidence -- they are facts about the program, not about the machine, which is
 * shared here and cannot be timed.
 */
static void VmGcAdjustThreshold(ph7_vm *pVm,sxu32 nCollected,sxu32 nRoots)
{
	if( nCollected * 4 < nRoots ){
		if( pVm->nGcThreshold < VM_GC_THRESHOLD_MAX ){
			pVm->nGcThreshold <<= 1;
		}
	}else{
		pVm->nGcThreshold = VM_GC_THRESHOLD_MIN;
	}
}
PH7_PRIVATE sxu32 PH7_GcCollect(ph7_vm *pVm)
{
	VmGcCtx sCtx;
	SyHash sClaim;
	VmGcRef *aRoot, *aDead;
	sxu32 n, nRoots, nDead, nCollected = 0;
	pVm->bGcWanted = 0;
	if( pVm->bGcRunning || pVm->bInReset ){
		return 0;
	}
	if( SySetUsed(&pVm->aGcRoot) < 1 ){
		return 0;
	}
	pVm->bGcRunning = 1;
	pVm->nGcRuns++;
	sCtx.pVm = pVm;
	sCtx.pWork = &pVm->aGcWork;
	sCtx.pDead = &pVm->aGcDead;
	SyHashInit(&sClaim,&pVm->sAllocator,0,0);
	sCtx.pClaim = &sClaim;
	sCtx.iEph = VM_GC_EPH_CLAIM;
	SySetReset(&pVm->aGcDead);

	/* (1) mark: subtract every reference internal to the buffered subgraph */
	nRoots = SySetUsed(&pVm->aGcRoot);
	for( n = 0 ; n < nRoots ; ++n ){
		aRoot = (VmGcRef *)SySetBasePtr(&pVm->aGcRoot);
		if( aRoot[n].pPtr == 0 || !VmGcCollectable(pVm,aRoot[n].pPtr,aRoot[n].bMap) ){
			continue;
		}
		VmGcMarkGrey(&sCtx,aRoot[n].pPtr,aRoot[n].bMap);
	}
	sCtx.iEph = VM_GC_EPH_PUSH;
	/* (2) scan: put back what is still reachable from outside */
	for( n = 0 ; n < nRoots ; ++n ){
		aRoot = (VmGcRef *)SySetBasePtr(&pVm->aGcRoot);
		if( aRoot[n].pPtr == 0 || !VmGcCollectable(pVm,aRoot[n].pPtr,aRoot[n].bMap) ){
			continue;
		}
		VmGcScan(&sCtx,aRoot[n].pPtr,aRoot[n].bMap);
	}
	VmGcEntrySettle(&sCtx);
	/* (3) gather what stayed white */
	for( n = 0 ; n < nRoots ; ++n ){
		aRoot = (VmGcRef *)SySetBasePtr(&pVm->aGcRoot);
		if( aRoot[n].pPtr == 0 || !VmGcCollectable(pVm,aRoot[n].pPtr,aRoot[n].bMap) ){
			continue;
		}
		VmGcCollectWhite(&sCtx,aRoot[n].pPtr,aRoot[n].bMap);
	}
	/* The buffer is spent either way; every surviving root is black again. */
	aRoot = (VmGcRef *)SySetBasePtr(&pVm->aGcRoot);
	for( n = 0 ; n < nRoots ; ++n ){
		if( aRoot[n].pPtr == 0 ){
			continue;
		}
		if( VmGcColor(aRoot[n].pPtr,aRoot[n].bMap) != PH7_GC_DEAD ){
			VmGcSetColor(aRoot[n].pPtr,aRoot[n].bMap,PH7_GC_BLACK);
		}
		if( aRoot[n].bMap ){
			((ph7_hashmap *)aRoot[n].pPtr)->nGcRoot = 0;
		}else{
			((ph7_class_instance *)aRoot[n].pPtr)->nGcRoot = 0;
		}
	}
	SySetReset(&pVm->aGcRoot);

	nDead = SySetUsed(&pVm->aGcDead);
	if( nDead < 1 ){
		/* Nothing was reclaimable. That is a full mark-and-scan spent, and the
		 * threshold has to answer for it -- see VmGcAdjustThreshold. */
		VmGcAdjustThreshold(pVm,0,nRoots);
		VmGcClaimRelease(&sCtx);
		pVm->bGcRunning = 0;
		return 0;
	}
	/* (4) hold everything dead while the destructors run: a destructor reads its
	 * own object's properties, and those are other members of the same dead set.
	 * Then put back what the MARK phase subtracted, so from here on the dead set
	 * carries its TRUE refcount plus that one hold -- which is what lets a
	 * destructor run arbitrary PHP over it and leave the numbers exact. */
	aDead = (VmGcRef *)SySetBasePtr(&pVm->aGcDead);
	for( n = 0 ; n < nDead ; ++n ){
		VmGcAddRef(aDead[n].pPtr,aDead[n].bMap,1);
	}
	sCtx.iEph = VM_GC_EPH_SKIP;
	VmGcRestoreDead(&sCtx);
	VmGcEntryRestore(&sCtx);
	for( n = 0 ; n < nDead ; ++n ){
		aDead = (VmGcRef *)SySetBasePtr(&pVm->aGcDead);
		if( aDead[n].bMap == 0 ){
			ph7_class_instance *pThis = (ph7_class_instance *)aDead[n].pPtr;
			if( (pThis->iFlags & CLASS_INSTANCE_DTOR_CALLED) == 0 ){
				PH7_ClassInstanceCallDestructor(pThis);
			}
		}
	}
	/* (5) prove it, then break the edges inside the dead set */
	if( VmGcVerifyDead(&sCtx) ){
		SyHashEntry *pEntry;
		aDead = (VmGcRef *)SySetBasePtr(&pVm->aGcDead);
		for( n = 0 ; n < nDead ; ++n ){
			VmGcWalkChildren(&sCtx,aDead[n].pPtr,aDead[n].bMap,VmGcCutVisit);
		}
		for( pEntry = SyHashFirstEntry(&sClaim) ; pEntry ; pEntry = SyHashEntryNext(pEntry) ){
			VmGcClaim *pRec = (VmGcClaim *)pEntry->pUserData;
			if( pRec->pCut ){
				PH7_MemObjRelease(pRec->pCut); /* the value is pinned: drops the edge only */
				pRec->pCut = 0;
			}
		}
		nCollected = nDead;
	}
	/* (6) give back the hold. With the edges cut every member falls to zero and
	 * dies through its ordinary release path -- native teardown, weak cells, the
	 * slot free list, all of it. When the proof failed nothing was cut, so this
	 * only puts the counts back where they were.
	 *
	 * bGcRunning stays UP across it. Freeing a member runs its holders' teardown,
	 * which runs PHP, which reaches a fetch point -- and a collection entered from
	 * there would reset the very list this loop is walking. */
	aDead = (VmGcRef *)SySetBasePtr(&pVm->aGcDead);
	for( n = 0 ; n < nDead ; ++n ){
		if( VmGcColor(aDead[n].pPtr,aDead[n].bMap) == PH7_GC_DEAD ){
			VmGcSetColor(aDead[n].pPtr,aDead[n].bMap,PH7_GC_BLACK);
		}
	}
	for( n = 0 ; n < nDead ; ++n ){
		aDead = (VmGcRef *)SySetBasePtr(&pVm->aGcDead);
		if( aDead[n].bMap ){
			PH7_HashmapUnref((ph7_hashmap *)aDead[n].pPtr);
		}else{
			PH7_ClassInstanceUnref((ph7_class_instance *)aDead[n].pPtr);
		}
	}
	SySetReset(&pVm->aGcDead);
	pVm->nGcCollected += nCollected;
	VmGcAdjustThreshold(pVm,nCollected,nRoots);
	VmGcClaimRelease(&sCtx);
	pVm->bGcRunning = 0;
	return nCollected;
}
/* ------------------------------------------------------------------- lifecycle */

PH7_PRIVATE void PH7_GcInit(ph7_vm *pVm)
{
	pVm->nGcThreshold = VM_GC_THRESHOLD_MIN;
	SySetInit(&pVm->aGcRoot,&pVm->sAllocator,sizeof(VmGcRef));
	SySetInit(&pVm->aGcWork,&pVm->sAllocator,sizeof(VmGcRef));
	SySetInit(&pVm->aGcAux,&pVm->sAllocator,sizeof(VmGcRef));
	SySetInit(&pVm->aGcDead,&pVm->sAllocator,sizeof(VmGcRef));
}
/*
 * Forget every buffered root without touching the containers: ph7_vm_reset is
 * about to release the whole object pool, so a row that outlived it would name
 * freed memory on the next run.
 */
PH7_PRIVATE void PH7_GcResetBuffer(ph7_vm *pVm)
{
	VmGcRef *aRoot = (VmGcRef *)SySetBasePtr(&pVm->aGcRoot);
	sxu32 n;
	for( n = 0 ; n < SySetUsed(&pVm->aGcRoot) ; ++n ){
		if( aRoot[n].pPtr == 0 ){
			continue;
		}
		if( aRoot[n].bMap ){
			((ph7_hashmap *)aRoot[n].pPtr)->nGcRoot = 0;
		}else{
			((ph7_class_instance *)aRoot[n].pPtr)->nGcRoot = 0;
		}
	}
	SySetReset(&pVm->aGcRoot);
	SySetReset(&pVm->aGcWork);
	SySetReset(&pVm->aGcAux);
	SySetReset(&pVm->aGcDead);
	pVm->bGcWanted = 0;
	pVm->nGcThreshold = VM_GC_THRESHOLD_MIN;
}
PH7_PRIVATE void PH7_GcRelease(ph7_vm *pVm)
{
	SySetRelease(&pVm->aGcRoot);
	SySetRelease(&pVm->aGcWork);
	SySetRelease(&pVm->aGcAux);
	SySetRelease(&pVm->aGcDead);
}

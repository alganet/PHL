/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include <stdio.h>  /* snprintf for the shortest-round-trip float repr */
#include <stdlib.h> /* strtod / atoi */
#include <string.h> /* strchr */
/*
 * Section:
 *  PHP serialize()/unserialize() — the real PHP serialization format.
 *
 *  Format (byte lengths; raw bytes, not escaped):
 *    N;  b:0;/b:1;  i:<int>;  d:<shortest>;  s:<bytelen>:"<raw>";
 *    a:<count>:{ <key><val> ... }
 *    O:<namelen>:"<Class>":<count>:{ <key><val> ... }
 *  Object property keys: public -> "name"; protected -> "\0*\0name";
 *  private -> "\0<DeclClass>\0name" (the s: length counts the NULs).
 *
 *  Back-reference graph: every VALUE emitted takes the next number in php's own
 *  count (keys take none, and neither does a repeated REFERENCE), so a second
 *  sighting of the same object writes `r:<n>;` and a second sighting of the same
 *  reference writes `R:<n>;`. That is what makes a shared object still shared
 *  after a round trip -- and what lets a cyclic value be written at all.
 *
 *  Documented divergences from PHP 8.5:
 *   - the Serializable C: tag is not honored (such a class serializes by the
 *     default O: path).
 *   - an ALLOWED class's undeclared payload property is skipped (php creates a
 *     dynamic property behind a deprecation; PHL's scope policy has no dynamic
 *     properties outside stdClass and the __PHP_Incomplete_Class carrier, whose
 *     properties are all dynamic and keep their RAW mangled keys).
 */
#define SERIALIZE_MAX_DEPTH 4096

/* ----------------------------------------------------------------------------
 * Serializer
 * ------------------------------------------------------------------------- */
/*
 * php's `var_hash`: what has already been written, and under which number.
 *
 * Two identity spaces share the rule and nothing else, so they get a table each:
 * an OBJECT is itself (the instance address), and a REFERENCE is the value slot
 * its holders share. Open addressing over a power-of-two ring, because the only
 * questions asked of it are "seen?" and "remember", the keys are machine words,
 * and a serialize() of a large graph asks them once per value -- SyHash borrows
 * its key bytes rather than copying them, which a key that lives in a local
 * cannot satisfy. Key 0 marks a free slot, so every key is stored biased by one.
 */
typedef struct VmSerRefTab VmSerRefTab;
struct VmSerRefTab
{
	SyMemBackend *pAlloc; /* Where the ring comes from */
	sxu64 *aKey;          /* Biased key, 0 == free */
	sxu32 *aNum;          /* The back-reference number recorded for it */
	sxu32 nSlot;          /* Ring size (a power of two), 0 until the first insert */
	sxu32 nUsed;          /* Occupied slots */
	/* The instances an object table numbered, each holding a reference until
	 * the table goes: php keeps every object its var_hash recorded alive for
	 * the whole serialize, so a temporary one (`serialize(clone $o)` inside a
	 * Serializable's serialize()) cannot be freed and its address handed to the
	 * next, which would then be written as a reference to it. */
	ph7_class_instance **apHold;
	sxu32 nHold, nHoldAlloc;
};
typedef struct serialize_data serialize_data;
struct serialize_data
{
	ph7_vm *pVm;          /* The underlying VM */
	ph7_context *pCtx;    /* Call context (for throwing exceptions) */
	SyBlob *pOut;         /* Output accumulator */
	int depth;            /* Current nesting level (cycle guard) */
	int exc;              /* A magic method threw -> propagate the exception */
	int err;              /* Recursion overflow or bad input -> serialize returns false */
	sxu32 n;              /* php's counter: how many VALUES have been written */
	VmSerRefTab sObj;     /* instance address -> its number */
	VmSerRefTab sRef;     /* shared value slot -> its number */
};
static sxi32 VmSerialize(ph7_value *pIn, serialize_data *pData, int isRef, sxu32 nSlot);
static void VmSerRefTabInit(VmSerRefTab *pTab, SyMemBackend *pAlloc)
{
	pTab->pAlloc = pAlloc;
	pTab->aKey = 0;
	pTab->aNum = 0;
	pTab->nSlot = 0;
	pTab->nUsed = 0;
	pTab->apHold = 0;
	pTab->nHold = pTab->nHoldAlloc = 0;
}
static void VmSerRefTabHold(VmSerRefTab *pTab, ph7_class_instance *pObj)
{
	if( pTab->nHold >= pTab->nHoldAlloc ){
		sxu32 nNew = pTab->nHoldAlloc ? pTab->nHoldAlloc * 2 : 16;
		ph7_class_instance **ap = (ph7_class_instance **)SyMemBackendRealloc(pTab->pAlloc,
			pTab->apHold,nNew * (sxu32)sizeof(ph7_class_instance *));
		if( ap == 0 ){
			return;
		}
		pTab->apHold = ap;
		pTab->nHoldAlloc = nNew;
	}
	pObj->iRef++;
	pTab->apHold[pTab->nHold++] = pObj;
}
static void VmSerRefTabRelease(VmSerRefTab *pTab)
{
	sxu32 i;
	ph7_class_instance **apHold = pTab->apHold;
	sxu32 nHold = pTab->nHold;
	if( pTab->aKey ){ SyMemBackendFree(pTab->pAlloc,pTab->aKey); }
	if( pTab->aNum ){ SyMemBackendFree(pTab->pAlloc,pTab->aNum); }
	pTab->aKey = 0; pTab->aNum = 0; pTab->nSlot = 0; pTab->nUsed = 0;
	/* Let the held instances go last: a destructor that runs now finds the
	 * table already empty. */
	pTab->apHold = 0;
	pTab->nHold = pTab->nHoldAlloc = 0;
	for( i = 0 ; i < nHold ; ++i ){
		PH7_ClassInstanceUnref(apHold[i]);
	}
	if( apHold ){ SyMemBackendFree(pTab->pAlloc,apHold); }
}
/* The ring position a biased key belongs at: its own slot, or the first free one. */
static sxu32 VmSerRefTabProbe(VmSerRefTab *pTab, sxu64 nKey)
{
	sxu32 i = (sxu32)((nKey ^ (nKey >> 32)) * 2654435761u) & (pTab->nSlot - 1);
	while( pTab->aKey[i] != 0 && pTab->aKey[i] != nKey ){
		i = (i + 1) & (pTab->nSlot - 1);
	}
	return i;
}
static int VmSerRefTabGrow(VmSerRefTab *pTab)
{
	sxu32 nNew = pTab->nSlot ? pTab->nSlot * 2 : 64;
	sxu64 *aKey = (sxu64 *)SyMemBackendAlloc(pTab->pAlloc,nNew * (sxu32)sizeof(sxu64));
	sxu32 *aNum = (sxu32 *)SyMemBackendAlloc(pTab->pAlloc,nNew * (sxu32)sizeof(sxu32));
	sxu64 *aOldKey = pTab->aKey;
	sxu32 *aOldNum = pTab->aNum;
	sxu32 nOld = pTab->nSlot, i;
	if( aKey == 0 || aNum == 0 ){
		if( aKey ){ SyMemBackendFree(pTab->pAlloc,aKey); }
		if( aNum ){ SyMemBackendFree(pTab->pAlloc,aNum); }
		return 0;
	}
	SyZero(aKey,nNew * (sxu32)sizeof(sxu64));
	pTab->aKey = aKey; pTab->aNum = aNum; pTab->nSlot = nNew;
	for( i = 0 ; i < nOld ; ++i ){
		if( aOldKey[i] != 0 ){
			sxu32 j = VmSerRefTabProbe(pTab,aOldKey[i]);
			pTab->aKey[j] = aOldKey[i];
			pTab->aNum[j] = aOldNum[i];
		}
	}
	if( aOldKey ){ SyMemBackendFree(pTab->pAlloc,aOldKey); }
	if( aOldNum ){ SyMemBackendFree(pTab->pAlloc,aOldNum); }
	return 1;
}
/* Answer the number this key was recorded under, or record the given one. */
static int VmSerRefTabSeen(VmSerRefTab *pTab, sxu64 nRaw, sxu32 nNum, sxu32 *pnSeen)
{
	sxu64 nKey = nRaw + 1;
	sxu32 i;
	if( pTab->nSlot == 0 || (pTab->nUsed + 1) * 4 >= pTab->nSlot * 3 ){
		if( !VmSerRefTabGrow(pTab) ){ return 0; }
	}
	i = VmSerRefTabProbe(pTab,nKey);
	if( pTab->aKey[i] == nKey ){
		*pnSeen = pTab->aNum[i];
		return 1;
	}
	pTab->aKey[i] = nKey;
	pTab->aNum[i] = nNum;
	pTab->nUsed++;
	return 0;
}
/* php's -1 mark: re-number a recorded key (VmSerRefTabFailed below). */
static void VmSerRefTabRenumber(VmSerRefTab *pTab, sxu64 nRaw, sxu32 nNum)
{
	sxu64 nKey = nRaw + 1;
	sxu32 i;
	if( pTab->nSlot == 0 ){
		return;
	}
	i = VmSerRefTabProbe(pTab,nKey);
	if( pTab->aKey[i] == nKey ){
		pTab->aNum[i] = nNum;
	}
}
/* An object whose Serializable::serialize() answered null: written as N;, and so
 * is every later reference to it (php marks its var-hash entry -1) */
#define VM_SER_FAILED SXU32_HIGH
/*
 * Given zExp, d's nearest sig-digit "%.*e" form, try the two sig-digit
 * mantissas one unit either side of it; on a hit rewrite zExp into the same
 * "[-]D.DDDe[+-]X" shape (a carry, 9.99 -> 10.0, moves the exponent) and
 * answer TRUE.
 */
static int SerialRealNeighbour(char *zExp,int nExp,int sig,double d)
{
	char zTry[64],zM[32];
	const char *p = zExp;
	sxu64 m = 0, aCand[2];
	int neg = 0, e, i, n;
	if( *p == '-' ){ neg = 1; p++; }
	while( *p && *p != 'e' ){
		if( *p >= '0' && *p <= '9' ){ m = m * 10 + (sxu64)(*p - '0'); }
		p++;
	}
	if( *p != 'e' ){
		return 0;
	}
	e = atoi(p + 1) - (sig - 1); /* the power of ten of the last digit */
	aCand[0] = m + 1;
	aCand[1] = m - 1;
	for( i = 0 ; i < 2 ; i++ ){
		if( aCand[i] == 0 ){
			continue;
		}
		snprintf(zTry,sizeof(zTry),"%s%llue%d",neg ? "-" : "",(unsigned long long)aCand[i],e);
		if( strtod(zTry,0) != d ){
			continue;
		}
		n = snprintf(zM,sizeof(zM),"%llu",(unsigned long long)aCand[i]);
		snprintf(zExp,(size_t)nExp,"%s%c.%se%+d",neg ? "-" : "",zM[0],n > 1 ? &zM[1] : "0",e + n - 1);
		return 1;
	}
	return 0;
}
/*
 * Append the shortest decimal string that round-trips to the given double, in
 * PHP's gcvt/serialize style: uppercase 'E' exponent with no leading zeros and a
 * "1.0E+20"-style mantissa; INF/-INF/NAN spelled out. PHP switches to the
 * exponential form when the leading-digit exponent e satisfies e >= 17 or
 * e <= -5 (php_gcvt with ndigit == 17), and to decimal otherwise. Emits just the
 * number (no "d:"/";") so var_export can reuse it (see PH7_AppendShortestReal
 * decl in ph7int.h).
 */
PH7_PRIVATE void PH7_AppendShortestReal(SyBlob *pOut, double d)
{
	char zExp[64];
	char zDig[24];   /* significant digits, no sign/point */
	const char *p;
	int sig, nDig, e, decpt, neg;
	if( PH7_IS_NAN(d) ){ SyBlobAppend(pOut,"NAN",3); return; }
	if( PH7_IS_INF(d) ){ SyBlobAppend(pOut, d<0.0?"-INF":"INF", d<0.0?4:3); return; }
	/* Find the fewest significant digits that re-parse bit-exactly. The
	 * correctly rounded n digits are not the only candidate: php's zend_dtoa
	 * (mode 0) takes any n-digit string inside the double's rounding interval,
	 * and next to a power of two -- where the interval below is half the one
	 * above -- that can be the neighbour one unit away in the last place when
	 * the nearest does not round-trip: 0x2800000000000000 is php's
	 * 5.075883674631299E-116 where the nearest 16 digits, ...298, miss it. If
	 * the nearest misses, the interval is narrower than one unit, so at most
	 * one neighbour can land in it. */
	for( sig = 1; sig <= 17; sig++ ){
		snprintf(zExp,sizeof(zExp),"%.*e",sig-1,d);
		if( strtod(zExp,0) == d ){ break; }
		if( sig < 17 && SerialRealNeighbour(zExp,sizeof(zExp),sig,d) ){ break; }
	}
	if( sig > 17 ){ sig = 17; snprintf(zExp,sizeof(zExp),"%.*e",sig-1,d); }
	/* Parse "[-]D[.DDD]e[+-]XX": collect digits and the leading-digit exponent. */
	p = zExp;
	neg = 0;
	if( *p == '-' ){ neg = 1; p++; }
	nDig = 0;
	while( *p && *p != 'e' && *p != 'E' ){
		if( *p >= '0' && *p <= '9' && nDig < (int)sizeof(zDig) ){ zDig[nDig++] = *p; }
		p++;
	}
	e = (*p) ? atoi(p+1) : 0;
	while( nDig > 1 && zDig[nDig-1] == '0' ){ nDig--; } /* trim trailing zeros */
	decpt = e + 1; /* digits to the left of the decimal point */
	if( neg ){ SyBlobAppend(pOut,"-",1); }
	if( decpt > 17 || decpt < -3 ){
		/* Exponential: <lead>.<rest>E<sign><exp> (mantissa always has a dot). */
		SyBlobAppend(pOut,&zDig[0],1);
		SyBlobAppend(pOut,".",1);
		if( nDig > 1 ){ SyBlobAppend(pOut,&zDig[1],nDig-1); }
		else { SyBlobAppend(pOut,"0",1); }
		SyBlobFormat(pOut,"E%c%d", e<0?'-':'+', e<0?-e:e);
	}else if( decpt <= 0 ){
		/* 0.<zeros><digits> */
		int i;
		SyBlobAppend(pOut,"0.",2);
		for( i = 0; i < -decpt; i++ ){ SyBlobAppend(pOut,"0",1); }
		SyBlobAppend(pOut,zDig,nDig);
	}else if( decpt >= nDig ){
		/* <digits><zeros> (integer) */
		int i;
		SyBlobAppend(pOut,zDig,nDig);
		for( i = 0; i < decpt-nDig; i++ ){ SyBlobAppend(pOut,"0",1); }
	}else{
		/* <int>.<frac> */
		SyBlobAppend(pOut,zDig,decpt);
		SyBlobAppend(pOut,".",1);
		SyBlobAppend(pOut,&zDig[decpt],nDig-decpt);
	}
}
/*
 * A double under serialize_precision -- var_dump, var_export, serialize and
 * json_encode all print through it. -1, the default, is the shortest round
 * trip above; any other value is php's gcvt at that many significant digits,
 * the shape echo prints at `precision` (uppercase exponent marker, `1.0E+22`).
 * 0 is where the four part ways: var_dump and var_export read it as 1, while
 * serialize and json_encode (bRaw) hand it to gcvt as it stands, which keeps
 * one digit but goes exponential from 1 up -- `1.0E+0`, `-0.0E+0`, but `0.3`.
 */
PH7_PRIVATE void PH7_AppendSerialReal(ph7_vm *pVm,SyBlob *pOut,double d,int bRaw)
{
#ifndef PH7_OMIT_FLOATING_POINT
	int iPrec = pVm ? pVm->iSerialPrecision : -1;
	char zNum[1100];
	sxi32 n;
	if( iPrec < 0 || PH7_IS_NAN(d) || PH7_IS_INF(d) ){
		PH7_AppendShortestReal(pOut,d);
		return;
	}
	if( iPrec > 800 ){
		/* a double has at most 767 significant digits */
		iPrec = 800;
	}
	if( iPrec == 0 && bRaw ){
		const char *zE;
		n = (sxi32)snprintf(zNum,sizeof(zNum),"%.0E",d);
		zE = strchr(zNum,'E');
		if( d != 0 && zE && atoi(&zE[1]) < 0 ){
			n = (sxi32)snprintf(zNum,sizeof(zNum),"%.1G",d);
		}
	}else{
		n = (sxi32)snprintf(zNum,sizeof(zNum),"%.*G",iPrec ? iPrec : 1,d);
	}
	if( n < 0 || n >= (sxi32)sizeof(zNum) - 2 ){
		n = (sxi32)SyStrlen(zNum);
	}
	n = PH7_PhpFloatShape(zNum,n,TRUE);
	SyBlobAppend(pOut,zNum,(sxu32)n);
#else
	/* no float shaping in this build: every double prints its shortest form */
	SXUNUSED(pVm);
	SXUNUSED(bRaw);
	PH7_AppendShortestReal(pOut,d);
#endif
}
/* Serialize a double as d:<number>; */
static void VmSerializeReal(ph7_vm *pVm,SyBlob *pOut, double d)
{
	SyBlobAppend(pOut,"d:",2);
	PH7_AppendSerialReal(pVm,pOut,d,1);
	SyBlobAppend(pOut,";",1);
}
/* Emit s:<bytelen>:"<raw>"; for an arbitrary byte string. */
static void VmSerializeRawString(SyBlob *pOut, const char *z, int n)
{
	SyBlobFormat(pOut,"s:%u:\"",(unsigned)n);
	if( n > 0 ){ SyBlobAppend(pOut,z,(sxu32)n); }
	SyBlobAppend(pOut,"\";",2);
}
/* An array KEY, straight off the node. php writes it without a value's number:
 * a key is never a back-reference target and never advances the counter. */
static void VmSerializeNodeKey(SyBlob *pOut, ph7_hashmap_node *pNode)
{
	if( pNode->iType == HASHMAP_INT_NODE ){
		SyBlobFormat(pOut,"i:%qd;",pNode->xKey.iKey);
	}else{
		VmSerializeRawString(pOut,(const char *)SyBlobData(&pNode->xKey.sKey),
			(int)SyBlobLength(&pNode->xKey.sKey));
	}
}
/*
 * Every `<key><value>` pair of a map, walked over the NODES rather than through
 * ph7_array_walk: the walker hands out a copy of each value, and a copy has lost
 * the two things the back-reference graph is made of -- which slot the element
 * shares (php's `Z_ISREF`) and which slot that is.
 *
 * An element whose slot has no other holder is not a reference to php either
 * (a reference counted once is read through), and when what it holds is the
 * very array being written -- `$a[0] = &$a; $b = $a; unset($a);`, or the result
 * of unserializing `a:1:{i:0;R:1;}` -- php writes `N;` for it, and that `N;`
 * still takes a number.
 */
static void VmSerializeMapEntries(ph7_hashmap *pMap, serialize_data *pData)
{
	ph7_hashmap_node *pEntry = PH7_HashmapFirst(pMap);
	sxu32 n = pMap->nEntry;
	while( n > 0 && pEntry ){
		ph7_value *pVal;
		int isRef;
		if( pData->err || pData->exc ){ return; }
		VmSerializeNodeKey(pData->pOut,pEntry);
		pVal = HashmapExtractNodeValue(pEntry);
		isRef = PH7_HashmapNodeIsRef(pEntry);
		if( pVal && !isRef && (pVal->iFlags & MEMOBJ_HASHMAP)
		 && (ph7_hashmap *)pVal->x.pOther == pMap ){
			pData->n++;
			SyBlobAppend(pData->pOut,"N;",2);
		}else if( pVal ){
			VmSerialize(pVal,pData,isRef,pEntry->nValIdx);
		}else{
			pData->n++;
			SyBlobAppend(pData->pOut,"N;",2);
		}
		pEntry = pEntry->pPrev;   /* the map's linear order (see PH7_HashmapWalk) */
		n--;
	}
}
/* Emit an object property key with the proper visibility mangling. pOwner is the class
 * being serialized: a private key names the class that OWNS the property, and a trait's
 * members are owned by the class that composed them, never by the trait. */
static void VmSerializePropKey(SyBlob *pOut, ph7_class_attr *pAttr, ph7_class *pOwner)
{
	const char *zName = SyStringData(&pAttr->sName);
	int nName = (int)SyStringLength(&pAttr->sName);
	if( pAttr->iProtection == PH7_CLASS_PROT_PUBLIC ){
		VmSerializeRawString(pOut,zName,nName);
	}else if( pAttr->iProtection == PH7_CLASS_PROT_PROTECTED ){
		/* "\0*\0" + name */
		SyBlobFormat(pOut,"s:%u:\"",(unsigned)(nName+3));
		SyBlobAppend(pOut,"\0*\0",3);
		SyBlobAppend(pOut,zName,(sxu32)nName);
		SyBlobAppend(pOut,"\";",2);
	}else{
		/* private: "\0<DeclClass>\0" + name */
		ph7_class *pDecl = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pOwner);
		const char *zCls = pDecl ? SyStringData(&pDecl->sName) : "";
		int nCls = pDecl ? (int)SyStringLength(&pDecl->sName) : 0;
		SyBlobFormat(pOut,"s:%u:\"",(unsigned)(nName+nCls+2));
		SyBlobAppend(pOut,"\0",1);
		SyBlobAppend(pOut,zCls,(sxu32)nCls);
		SyBlobAppend(pOut,"\0",1);
		SyBlobAppend(pOut,zName,(sxu32)nName);
		SyBlobAppend(pOut,"\";",2);
	}
}
/* True if an attribute is a serializable instance property (not static/const). */
static int VmAttrIsProperty(VmClassAttr *pVmAttr)
{
	if( PH7_ClassAttrUninitialized(pVmAttr) ){
		/* A typed property never written is not there yet: php's payload has no
		 * entry for it and its count is one lower. */
		return 0;
	}
	/* php 8.4: VIRTUAL hooked properties have no backing store — serialize()
	 * excludes them (raw surface; the get hook is NOT consulted).
	 *
	 * PH7_CLASS_ATTR_HIDDEN is excluded too, which makes serialize() agree with the
	 * other eight presentation surfaces at last. It could not be until 3 Aug: a
	 * native class's engine slot is the only place its state lives, so hiding it
	 * without php's replacement made `unserialize(serialize($date))` answer an EMPTY
	 * object. php's replacement is an `__serialize`/`__unserialize` pair, and every
	 * class here that php round-trips now declares one (the date family, the SPL
	 * containers, ArrayObject/ArrayIterator). What is left holding a hidden slot is
	 * the SPL DECORATOR family, whose state php does not round-trip either — its
	 * payload is `O:16:"IteratorIterator":0:{}`, which is exactly what dropping the
	 * slots produces. */
	return !PH7_ATTR_UNPRESENTED(pVmAttr)
		&& (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_HOOK_VIRTUAL) == 0;
}
/* __sleep() walker state: emit each named property in the array's order. */
typedef struct sleep_ctx sleep_ctx;
struct sleep_ctx
{
	serialize_data *pData;
	ph7_class_instance *pThis;
	sxu32 nCount;
	SySet aSeen;    /* VmClassAttr* already written: php's result is keyed by property */
};
/* The length php's `%s` prints of a name: up to its first NUL, so a mangled
 * "\0A\0p" reads as "". */
static int VmSleepPrintLen(const char *zName,int nName)
{
	int i;
	for( i = 0 ; i < nName && zName[i] != 0 ; ++i ){}
	return i;
}
/*
 * php looks a __sleep() name up in the object's property TABLE, where a private
 * property is stored as "\0Class\0name" and a protected one as "\0*\0name" -- so a
 * name given in that mangled form finds the property it spells, as long as the
 * visibility (and, for a private one, the declaring class) agree.
 */
static VmClassAttr * VmSleepMangledAttr(ph7_class_instance *pThis,const char *zName,int nName)
{
	SyHashEntry *pHE;
	VmClassAttr *pVmAttr;
	const char *zEnd;
	int nCls;
	if( nName < 3 || zName[0] != 0 ){
		return 0;
	}
	zEnd = (const char *)memchr(&zName[1],0,(size_t)(nName - 1));
	if( zEnd == 0 ){
		return 0;
	}
	nCls = (int)(zEnd - &zName[1]);
	pHE = SyHashGet(&pThis->hAttr,zEnd + 1,(sxu32)(nName - nCls - 2));
	if( pHE == 0 ){
		return 0;
	}
	pVmAttr = (VmClassAttr *)pHE->pUserData;
	if( nCls == 1 && zName[1] == '*' ){
		return pVmAttr->pAttr->iProtection == PH7_CLASS_PROT_PROTECTED ? pVmAttr : 0;
	}
	if( pVmAttr->pAttr->iProtection == PH7_CLASS_PROT_PRIVATE ){
		ph7_class *pDecl = PH7_VmMemberOwnerClass(pVmAttr->pAttr->pDeclClass,pThis->pClass);
		if( pDecl && (int)SyStringLength(&pDecl->sName) == nCls
		 && SyMemcmp(SyStringData(&pDecl->sName),&zName[1],(sxu32)nCls) == 0 ){
			return pVmAttr;
		}
	}
	return 0;
}
static int VmSleepWalk(ph7_value *pKey, ph7_value *pName, void *pUserData)
{
	sleep_ctx *pS = (sleep_ctx *)pUserData;
	serialize_data *pData = pS->pData;
	SyHashEntry *pHE;
	VmClassAttr *pVmAttr;
	ph7_value *pVal;
	const char *zName;
	int nName;
	if( pData->err || pData->exc ){ return PH7_OK; }
	if( !ph7_value_is_string(pName) ){
		/* php warns, then looks the name up as the string it converts to */
		SyString *pCls = &pS->pThis->pClass->sDisp;
		ph7_context_throw_error_format(pData->pCtx,PH7_CTX_WARNING,
			"%.*s::__sleep() should return an array only containing the names of "
			"instance-variables to serialize",(int)pCls->nByte,pCls->zString);
	}
	zName = ph7_value_to_string(pName,&nName);
	pHE = SyHashGet(&pS->pThis->hAttr,zName,(sxu32)nName);
	pVmAttr = pHE ? (VmClassAttr *)pHE->pUserData : VmSleepMangledAttr(pS->pThis,zName,nName);
	if( pVmAttr == 0 ){
		ph7_context_throw_error_format(pData->pCtx,PH7_CTX_WARNING,
			"\"%.*s\" returned as member variable from __sleep() but does not exist",
			VmSleepPrintLen(zName,nName),zName);
		return PH7_OK;
	}
	if( !VmAttrIsProperty(pVmAttr) ){ return PH7_OK; }
	{
		/* A property named twice is written once: php's result table is keyed
		 * by the property, and the second add warns. */
		VmClassAttr **apSeen = (VmClassAttr **)SySetBasePtr(&pS->aSeen);
		sxu32 i;
		for( i = 0 ; i < SySetUsed(&pS->aSeen) ; ++i ){
			if( apSeen[i] == pVmAttr ){
				ph7_context_throw_error_format(pData->pCtx,PH7_CTX_WARNING,
					"\"%.*s\" is returned from __sleep() multiple times",
					VmSleepPrintLen(zName,nName),zName);
				return PH7_OK;
			}
		}
		SySetPut(&pS->aSeen,(const void *)&pVmAttr);
	}
	VmSerializePropKey(pData->pOut,pVmAttr->pAttr,pS->pThis->pClass);
	pVal = PH7_ClassInstanceExtractAttrValue(pS->pThis,pVmAttr);
	if( pVal ){
		VmSerialize(pVal,pData,PH7_ClassAttrIsRef(pS->pThis,pVmAttr),pVmAttr->nIdx);
	}else{
		pData->n++;
		SyBlobAppend(pData->pOut,"N;",2);
	}
	pS->nCount++;
	SXUNUSED(pKey);
	return PH7_OK;
}
/* Emit "O:<len>:"Class":<count>:{" + body + "}" from a pre-built body blob. */
static void VmSerializeObjectHeader(SyBlob *pOut, SyString *pClassName, sxu32 nCount, SyBlob *pBody)
{
	SyBlobFormat(pOut,"O:%u:\"",(unsigned)pClassName->nByte);
	SyBlobAppend(pOut,pClassName->zString,pClassName->nByte);
	SyBlobFormat(pOut,"\":%u:{",nCount);
	if( SyBlobLength(pBody) > 0 ){ SyBlobAppend(pOut,SyBlobData(pBody),SyBlobLength(pBody)); }
	SyBlobAppend(pOut,"}",1);
}
/*
 * php refuses to serialize some classes, and it does so in TWO different places.
 *
 * `ZEND_ACC_NOT_SERIALIZABLE` (PH7_CLASS_NOSERIALIZE) is tested before anything
 * else, so a subclass declaring `__serialize()` is refused all the same; a deny
 * `ce->serialize` HANDLER (PH7_CLASS_NOSERIALIZE_SUBOK) is consulted only after the
 * magic lookup, so there the subclass wins — and php's sentence says which kind you
 * hit. Both ride down to every user subclass, which is why this walks pBase: the
 * receiver's own iFlags are empty for `class Kid extends SplFileInfo {}`, and PHL
 * happily serialized one where php refuses.
 */
static int VmClassRefusesSerialize(ph7_class *pClass,sxi32 iFlag)
{
	while( pClass ){
		if( pClass->iFlags & iFlag ){
			return 1;
		}
		pClass = pClass->pBase;
	}
	return 0;
}
/* Serialize a class instance, honoring __serialize()/__sleep() then the default.
 * The object body is built into a temp blob (so the entry count and __sleep's
 * array order come out right) before the O: header is written. */
static sxi32 VmSerializeObject(ph7_value *pIn, serialize_data *pData)
{
	ph7_class_instance *pThis = (ph7_class_instance *)pIn->x.pOther;
	ph7_vm *pVm = pData->pVm;
	SyString *pClassName = &pThis->pClass->sName;
	ph7_class_method *pMethod;
	SyHashEntry *pEntry;
	VmClassAttr *pVmAttr;
	SyBlob sBody, *pSave;
	sxu32 nCount = 0;
	int bSleepNull = 0;   /* __sleep() answered no array: the object is written as N; */
	int bCustom = 0;      /* Serializable::serialize() answered: sBody is its data, written C: */
	if( (pThis->iFlags & VM_INSTANCE_LAZY_GHOST)
	 && (PH7_ClassInstanceLazyOptions(pVm,pThis) & PH7_LAZY_SKIP_SERIALIZE) == 0
	 && PH7_ClassExtractMethod(pThis->pClass,"__serialize",sizeof("__serialize")-1) == 0 ){
		/* php serializes what a lazy ghost becomes -- unless it was made with
		 * SKIP_INITIALIZATION_ON_SERIALIZE, when its waiting slots are simply
		 * not there (they are presented as unset). A class's own __serialize is
		 * called on the object as it stands: only what it reads initializes it. */
		sxi32 rcLz = PH7_ClassInstanceLazyTouch(pVm,pData->pCtx,pThis);
		if( rcLz != SXRET_OK ){
			pData->exc = 1;
			return rcLz;
		}
	}
	/* ...and a lazy proxy writes its real instance */
	pThis = PH7_ClassInstanceLazyTarget(pVm,pThis);
	/* Anonymous classes cannot be serialized (PHP throws an Exception). php names
	 * the class in the refusal, so an anonymous subclass of Base reports
	 * `Base@anonymous` -- the DISPLAY half of the name, which is also what makes
	 * the test below exact: only a synthesized name is shorter than its own. */
	if( pThis->pClass->sDisp.nByte != pClassName->nByte ){
		PH7_VmThrowException(pData->pCtx,"Exception",
			"Serialization of '%z' is not allowed",&pThis->pClass->sDisp);
		pData->exc = 1;
		return PH7_EXCEPTION;
	}
	/* Nor can a class holding engine state — Closure, Fiber, Generator, WeakReference,
	 * WeakMap. Guard before the generic object path would otherwise emit their private
	 * slots, which for the native ones are raw pointers. php names the RECEIVER, so a
	 * subclass of one reports its own name. */
	if( VmClassRefusesSerialize(pThis->pClass,PH7_CLASS_NOSERIALIZE) ){
		PH7_VmThrowException(pData->pCtx,"Exception",
			"Serialization of '%z' is not allowed",pClassName);
		pData->exc = 1;
		return PH7_EXCEPTION;
	}
	/* Enum cases serialize as php 8.1's E: tag — E:<len>:"Class:CASE"; — so
	 * unserialize restores THE case singleton, preserving `===` identity. */
	if( pThis->pClass->iFlags & PH7_CLASS_ENUM ){
		ph7_value *pName = PH7_EnumCaseNameValue(pThis);
		sxu32 nName = pName ? SyBlobLength(&pName->sBlob) : 0;
		SyBlobFormat(pData->pOut,"E:%u:\"",(unsigned)(pClassName->nByte + 1 + nName));
		SyBlobAppend(pData->pOut,pClassName->zString,pClassName->nByte);
		SyBlobAppend(pData->pOut,":",1);
		if( nName > 0 ){
			SyBlobAppend(pData->pOut,SyBlobData(&pName->sBlob),nName);
		}
		SyBlobAppend(pData->pOut,"\";",2);
		return SXRET_OK;
	}
	/* An INCOMPLETE object re-serializes as the ORIGINAL class, byte for byte:
	 * the class name is the magic member's value (the carrier's own name when a
	 * hand-built instance never had one), the magic member itself is dropped,
	 * and no magic method is consulted — the carrier has none and php would not
	 * ask. The declared COUNT is php's own arithmetic — the property total minus
	 * one, floored at zero — and it is decided BEFORE the body, which produces
	 * two quirks on a hand-built carrier that never had a name member: a count of
	 * zero writes NO body however many properties are there, and any higher count
	 * writes them ALL, one more than it declared. Both are php's output. */
	if( PH7_VmIsIncompleteClass(pVm,pThis->pClass) ){
		SyString sOutName = *pClassName;
		SyHashEntry *pMagic = SyHashGet(&pThis->hAttr,
			(const void *)PH7_INCOMPLETE_MAGIC_MEMBER,sizeof(PH7_INCOMPLETE_MAGIC_MEMBER)-1);
		sxu32 nTotal = pThis->hAttr.nEntry;
		sxu32 nEmit = nTotal > 0 ? nTotal - 1 : 0;
		if( pMagic && pMagic->pUserData ){
			ph7_value *pNameVal = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,
				((VmClassAttr *)pMagic->pUserData)->nIdx);
			if( pNameVal && (pNameVal->iFlags & MEMOBJ_STRING) && SyBlobLength(&pNameVal->sBlob) > 0 ){
				SyStringInitFromBuf(&sOutName,
					(const char *)SyBlobData(&pNameVal->sBlob),SyBlobLength(&pNameVal->sBlob));
			}
		}
		SyBlobInit(&sBody,&pVm->sAllocator);
		pSave = pData->pOut;
		pData->pOut = &sBody;
		pData->depth++;
		if( nEmit > 0 ){
			SyHashResetLoopCursor(&pThis->hAttr);
			while( (pEntry = SyHashGetNextEntry(&pThis->hAttr)) != 0 ){
				ph7_value *pVal;
				pVmAttr = (VmClassAttr *)pEntry->pUserData;
				if( pEntry->nKeyLen == sizeof(PH7_INCOMPLETE_MAGIC_MEMBER)-1
				 && SyMemcmp(pEntry->pKey,PH7_INCOMPLETE_MAGIC_MEMBER,pEntry->nKeyLen) == 0 ){
					continue; /* the magic member is metadata, not a property */
				}
				/* The key is stored RAW (mangling bytes included): emit it as-is. */
				VmSerializeRawString(&sBody,(const char *)pEntry->pKey,(int)pEntry->nKeyLen);
				pVal = PH7_ClassInstanceExtractAttrValue(pThis,pVmAttr);
				if( pVal ){
					VmSerialize(pVal,pData,PH7_ClassAttrIsRef(pThis,pVmAttr),pVmAttr->nIdx);
				}else{
					pData->n++;
					SyBlobAppend(&sBody,"N;",2);
				}
			}
		}
		pData->depth--;
		pData->pOut = pSave;
		if( !pData->exc && !pData->err ){
			VmSerializeObjectHeader(pData->pOut,&sOutName,nEmit,&sBody);
		}
		SyBlobRelease(&sBody);
		return pData->exc ? PH7_EXCEPTION : PH7_OK;
	}
	SyBlobInit(&sBody,&pVm->sAllocator);
	pSave = pData->pOut;
	pData->pOut = &sBody;     /* recursion appends to the body blob */
	pData->depth++;
	/* (1) __serialize(): the returned array's pairs become the body verbatim. */
	pMethod = PH7_ClassExtractMethod(pThis->pClass,"__serialize",sizeof("__serialize")-1);
	if( pMethod ){
		ph7_value sRes;
		sxi32 rc;
		void *pOuterLock = pVm->pSerializeOuter;
		PH7_MemObjInit(pVm,&sRes);
		pVm->pSerializeOuter = 0; /* php's serialize_lock */
		rc = PH7_VmCallMagicMethod(pVm,pThis,pMethod,&sRes,0,0);
		pVm->pSerializeOuter = pOuterLock;
		if( rc == PH7_EXCEPTION ){ pData->exc = 1; }
		else if( !ph7_value_is_array(&sRes) ){
			/* php's TypeError, not a quiet failure */
			PH7_VmThrowException(pData->pCtx,"TypeError","%.*s::__serialize() must return an array",
				(int)pThis->pClass->sDisp.nByte,pThis->pClass->sDisp.zString);
			pData->exc = 1;
		}
		else {
			nCount = ph7_array_count(&sRes);
			VmSerializeMapEntries((ph7_hashmap *)sRes.x.pOther,pData);
		}
		PH7_MemObjRelease(&sRes);
		goto done;
	}
	/* (1b) Serializable: its serialize() writes the body, as php's C: format --
	 * a string is the data, null writes the object as N;, anything else is php's
	 * Exception (zend_user_serialize). __serialize() above wins over it. */
	{
		ph7_class *pSer = PH7_VmLookupClass(pVm,"Serializable",sizeof("Serializable")-1);
		pMethod = (pSer && PH7_VmInstanceOf(pThis->pClass,pSer))
			? PH7_ClassExtractMethod(pThis->pClass,"serialize",sizeof("serialize")-1) : 0;
	}
	if( pMethod ){
		ph7_value sRes;
		sxi32 rc;
		PH7_MemObjInit(pVm,&sRes);
		rc = PH7_VmCallMagicMethod(pVm,pThis,pMethod,&sRes,0,0);
		if( rc == PH7_EXCEPTION ){
			pData->exc = 1;
		}else if( sRes.iFlags & MEMOBJ_NULL ){
			bSleepNull = 1;
			VmSerRefTabRenumber(&pData->sObj,(sxu64)(size_t)pThis,VM_SER_FAILED);
		}else if( (sRes.iFlags & MEMOBJ_STRING)
		       && (sRes.iFlags & (MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_BOOL|MEMOBJ_HASHMAP|MEMOBJ_OBJ)) == 0 ){
			SyBlobAppend(&sBody,SyBlobData(&sRes.sBlob),SyBlobLength(&sRes.sBlob));
			bCustom = 1;
		}else{
			PH7_VmThrowException(pData->pCtx,"Exception","%.*s::serialize() must return a string or NULL",
				(int)pThis->pClass->sDisp.nByte,pThis->pClass->sDisp.zString);
			pData->exc = 1;
		}
		PH7_MemObjRelease(&sRes);
		goto done;
	}
	/* (2) __sleep(): emit the named properties in the array's order. */
	pMethod = PH7_ClassExtractMethod(pThis->pClass,"__sleep",sizeof("__sleep")-1);
	if( pMethod ){
		ph7_value sRes;
		sxi32 rc;
		void *pOuterLock = pVm->pSerializeOuter;
		PH7_MemObjInit(pVm,&sRes);
		pVm->pSerializeOuter = 0; /* php's serialize_lock */
		rc = PH7_VmCallMagicMethod(pVm,pThis,pMethod,&sRes,0,0);
		pVm->pSerializeOuter = pOuterLock;
		if( rc == PH7_EXCEPTION ){ pData->exc = 1; }
		else if( ph7_value_is_array(&sRes) ){
			sleep_ctx sleepCtx;
			sleepCtx.pData = pData; sleepCtx.pThis = pThis; sleepCtx.nCount = 0;
			SySetInit(&sleepCtx.aSeen,&pVm->sAllocator,sizeof(VmClassAttr *));
			ph7_array_walk(&sRes,VmSleepWalk,&sleepCtx);
			SySetRelease(&sleepCtx.aSeen);
			nCount = sleepCtx.nCount;
		}else{
			/* php warns and writes the object as a null */
			ph7_context_throw_error_format(pData->pCtx,PH7_CTX_WARNING,
				"%.*s::__sleep() should return an array only containing the names of "
				"instance-variables to serialize",(int)pThis->pClass->sDisp.nByte,
				pThis->pClass->sDisp.zString);
			bSleepNull = 1;
		}
		PH7_MemObjRelease(&sRes);
		goto done;
	}
	/* (3) php's deny HANDLER, which sits HERE and not with the flag above: the two
	 * magic methods win over it, so a subclass of a DOM node that declares either one
	 * serializes normally and php's sentence names that escape. `__wakeup()` alone is
	 * not one of the two. */
	if( VmClassRefusesSerialize(pThis->pClass,PH7_CLASS_NOSERIALIZE_SUBOK) ){
		PH7_VmThrowException(pData->pCtx,"Exception",
			"Serialization of '%z' is not allowed, unless serialization methods "
			"are implemented in a subclass",pClassName);
		pData->exc = 1;
		goto done;
	}
	/* (4) default: every non-static/const property in declaration order. */
	SyHashResetLoopCursor(&pThis->hAttr);
	while( (pEntry = SyHashGetNextEntry(&pThis->hAttr)) != 0 ){
		ph7_value *pVal;
		pVmAttr = (VmClassAttr *)pEntry->pUserData;
		if( !VmAttrIsProperty(pVmAttr) ){ continue; }
		VmSerializePropKey(&sBody,pVmAttr->pAttr,pThis->pClass);
		pVal = PH7_ClassInstanceExtractAttrValue(pThis,pVmAttr);
		if( pVal ){
			VmSerialize(pVal,pData,PH7_ClassAttrIsRef(pThis,pVmAttr),pVmAttr->nIdx);
		}else{
			pData->n++;
			SyBlobAppend(&sBody,"N;",2);
		}
		nCount++;
	}
done:
	pData->depth--;
	pData->pOut = pSave;
	if( !pData->exc && !pData->err ){
		if( bSleepNull ){
			SyBlobAppend(pData->pOut,"N;",2);
		}else if( bCustom ){
			SyBlobFormat(pData->pOut,"C:%u:\"",(unsigned)pClassName->nByte);
			SyBlobAppend(pData->pOut,pClassName->zString,pClassName->nByte);
			SyBlobFormat(pData->pOut,"\":%u:{",(unsigned)SyBlobLength(&sBody));
			if( SyBlobLength(&sBody) > 0 ){
				SyBlobAppend(pData->pOut,SyBlobData(&sBody),SyBlobLength(&sBody));
			}
			SyBlobAppend(pData->pOut,"}",1);
		}else{
			VmSerializeObjectHeader(pData->pOut,pClassName,nCount,&sBody);
		}
	}
	SyBlobRelease(&sBody);
	return pData->exc ? PH7_EXCEPTION : PH7_OK;
}
/*
 * One value, and the number it takes.
 *
 * isRef says the SLOT this value was reached through is shared -- php's
 * `Z_ISREF_P` -- and nSlot names it. php's rule, in the order it applies them:
 * the counter advances for every value; only an object or a reference is
 * remembered; a reference whose target is an OBJECT is remembered as that object
 * (`['p' => $o, 'q' => &$r]` writes `R:` against the number `$o` already took);
 * and a repeated reference gives its number back, so it costs nothing and the
 * count stays in step with the reader's, which pushes nothing for an `R:` either.
 */
static sxi32 VmSerialize(ph7_value *pIn, serialize_data *pData, int isRef, sxu32 nSlot)
{
	SyBlob *pOut = pData->pOut;
	if( pData->err || pData->exc ){ return PH7_OK; }
	if( pData->depth > SERIALIZE_MAX_DEPTH ){ pData->err = 1; return PH7_OK; }
	pData->n++;
	if( isRef || ph7_value_is_object(pIn) ){
		int bObj = ph7_value_is_object(pIn) != 0;
		VmSerRefTab *pTab = bObj ? &pData->sObj : &pData->sRef;
		sxu64 nKey = bObj ? (sxu64)(size_t)pIn->x.pOther : (sxu64)nSlot;
		sxu32 nSeen = 0;
		if( !VmSerRefTabSeen(pTab,nKey,pData->n,&nSeen) ){
			if( bObj ){
				VmSerRefTabHold(pTab,(ph7_class_instance *)pIn->x.pOther);
			}
		}else{
			if( nSeen == VM_SER_FAILED ){
				/* the object is one whose serialize() gave nothing: php writes
				 * N; again, and counts this as a value of its own */
				SyBlobAppend(pOut,"N;",2);
			}else if( isRef ){
				pData->n--;
				SyBlobFormat(pOut,"R:%u;",nSeen);
			}else{
				SyBlobFormat(pOut,"r:%u;",nSeen);
			}
			return PH7_OK;
		}
	}
	if( ph7_value_is_null(pIn) ){
		SyBlobAppend(pOut,"N;",2);
	}else if( ph7_value_is_bool(pIn) ){
		SyBlobAppend(pOut, ph7_value_to_bool(pIn) ? "b:1;" : "b:0;", 4);
	}else if( ph7_value_is_float(pIn) ){
		/* Check float (MEMOBJ_REAL) before int: ph7_value_is_int is lenient and
		 * also reports true for an integer-valued real (which caches its int). */
		VmSerializeReal(pIn->pVm,pOut,ph7_value_to_double(pIn));
	}else if( ph7_value_is_int(pIn) ){
		SyBlobFormat(pOut,"i:%qd;",ph7_value_to_int64(pIn));
	}else if( ph7_value_is_string(pIn) ){
		int nByte;
		const char *z = ph7_value_to_string(pIn,&nByte);
		VmSerializeRawString(pOut,z,nByte);
	}else if( ph7_value_is_array(pIn) ){
		SyBlobFormat(pOut,"a:%u:{",ph7_array_count(pIn));
		pData->depth++;
		VmSerializeMapEntries((ph7_hashmap *)pIn->x.pOther,pData);
		pData->depth--;
		SyBlobAppend(pOut,"}",1);
	}else if( ph7_value_is_object(pIn) ){
		return VmSerializeObject(pIn,pData);
	}else{
		/* resource or unknown -> PHP emits i:0; for resources */
		SyBlobAppend(pOut,"i:0;",4);
	}
	return PH7_OK;
}
/*
 * The serializer, for an extension that stores a php VALUE in a file of its
 * own: a phar's archive-level and per-entry metadata are php-serialized inside
 * its manifest, and `getMetadata()` reads them back with the unserializer
 * below. Answers -1 when the value could not be serialized (a resource, a depth
 * php refuses), which is what leaves the metadata unset.
 */
PH7_PRIVATE int PH7_VmSerializeValue(ph7_context *pCtx,ph7_value *pIn,SyBlob *pOut)
{
	serialize_data sData;
	sData.pVm = pCtx->pVm;
	sData.pCtx = pCtx;
	sData.pOut = pOut;
	sData.depth = 0;
	sData.exc = 0;
	sData.err = 0;
	sData.n = 0;
	VmSerRefTabInit(&sData.sObj,&pCtx->pVm->sAllocator);
	VmSerRefTabInit(&sData.sRef,&pCtx->pVm->sAllocator);
	VmSerialize(pIn,&sData,0,SXU32_HIGH);
	VmSerRefTabRelease(&sData.sObj);
	VmSerRefTabRelease(&sData.sRef);
	return (sData.exc || sData.err) ? -1 : 0;
}
/*
 * php's session encoder serializes every session variable with ONE var_hash,
 * so a variable that is a reference to one already written is `R:n` with n
 * counted across the whole payload. Between Begin and End, the next top-level
 * serialize() continues that numbering, taking the value as the given slot
 * (isRef: the variable is a reference, as a hashmap entry would say).
 */
typedef struct ph7_ser_share ph7_ser_share;
struct ph7_ser_share
{
	sxu32 n;
	VmSerRefTab sObj;
	VmSerRefTab sRef;
	int isRef;
	sxu32 nSlot;
};
PH7_PRIVATE void PH7_VmSerShareBegin(ph7_vm *pVm)
{
	ph7_ser_share *pSh = (ph7_ser_share *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(ph7_ser_share));
	if( pSh == 0 ){
		return;
	}
	pSh->n = 0;
	VmSerRefTabInit(&pSh->sObj,&pVm->sAllocator);
	VmSerRefTabInit(&pSh->sRef,&pVm->sAllocator);
	pSh->isRef = 0;
	pSh->nSlot = SXU32_HIGH;
	pVm->pSerShare = pSh;
}
PH7_PRIVATE void PH7_VmSerShareNext(ph7_vm *pVm,int isRef,sxu32 nSlot)
{
	ph7_ser_share *pSh = (ph7_ser_share *)pVm->pSerShare;
	if( pSh ){
		pSh->isRef = isRef;
		pSh->nSlot = nSlot;
	}
}
PH7_PRIVATE void PH7_VmSerShareEnd(ph7_vm *pVm)
{
	ph7_ser_share *pSh = (ph7_ser_share *)pVm->pSerShare;
	if( pSh ){
		VmSerRefTabRelease(&pSh->sObj);
		VmSerRefTabRelease(&pSh->sRef);
		SyMemBackendFree(&pVm->sAllocator,pSh);
		pVm->pSerShare = 0;
	}
}
/*
 * string serialize(mixed $value)
 *  Returns a storable representation of a value.
 */
PH7_PRIVATE int vm_builtin_serialize(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	serialize_data sData;
	serialize_data *pOuter;
	SyBlob sOut;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	sData.pVm = pCtx->pVm;
	sData.pCtx = pCtx;
	sData.pOut = &sOut;
	sData.depth = 0;
	sData.exc = 0;
	sData.err = 0;
	sData.n = 0;
	pOuter = (serialize_data *)pCtx->pVm->pSerializeOuter;
	if( pOuter && pCtx->pVm->pSerShare == 0 ){
		/* Called from a Serializable's serialize() while another serialize()
		 * is writing it: php's var_hash is shared (no serialize_lock is held
		 * there), so this payload numbers on from the outer one and names an
		 * object the outer one already wrote as r: -- which is what ends a
		 * cycle through Serializable objects rather than recursing until the
		 * native stack runs out. */
		sData.n = pOuter->n;
		sData.sObj = pOuter->sObj;
		sData.sRef = pOuter->sRef;
		pCtx->pVm->pSerializeOuter = (void *)&sData;
		VmSerialize(apArg[0],&sData,0,SXU32_HIGH);
		pCtx->pVm->pSerializeOuter = (void *)pOuter;
		pOuter->n = sData.n;
		pOuter->sObj = sData.sObj;
		pOuter->sRef = sData.sRef;
	}else if( pCtx->pVm->pSerShare ){
		/* the session encoder's next variable: its numbering, its tables
		 * (taken off the VM meanwhile, so a serialize() nested in a
		 * __sleep() starts afresh) */
		ph7_ser_share *pSh = (ph7_ser_share *)pCtx->pVm->pSerShare;
		pCtx->pVm->pSerShare = 0;
		sData.n = pSh->n;
		sData.sObj = pSh->sObj;
		sData.sRef = pSh->sRef;
		VmSerialize(apArg[0],&sData,pSh->isRef,pSh->nSlot);
		pSh->n = sData.n;
		pSh->sObj = sData.sObj;
		pSh->sRef = sData.sRef;
		pCtx->pVm->pSerShare = pSh;
	}else{
		void *pOuterIn = pCtx->pVm->pSerializeOuter;
		VmSerRefTabInit(&sData.sObj,&pCtx->pVm->sAllocator);
		VmSerRefTabInit(&sData.sRef,&pCtx->pVm->sAllocator);
		pCtx->pVm->pSerializeOuter = (void *)&sData;
		VmSerialize(apArg[0],&sData,0,SXU32_HIGH);
		pCtx->pVm->pSerializeOuter = pOuterIn;
		VmSerRefTabRelease(&sData.sObj);
		VmSerRefTabRelease(&sData.sRef);
	}
	if( sData.exc ){
		SyBlobRelease(&sOut);
		return PH7_EXCEPTION;
	}
	if( sData.err ){
		SyBlobRelease(&sOut);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return PH7_OK;
}

/* ----------------------------------------------------------------------------
 * Unserializer
 * ------------------------------------------------------------------------- */
typedef struct unserialize_data unserialize_data;
struct unserialize_data
{
	ph7_vm *pVm;
	ph7_context *pCtx;
	const char *zCur; /* Current parse position */
	const char *zEnd; /* End of the input buffer */
	int depth;        /* Current nesting level */
	int maxDepth;     /* php's max_depth option (default unserialize_max_depth) */
	int depthErr;     /* max_depth was exceeded -> report php's extra warning */
	const char *zErr; /* Start of the token that failed (php's reported offset) */
	int shortErr;     /* A container's declared count outran its contents */
	int exc;          /* A __wakeup()/__unserialize() threw -> propagate it */
	int allowAll;     /* allowed_classes: TRUE unless the option said false or a list */
	ph7_value *pAllowedList; /* ... the list, when one was given (else NULL) */
	SySet aRef;       /* VmUnRef, one per value read: php's reading var_hash */
	SySet *pDelayed;  /* when set, __unserialize()/__wakeup() calls queue here and
	                   * run once the whole payload is read (php's var_destroy) */
	int bShared;      /* this call continues an outer call's table (a nested
	                   * unserialize() from a Serializable's unserialize()) */
	SySet *pKeep;     /* the outermost call's: what nested calls answered, kept
	                   * alive until it ends, since the table may name it later
	                   * (php's var_dtor holds them the same way) -- as value
	                   * SLOT numbers, since an `R:` binds to a slot */
};
static int VmUnserializeValidClassName(const char *z,int n);
/* One queued wakeup: the object (holding a reference of its own), the method,
 * and __unserialize()'s array (0 for __wakeup()). */
typedef struct VmUnDelayed VmUnDelayed;
struct VmUnDelayed
{
	ph7_class_instance *pThis;
	ph7_class_method *pMethod;
	ph7_value *pArr;
};
/*
 * The reading half of the back-reference graph: what the payload's Nth value
 * turned out to be. `r:` wants the OBJECT, which exists as soon as the O: header
 * has been read, so pVal is filled before the body is; `R:` wants the value SLOT
 * the two holders are to share, which is the array node or the property the
 * container reserved for it -- reserved BEFORE the value is parsed, because a
 * cyclic payload names that number from inside the value it is about to read.
 * A number with no slot (the outermost value; nothing owns it yet) is given one
 * the first time an `R:` names it (VmUnParseBackRef).
 */
typedef struct VmUnRef VmUnRef;
struct VmUnRef
{
	sxu32 nSlot;         /* aMemObj slot this value lives in, or SXU32_HIGH */
	ph7_value *pVal;     /* ... and the value itself, once it is known */
	VmClassAttr *pAttr;  /* ... and the PROPERTY it is, when it is one */
};
static ph7_value * VmUnserializeValue(unserialize_data *ud,sxu32 nMe);
/* Take the next number. php pushes nothing for an `R:` token, exactly as the
 * writer's counter steps back when it emits one, so the two stay in step. */
static sxu32 VmUnRefReserve(unserialize_data *ud)
{
	VmUnRef sRec;
	sRec.nSlot = SXU32_HIGH;
	sRec.pVal = 0;
	sRec.pAttr = 0;
	if( SySetPut(&ud->aRef,(const void *)&sRec) != SXRET_OK ){
		return SXU32_HIGH;
	}
	return SySetUsed(&ud->aRef);   /* php's numbers are 1-based */
}
static void VmUnRefBind(unserialize_data *ud,sxu32 nMe,sxu32 nSlot,ph7_value *pVal,
	VmClassAttr *pAttr)
{
	VmUnRef *pRec;
	if( nMe == SXU32_HIGH || nMe < 1 || nMe > SySetUsed(&ud->aRef) ){
		return;
	}
	pRec = (VmUnRef *)SySetAt(&ud->aRef,nMe-1);
	if( pRec == 0 ){ return; }
	if( nSlot != SXU32_HIGH ){ pRec->nSlot = nSlot; }
	if( pVal ){ pRec->pVal = pVal; }
	if( pAttr ){ pRec->pAttr = pAttr; }
}
static VmUnRef * VmUnRefAt(unserialize_data *ud,sxu32 nId)
{
	if( nId < 1 || nId > SySetUsed(&ud->aRef) ){
		return 0;
	}
	return (VmUnRef *)SySetAt(&ud->aRef,nId-1);
}
/* Consume the single expected character; 0 on mismatch/EOF. */
static int VmUnExpect(unserialize_data *ud, char c)
{
	if( ud->zCur < ud->zEnd && ud->zCur[0] == c ){ ud->zCur++; return 1; }
	return 0;
}
/* Parse an unsigned decimal into *pOut; 0 on no-digit/overflow. */
static int VmUnParseUInt(unserialize_data *ud, sxu32 *pOut)
{
	sxu32 v = 0;
	int n = 0;
	while( ud->zCur < ud->zEnd && ud->zCur[0] >= '0' && ud->zCur[0] <= '9' ){
		sxu32 d = (sxu32)(ud->zCur[0] - '0');
		if( v > (0xFFFFFFFFU - d)/10 ){ return 0; } /* overflow */
		v = v*10 + d;
		ud->zCur++; n++;
	}
	if( n == 0 ){ return 0; }
	*pOut = v;
	return 1;
}
/*
 * An element COUNT, read the way php reads one (parse_iv/parse_iv2): an optional
 * sign, then every digit there is. Answers how many digits were read; *pOut is the
 * value capped at SXU32_HIGH, *pNeg says it was negative, and a run past the int64
 * range raises php's "Numerical result out of range" before the caller judges it
 * (php saturates to ZEND_LONG_MAX/MIN, which no payload can hold).
 */
static int VmUnParseCount(unserialize_data *ud,int bSigned,sxu64 *pOut,int *pNeg)
{
	sxu64 v = 0;
	int n = 0, bOvf = 0;
	*pNeg = 0;
	if( bSigned && ud->zCur < ud->zEnd && (ud->zCur[0] == '-' || ud->zCur[0] == '+') ){
		*pNeg = ud->zCur[0] == '-';
		ud->zCur++;
	}
	while( ud->zCur < ud->zEnd && ud->zCur[0] >= '0' && ud->zCur[0] <= '9' ){
		sxu64 d = (sxu64)(ud->zCur[0] - '0');
		if( v > (((sxu64)0x7FFFFFFFFFFFFFFFULL) - d)/10 ){
			bOvf = 1;
		}else{
			v = v*10 + d;
		}
		ud->zCur++; n++;
	}
	if( bOvf ){
		ph7_context_throw_error_format(ud->pCtx,PH7_CTX_WARNING,"Numerical result out of range");
		v = (sxu64)0x7FFFFFFFFFFFFFFFULL;
	}
	*pOut = v;
	return n;
}
/* Parse a signed 64-bit decimal into *pOut; 0 on failure. A digit run PAST the
 * int64 range saturates to PHP_INT_MAX/MIN and sets *pOverflow, which is what php
 * does (strtol clamping, then its own warning) -- the magnitude used to be
 * accumulated with unchecked wraparound, so `i:99999999999999999999;` came back
 * as some unrelated number.
 *
 * The reader stays local rather than calling SyStrToInt64Ex: that one tolerates
 * surrounding whitespace, and the serialization grammar does not (`i: 1;` is a
 * parse failure at offset 0, on both engines). */
static int VmUnParseInt64(unserialize_data *ud, ph7_int64 *pOut, int *pOverflow)
{
	int neg = 0, n = 0, ovf = 0;
	sxu64 v = 0, cutoff;
	if( ud->zCur < ud->zEnd && (ud->zCur[0]=='-' || ud->zCur[0]=='+') ){
		neg = (ud->zCur[0]=='-'); ud->zCur++;
	}
	/* Largest magnitude that fits: PHP_INT_MAX going up, |PHP_INT_MIN| going down. */
	cutoff = neg ? ((sxu64)LARGEST_INT64 + 1) : (sxu64)LARGEST_INT64;
	while( ud->zCur < ud->zEnd && ud->zCur[0] >= '0' && ud->zCur[0] <= '9' ){
		sxu64 d = (sxu64)(ud->zCur[0]-'0');
		if( v > cutoff/10 || (v == cutoff/10 && d > cutoff%10) ){
			ovf = 1;
		}else{
			v = v*10 + d;
		}
		ud->zCur++; n++;
	}
	if( n == 0 ){ return 0; }
	if( ovf ){
		v = cutoff;
	}
	if( pOverflow ){
		*pOverflow = ovf;
	}
	/* The negative cap |PHP_INT_MIN| has no positive ph7_int64 form, so materialize
	 * PHP_INT_MIN directly instead of negating it. */
	*pOut = neg ? ( v > (sxu64)LARGEST_INT64 ? SMALLEST_INT64 : -(ph7_int64)v )
	            : (ph7_int64)v;
	return 1;
}
/* Parse s:<len>:"<len bytes>"; returning the raw view (zStr,nStr). */
static int VmUnParseString(unserialize_data *ud, const char **pzStr, int *pnStr)
{
	const char *zLen;
	sxu32 nLen;
	if( !VmUnExpect(ud,'s') || !VmUnExpect(ud,':') ){ return 0; }
	zLen = ud->zCur;
	if( !VmUnParseUInt(ud,&nLen) ){
		/* digits too many for any length: php blames them, as it does a length
		 * that overruns the buffer */
		if( ud->zCur > zLen && ud->zErr == 0 ){ ud->zErr = zLen; }
		return 0;
	}
	if( !VmUnExpect(ud,':') || !VmUnExpect(ud,'"') ){ return 0; }
	/* Once the DECLARED length has been read, php stops blaming the token as a
	 * whole and reports where the declaration turned out to be wrong: the length
	 * digits when they overrun the buffer, the byte where the closing quote should
	 * have been when they simply disagree with the payload. Length compare (not
	 * pointer arithmetic) so a 32-bit pointer cannot wrap. */
	if( nLen > (sxu32)(ud->zEnd - ud->zCur) ){
		if( ud->zErr == 0 ){ ud->zErr = zLen; }
		return 0;
	}
	*pzStr = ud->zCur;
	*pnStr = (int)nLen;
	ud->zCur += nLen;
	if( !VmUnExpect(ud,'"') || !VmUnExpect(ud,';') ){
		if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
		return 0;
	}
	return 1;
}
/* Strip object-property key mangling: "\0*\0name" / "\0Class\0name" -> name. */
static void VmUnstripKey(const char *z, int n, const char **pzName, int *pnName)
{
	if( n >= 1 && z[0] == '\0' ){
		int i;
		for( i = 1; i < n; i++ ){
			if( z[i] == '\0' ){ *pzName = z+i+1; *pnName = n-i-1; return; }
		}
	}
	*pzName = z; *pnName = n;
}
/*
 * A container declared N members but its closing brace arrives early. php words
 * that one shape "Unexpected end of serialized data" (a genuinely TRUNCATED
 * payload -- `a:1:{i:0;` -- gets only the offset warning), and reports the offset
 * of the brace, so pin it here rather than letting the enclosing value latch its
 * own start.
 */
static int VmUnserializeShortContainer(unserialize_data *ud)
{
	if( ud->zCur >= ud->zEnd || ud->zCur[0] != '}' ){
		return 0;
	}
	ud->shortErr = 1;
	if( ud->zErr == 0 ){
		ud->zErr = ud->zCur;
	}
	return 1;
}
/* Is the next token an `R:` back-reference? Only a container can honour one --
 * it is a bind, not a value -- so every container peeks for it itself. */
static int VmUnPeekBackRef(unserialize_data *ud)
{
	return ud->zCur+1 < ud->zEnd && ud->zCur[0] == 'R' && ud->zCur[1] == ':';
}
/*
 * `r:<digits>;` / `R:<digits>;`, and where php blames a bad one.
 *
 * php sets its cursor past the whole token BEFORE it looks at the number, so a
 * well-formed token naming a number it cannot use reports where the parser
 * stopped -- the byte after the `;` -- and only a token whose SHAPE did not
 * match is blamed at its own start. A digit run past the range saturates
 * instead of failing the shape (php's own reader clamps), so
 * `R:99999999999999999999;` is a number out of range rather than a syntax error,
 * and a SIGNED one (`r:-1;`) never matches the shape at all.
 */
static int VmUnParseRefToken(unserialize_data *ud,char c,sxu32 *pnId)
{
	const char *zStart = ud->zCur;
	sxu32 nId = 0;
	int nDigit = 0;
	if( VmUnExpect(ud,c) && VmUnExpect(ud,':') ){
		while( ud->zCur < ud->zEnd && ud->zCur[0] >= '0' && ud->zCur[0] <= '9' ){
			nId = nId > (SXU32_HIGH - 9)/10 ? SXU32_HIGH : nId*10 + (sxu32)(ud->zCur[0]-'0');
			ud->zCur++;
			nDigit++;
		}
		if( nDigit > 0 && VmUnExpect(ud,';') ){
			*pnId = nId;
			return 1;
		}
	}
	/* A container parses its own `R:` with no VmUnserializeValue wrapper around
	 * it, so the token's own start is latched here rather than by the caller. */
	if( ud->zErr == 0 ){ ud->zErr = zStart; }
	return 0;
}
/*
 * Parse `R:<n>;` and answer the value slot it names. Fails on a number that was
 * never pushed, on one with no slot that is no container, and on
 * one that names nSelf -- the slot the bind is landing in, which php refuses as
 * `rval_ref == rval`. A DUPLICATE KEY is how a payload asks for that:
 * `a:2:{s:1:"k";i:1;s:1:"k";R:2;}` would rebind the element to itself. Naming a
 * different slot from a duplicate key is fine and stays so.
 */
static int VmUnParseBackRef(unserialize_data *ud,sxu32 nSelf,sxu32 *pnSlot)
{
	VmUnRef *pRec;
	sxu32 nId;
	if( !VmUnParseRefToken(ud,'R',&nId) ){
		return 0;   /* the shape is wrong: the caller blames the token's start */
	}
	pRec = VmUnRefAt(ud,nId);
	if( pRec && pRec->nSlot == SXU32_HIGH && pRec->pAttr == 0 && pRec->pVal
	 && (pRec->pVal->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ)) && ud->pKeep ){
		/* The OUTERMOST container, named from inside itself: nothing owns it
		 * yet, so it has no slot. php makes the value it is building a
		 * reference and binds the element to that, then unwraps the result --
		 * so the element ends up a reference to the very array (or object)
		 * returned. A kept slot sharing the container stands in for that
		 * reference: elements still to come land in the shared map, and the
		 * slot goes when the outermost call ends unless something holds it. */
		sxu32 nIdx;
		ph7_value *pSlot = VmReserveMemObj(ud->pVm,&nIdx);
		if( pSlot ){
			PH7_MemObjInit(ud->pVm,pSlot);
			PH7_MemObjStore(pRec->pVal,pSlot);
			pSlot->nIdx = nIdx;
			SySetPut(ud->pKeep,(const void *)&nIdx);
			pRec->nSlot = nIdx;
		}
	}
	if( pRec == 0 || pRec->nSlot == SXU32_HIGH || pRec->nSlot == nSelf ){
		if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
		return 0;
	}
	if( pRec->pAttr
	 && (pRec->pAttr->iState & (VM_CLASS_ATTR_REFBOUND|VM_CLASS_ATTR_REFSRCPIN)) == 0 ){
		/* The SOURCE end of a bind is a reference too, and the table cannot name a
		 * property as a holder — so a property being referenced pins its own slot,
		 * exactly as fetching `&$o->p` does. Without it the slot's only recorded
		 * holder is the other end's pin, and neither end reads back as a reference. */
		pRec->pAttr->iState |= VM_CLASS_ATTR_REFSRCPIN;
		PH7_VmPinRefSource(ud->pVm,pRec->nSlot);
	}
	*pnSlot = pRec->nSlot;
	return 1;
}
/*
 * One `<key><value>` pair into a map.
 *
 * The element is created BEFORE its value is read, because the value's own
 * number names the element's slot and a cyclic payload asks for that number from
 * inside the value it is about to read: `[1, 2, &$self]` comes back as an array
 * whose third element is `R:` at the number the third element itself took.
 * An `R:` value is a bind rather than a store, so it goes in as a reference and
 * takes no number at all.
 */
/*
 * A container KEY, read as php reads one: with no var_hash, so the rules that
 * need one refuse -- `O:`, `C:` and `E:` at the key's start, `r:`/`R:` past
 * their token, `a:` just past its '{' -- and a value that parses but is neither
 * an int nor a string (`d:`, `b:`, `N;`) is refused just past its token. This
 * engine took any value as a key and keyed it by its string form ("Array",
 * "Object", "1", ""), accepting payloads php rejects.
 */
static ph7_value * VmUnserializeKey(unserialize_data *ud)
{
	const char *zStart = ud->zCur;
	ph7_value *pKey;
	if( zStart < ud->zEnd ){
		char c = zStart[0];
		if( c == 'O' || c == 'C' || c == 'E' ){
			if( ud->zErr == 0 ){ ud->zErr = zStart; }
			return 0;
		}
		if( c == 'r' || c == 'R' ){
			/* a back-reference's rule has moved past its whole token first */
			const char *z = zStart + 1;
			const char *zErrAt = zStart;
			if( z < ud->zEnd && *z == ':' ){
				z++;
				if( z < ud->zEnd && *z >= '0' && *z <= '9' ){
					while( z < ud->zEnd && *z >= '0' && *z <= '9' ){ z++; }
					if( z < ud->zEnd && *z == ';' ){
						zErrAt = z + 1;
					}
				}
			}
			if( ud->zErr == 0 ){ ud->zErr = zErrAt; }
			return 0;
		}
		if( c == 'a' ){
			/* php's `a:` rule matches its whole header, then finds no var_hash */
			const char *z = zStart + 1;
			if( z < ud->zEnd && *z == ':' ){
				z++;
				if( z < ud->zEnd && *z >= '0' && *z <= '9' ){
					while( z < ud->zEnd && *z >= '0' && *z <= '9' ){ z++; }
					if( z + 1 < ud->zEnd && z[0] == ':' && z[1] == '{' ){
						if( ud->zErr == 0 ){ ud->zErr = z + 2; }
						return 0;
					}
				}
			}
			if( ud->zErr == 0 ){ ud->zErr = zStart; }
			return 0;
		}
	}
	pKey = VmUnserializeValue(ud,SXU32_HIGH);  /* a key takes no number */
	if( pKey && (pKey->iFlags & (MEMOBJ_INT|MEMOBJ_STRING)) == 0 ){
		if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
		return 0;
	}
	return pKey;
}
static int VmUnserializeMapEntry(unserialize_data *ud,ph7_value *pArray)
{
	ph7_hashmap *pMap = (ph7_hashmap *)pArray->x.pOther;
	ph7_hashmap_node *pNode = 0;
	ph7_value *pKey, *pVal, *pSlot;
	ph7_value sNull;
	sxu32 nMe, nSlot;
	pKey = VmUnserializeKey(ud);
	if( pKey == 0 ){ return 0; }
	if( VmUnPeekBackRef(ud) ){
		/* An element already under this key (a duplicate) is the slot the bind
		 * would land in, and php refuses one naming itself. */
		ph7_hashmap_node *pOld = 0;
		sxu32 nTarget, nSelf = SXU32_HIGH;
		if( PH7_HashmapLookup(pMap,pKey,&pOld) == SXRET_OK && pOld ){
			nSelf = pOld->nValIdx;
		}
		if( !VmUnParseBackRef(ud,nSelf,&nTarget) ){ return 0; }
		return PH7_HashmapInsertByRef(pMap,pKey,nTarget) == SXRET_OK;
	}
	nMe = VmUnRefReserve(ud);
	PH7_MemObjInit(ud->pVm,&sNull);
	if( ph7_array_add_elem(pArray,pKey,&sNull) != PH7_OK ){
		PH7_MemObjRelease(&sNull);
		return 0;
	}
	PH7_MemObjRelease(&sNull);
	if( PH7_HashmapLookup(pMap,pKey,&pNode) != SXRET_OK || pNode == 0 ){
		return 0;
	}
	nSlot = pNode->nValIdx;
	VmUnRefBind(ud,nMe,nSlot,(ph7_value *)PH7_MemObjAt(&ud->pVm->aMemObj,nSlot),0);
	pVal = VmUnserializeValue(ud,nMe);
	if( pVal == 0 ){ return 0; }
	/* Re-read the slot rather than keeping the node: the value just parsed may
	 * have bound a reference into this very map. */
	pSlot = (ph7_value *)PH7_MemObjAt(&ud->pVm->aMemObj,nSlot);
	if( pSlot ){ PH7_MemObjStore(pVal,pSlot); }
	/* The pKey/pVal temporaries are intentionally NOT released per node:
	 * ph7_context_release_value() linear-scans the context value set, which
	 * would make a large unserialize O(N^2). They are reclaimed in bulk when
	 * the call context is torn down. */
	return 1;
}
/* Parse a:<count>:{ <key><val> ... } into a fresh array value. */
static ph7_value * VmUnserializeArray(unserialize_data *ud,sxu32 nMe)
{
	sxu32 count, i;
	ph7_value *pArray;
	if( !VmUnExpect(ud,'a') || !VmUnExpect(ud,':') ){ return 0; }
	{
		/* php's token is `a:` digits `:{` -- any number of digits -- and only
		 * then is the count judged: one that cannot fit (int64 overflow warns
		 * first) or that claims more elements than half the bytes left could
		 * hold (IS_FAKE_ELEM_COUNT) fails with the blame just past the '{'. */
		sxu64 uCount;
		int bNeg;
		if( ud->zCur < ud->zEnd && (ud->zCur[0] == '-' || ud->zCur[0] == '+') ){
			return 0;   /* not php's token at all: the value's start is blamed */
		}
		if( VmUnParseCount(ud,0,&uCount,&bNeg) == 0
		 || !VmUnExpect(ud,':') || !VmUnExpect(ud,'{') ){
			return 0;
		}
		if( uCount > (sxu64)(ud->zEnd - ud->zCur)/2 ){
			if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
			return 0;
		}
		count = (sxu32)uCount;
	}
	pArray = ph7_context_new_array(ud->pCtx);
	if( pArray == 0 ){ return 0; }
	VmUnRefBind(ud,nMe,SXU32_HIGH,pArray,0);
	ud->depth++;
	for( i = 0; i < count; i++ ){
		if( VmUnserializeShortContainer(ud) ){ ud->depth--; return 0; }
		if( !VmUnserializeMapEntry(ud,pArray) ){ ud->depth--; return 0; }
	}
	ud->depth--;
	if( !VmUnExpect(ud,'}') ){
		/* the declared elements are read: php blames where the '}' was due */
		if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
		return 0;
	}
	return pArray;
}
/*
 * Is the class this payload names allowed to instantiate? php's rule: no option
 * or `true` allows everything; `false` allows nothing; a LIST is matched
 * case-insensitively (php lowercases both sides; the fold is ASCII, like every
 * other name fold here). A non-string list member was already refused by the
 * option screen.
 */
typedef struct allowed_walk_ctx allowed_walk_ctx;
struct allowed_walk_ctx
{
	const char *zClass;
	sxu32 nClass;
	int bFound;
};
static int VmUnserializeAllowedWalker(ph7_value *pKey, ph7_value *pData, void *pUserData)
{
	allowed_walk_ctx *pWalk = (allowed_walk_ctx *)pUserData;
	int nEntry;
	const char *zEntry = ph7_value_to_string(pData,&nEntry);
	SXUNUSED(pKey);
	if( (sxu32)nEntry == pWalk->nClass
	 && SyStrnicmp(zEntry,pWalk->zClass,pWalk->nClass) == 0 ){
		pWalk->bFound = 1;
		return SXERR_ABORT; /* found: stop walking */
	}
	return PH7_OK;
}
static int VmUnserializeClassAllowed(unserialize_data *ud, const char *zClass, sxu32 nClass)
{
	allowed_walk_ctx sWalk;
	if( ud->pAllowedList == 0 ){
		return ud->allowAll;
	}
	sWalk.zClass = zClass;
	sWalk.nClass = nClass;
	sWalk.bFound = 0;
	ph7_array_walk(ud->pAllowedList,VmUnserializeAllowedWalker,&sWalk);
	return sWalk.bFound;
}
/*
 * The instance slot for a property the payload names, creating it as a DYNAMIC
 * one when it is not there yet. A duplicate key overwrites, like any hash store.
 *
 * An EMPTY name is php's own (`s:0:""` gives a property `''` that `$o->{''}`
 * reads), and PH7_ClassInstanceAttrEntry is what finds one — SyHashGet refuses a
 * zero-length key engine-wide — so a payload repeating `s:0:""` overwrites
 * instead of growing one ghost entry per occurrence. Everything that walks hAttr
 * sees such a property normally; only a direct `$o->{''}` cannot, the same
 * engine-wide empty-name limit the `${''}` lvalue residual records.
 */
static ph7_value * VmUnserializePropSlot(unserialize_data *ud,ph7_class_instance *pThis,
	const char *zKey,sxu32 nKey)
{
	SyHashEntry *pEntry = PH7_ClassInstanceAttrEntry(pThis,zKey,nKey);
	if( pEntry ){
		VmClassAttr *pVmAttr = (VmClassAttr *)pEntry->pUserData;
		return pVmAttr ? (ph7_value *)PH7_MemObjAt(&ud->pVm->aMemObj,pVmAttr->nIdx) : 0;
	}
	return PH7_VmCreateDynamicAttr(ud->pVm,pThis,zKey,nKey,0);
}
/*
 * Materialize one parsed property on the __PHP_Incomplete_Class carrier: the key
 * is stored RAW (mangling bytes and all — that is what php keeps, and what lets
 * re-serialization emit the original payload byte for byte).
 */
static void VmUnserializeIncompleteProp(unserialize_data *ud,ph7_class_instance *pThis,
	const char *zKey,sxu32 nKey,ph7_value *pVal)
{
	ph7_value *pSlot = VmUnserializePropSlot(ud,pThis,zKey,nKey);
	if( pSlot && pVal ){
		PH7_MemObjStore(pVal,pSlot);
	}
}
/* The property a payload key names on the INCOMPLETE carrier, whose keys stay
 * RAW (mangling bytes and all) and whose properties are all dynamic. */
static VmClassAttr * VmUnserializePropAttrRaw(unserialize_data *ud,ph7_class_instance *pThis,
	const char *zKey,sxu32 nKey)
{
	SyHashEntry *pEntry = PH7_ClassInstanceAttrEntry(pThis,zKey,nKey);
	VmClassAttr *pVmAttr = 0;
	if( pEntry ){
		return (VmClassAttr *)pEntry->pUserData;
	}
	PH7_VmCreateDynamicAttr(ud->pVm,pThis,zKey,nKey,&pVmAttr);
	return pVmAttr;
}
/*
 * The property a payload key names.
 *
 * The payload key is php's STORAGE name, so it is tried as WRITTEN first — that
 * is how a base class's private lands in its own slot rather than over the
 * same-named property of the object's own class — and demangled only when the
 * object holds nothing under it (a `\0*\0` protected key, and a private of the
 * object's OWN class, are both stored plain here).
 *
 * A payload property the class does not DECLARE becomes a dynamic one. PHL used
 * to drop it in silence, which lost the whole body of the commonest payload
 * there is: stdClass declares nothing, so `unserialize(serialize($obj))` on a
 * `(object)['a'=>1]` or a json_decode() result came back EMPTY.
 *
 * Where php's own rule and PHL's differ, this is the engine's own dynamic-
 * property decision (VmClassAllowsDynamicProps / #[AllowDynamicProperties]), the
 * one the `$o->n = 1` write path makes: created on stdClass and on a class that
 * opts in, refused with `Cannot create dynamic property C::$n` otherwise. php
 * DEPRECATES that last case rather than refusing it (the scope policy rejects
 * php's deprecated surface loudly) and raises this exact Error itself for a
 * readonly class. The Error is a real throw, so it abandons the parse the way a
 * throwing __wakeup() does.
 */
static VmClassAttr * VmUnserializeTargetAttr(unserialize_data *ud,ph7_class_instance *pThis,
	const char *zKey,int nKey)
{
	ph7_vm *pVm = ud->pVm;
	ph7_class *pClass = pThis->pClass;
	SyHashEntry *pAttrEntry = PH7_ClassInstanceAttrEntry(pThis,zKey,(sxu32)nKey);
	VmClassAttr *pVmAttr = 0;
	if( pAttrEntry == 0 ){
		const char *zName; int nName;
		VmUnstripKey(zKey,nKey,&zName,&nName);
		pAttrEntry = PH7_ClassInstanceAttrEntry(pThis,zName,(sxu32)nName);
	}
	if( pAttrEntry && pAttrEntry->pUserData ){
		pVmAttr = (VmClassAttr *)pAttrEntry->pUserData;
		if( (pVmAttr->pAttr->iFlags & (PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_STATIC)) != 0 ){
			pVmAttr = 0;
		}
	}
	if( pVmAttr ){
		return pVmAttr;
	}
	if( (pClass->iFlags & PH7_CLASS_READONLY) != 0 || !VmClassAllowsDynamicProps(pVm,pClass) ){
		/* php's own sentence for it (a deprecation there) names the property
		 * without its visibility mangling: `Test::$x`, not `Test::$\0*\0x` */
		const char *zShow; int nShow;
		VmUnstripKey(zKey,nKey,&zShow,&nShow);
		PH7_VmThrowException(ud->pCtx,"Error",
			"Cannot create dynamic property %z::$%.*s",&pClass->sDisp,nShow,zShow);
		ud->exc = 1;
		return 0;
	}
	/* php creates the dynamic property under the key as WRITTEN, mangling bytes
	 * included — only the declared-property lookup demangles. */
	PH7_VmCreateDynamicAttr(pVm,pThis,zKey,(sxu32)nKey,&pVmAttr);
	return pVmAttr;
}
/* Parse O:<namelen>:"<Class>":<count>:{ ... } into a fresh object value. */
static ph7_value * VmUnserializeObject(unserialize_data *ud,sxu32 nMe)
{
	sxu32 nLen, count, i;
	const char *zClass;
	ph7_class *pClass = 0;
	ph7_class_instance *pThis;
	ph7_class_method *pMethod;
	ph7_value *pObjVal, *pArrVal = 0;
	int bIncomplete = 0;   /* build the carrier instead of the named class */
	int bStampName = 0;    /* ... and remember the payload's name on it */
	/* `C:<n>:"Class":<len>:{<data>}` -- a Serializable class's own payload,
	 * handed to its unserialize() whole: the same header as `O:`, with the
	 * member count replaced by the data's length */
	int bCustom = ud->zCur < ud->zEnd && ud->zCur[0] == 'C';
	ph7_int64 iDataLen = 0;  /* C:'s data length, as php's signed reader read it */
	const char *zToken = ud->zCur;
	ph7_class *pSerializable = 0;
	const char *zLen;
	if( !VmUnExpect(ud,bCustom ? 'C' : 'O') || !VmUnExpect(ud,':') ){ return 0; }
	zLen = ud->zCur;
	if( !VmUnParseUInt(ud,&nLen) ){
		/* an overflowing class-name length blames its digits (see the s: reader) */
		if( ud->zCur > zLen && ud->zErr == 0 ){ ud->zErr = zLen; }
		return 0;
	}
	if( !VmUnExpect(ud,':') || !VmUnExpect(ud,'"') ){ return 0; }
	/* Past the DECLARED length php stops blaming the token and reports where the
	 * declaration turned out to be wrong — the s: reader's own two rules, which
	 * this header never had, so every one of these was offset 0. A length that
	 * overruns the buffer (or an EMPTY class name, which php refuses outright)
	 * blames the length DIGITS; a length that merely disagrees with the payload
	 * blames the byte where the closing quote should have been. */
	if( nLen < 1 || nLen > (sxu32)(ud->zEnd - ud->zCur) ){
		if( ud->zErr == 0 ){ ud->zErr = zLen; }
		return 0;
	}
	zClass = ud->zCur; ud->zCur += nLen;
	if( !VmUnExpect(ud,'"') ){
		if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
		return 0;
	}
	if( !VmUnserializeValidClassName(zClass,(int)nLen) ){
		/* php checks the name's bytes before any lookup -- and never finds an
		 * anonymous class by its NUL-bearing name -- failing at the value's
		 * start, allowed or not */
		if( ud->zErr == 0 ){ ud->zErr = zToken; }
		return 0;
	}
	/* From here on the header is well-formed enough that php reports where the
	 * parser actually stopped rather than the token's start. A NEGATIVE count is
	 * read and then rejected, so the blame falls PAST its digits — php's own
	 * signed reader, which is why the sign is skipped here before the report. */
	if( !bCustom ){
		/* php reads an object's count with its signed reader (parse_iv2), then
		 * refuses a negative one or one that claims more members than half the
		 * bytes from the class name's closing quote could hold -- blaming the
		 * end of the digits, after the "out of range" warning for an overflow. */
		const char *zQuote = ud->zCur - 1;
		sxu64 uCount;
		int bNeg;
		if( !VmUnExpect(ud,':') ){
			if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
			return 0;
		}
		if( ud->zEnd - zQuote <= 2 ){
			/* nothing after `":` at all: php's own bare warning, blaming the
			 * class name's closing quote */
			VmErrorFormat(ud->pVm,PH7_CTX_WARNING,"Bad unserialize data");
			if( ud->zErr == 0 ){ ud->zErr = zQuote; }
			return 0;
		}
		/* no digits at all reads as 0, which php accepts (`O:8:"stdClass"::{}`) */
		(void)VmUnParseCount(ud,1,&uCount,&bNeg);
		if( (bNeg && uCount > 0) || uCount > (sxu64)(ud->zEnd - zQuote)/2 ){
			if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
			return 0;
		}
		count = (sxu32)uCount;
		if( !VmUnExpect(ud,':') || !VmUnExpect(ud,'{') ){
			if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
			return 0;
		}
	}else{
		/* php's object_custom(): the data length is read with the signed reader
		 * (an overflow warns and saturates), then `:{` must follow -- a missing
		 * ':' blamed at the digits' end, a missing '{' one past it -- and the
		 * length itself is judged once the class is known (below). */
		sxu64 uLen;
		int bNeg;
		if( !VmUnExpect(ud,':') ){
			if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
			return 0;
		}
		VmUnParseCount(ud,1,&uLen,&bNeg);
		if( ud->zEnd - ud->zCur < 2 || ud->zCur[0] != ':' ){
			if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
			return 0;
		}
		if( ud->zCur[1] != '{' ){
			if( ud->zErr == 0 ){ ud->zErr = ud->zCur + 1; }
			return 0;
		}
		ud->zCur += 2;
		iDataLen = bNeg ? -(ph7_int64)uLen : (ph7_int64)uLen;
		count = (iDataLen >= 0 && iDataLen < (ph7_int64)SXU32_HIGH) ? (sxu32)iDataLen : SXU32_HIGH;
	}
	if( !VmUnserializeClassAllowed(ud,zClass,nLen) ){
		/* A class the option refuses becomes __PHP_Incomplete_Class WITHOUT a
		 * class lookup: php never autoloads a name it was told not to build. */
		bIncomplete = bStampName = 1;
	}else{
		/* Every kind of class is FOUND -- an abstract class, an interface, a
		 * trait or an enum is refused below as `new` would refuse it, never
		 * read as unknown (which built the carrier for them, and a hollow enum
		 * object for an enum). */
		{
			sxi32 nBrcLook = ud->pVm->nBoundaryRc;
			const void *pResumeLook = (const void *)ud->pVm->pResumeFrame;
			void *pOuterLock = ud->pVm->pUnserializeOuter;
			/* an autoloader runs under php's serialize_lock: its own unserialize()
			 * calls get a context of their own */
			ud->pVm->pUnserializeOuter = 0;
			pClass = PH7_VmExtractClass(ud->pVm,zClass,nLen,FALSE,0);
			ud->pVm->pUnserializeOuter = pOuterLock;
			if( pClass == 0 && PH7_VmClassLookupRaised(ud->pVm,nBrcLook,pResumeLook) ){
				/* the AUTOLOADER threw: php's parse ends there, and the
				 * exception is the call's answer (no wakeup runs after it) */
				ud->exc = 1;
				return 0;
			}
		}
		if( pClass == 0 ){
			/* Unknown even after autoload: php gives the unserialize_callback_func
			 * ini one chance to declare it, then falls back to the carrier and
			 * KEEPS PARSING — an unknown class is not a syntax error. */
			SyBlob sCb;
			SyBlobInit(&sCb,&ud->pVm->sAllocator);
			PH7_VmIniGetStr(ud->pVm,"unserialize_callback_func",&sCb);
			if( SyBlobLength(&sCb) > 0 ){
				ph7_value sCbName, sCbArg, sCbRet;
				sxi32 rcCb;
				PH7_MemObjInit(ud->pVm,&sCbName);
				PH7_MemObjInit(ud->pVm,&sCbArg);
				PH7_MemObjInit(ud->pVm,&sCbRet);
				PH7_MemObjStringAppend(&sCbName,(const char *)SyBlobData(&sCb),SyBlobLength(&sCb));
				if( !PH7_VmIsCallable(ud->pVm,&sCbName,FALSE) ){
					/* php throws (uncaught unless the caller catches): the ini named
					 * a function that does not exist. */
					PH7_VmThrowException(ud->pCtx,"Error",
						"Invalid callback %.*s, function \"%.*s\" not found or invalid function name",
						(int)SyBlobLength(&sCb),(const char *)SyBlobData(&sCb),
						(int)SyBlobLength(&sCb),(const char *)SyBlobData(&sCb));
					PH7_MemObjRelease(&sCbName);
					SyBlobRelease(&sCb);
					ud->exc = 1;
					return 0;
				}
				PH7_MemObjStringAppend(&sCbArg,zClass,nLen);
				{
					ph7_value *apCbArg[1];
					void *pOuterLock = ud->pVm->pUnserializeOuter;
					apCbArg[0] = &sCbArg;
					ud->pVm->pUnserializeOuter = 0;
					rcCb = PH7_VmCallUserFunction(ud->pVm,&sCbName,1,apCbArg,&sCbRet);
					ud->pVm->pUnserializeOuter = pOuterLock;
				}
				PH7_MemObjRelease(&sCbRet);
				PH7_MemObjRelease(&sCbArg);
				PH7_MemObjRelease(&sCbName);
				if( rcCb == PH7_EXCEPTION || ud->pVm->nBoundaryRc != 0 ){
					ud->exc = 1;
					SyBlobRelease(&sCb);
					return 0;
				}
				{
					/* the look-up after the callback autoloads too, and under the
					 * same lock: an autoloader the callback registered gets a
					 * context of its own for its unserialize() calls */
					void *pOuterLock = ud->pVm->pUnserializeOuter;
					ud->pVm->pUnserializeOuter = 0;
					pClass = PH7_VmExtractClass(ud->pVm,zClass,nLen,TRUE,0);
					ud->pVm->pUnserializeOuter = pOuterLock;
				}
				if( pClass == 0 ){
					ph7_context_throw_error_format(ud->pCtx,PH7_CTX_WARNING,
						"Function %.*s() hasn't defined the class it was called for",
						(int)SyBlobLength(&sCb),(const char *)SyBlobData(&sCb));
				}
			}
			SyBlobRelease(&sCb);
			if( pClass == 0 ){
				bIncomplete = bStampName = 1;
			}
		}else if( PH7_VmIsIncompleteClass(ud->pVm,pClass) ){
			/* A payload naming the carrier ITSELF: carrier semantics (raw dynamic
			 * properties), but php stamps no name member for it. */
			bIncomplete = 1;
		}
	}
	/*
	 * The refusal READING one back. It mirrors the writing side's two kinds,
	 * including the second sentence, and the escape from the soft kind is the
	 * READING magic: `__wakeup()` or `__unserialize()` declared anywhere in the
	 * chain, where the writing side wants `__serialize()`/`__sleep()`. A
	 * subclass of a DOM node with one of those unserializes normally; the same
	 * subclass with only `__sleep()` does not.
	 *
	 * The hard flag admits no escape at all: `class M extends PDO` declaring
	 * `__unserialize()` still reports the plain sentence, and so does a
	 * subclass of SplFileInfo, which is the hard kind despite being SPL.
	 *
	 * Unlike the writing side this cannot sit after a magic lookup, because
	 * the magic runs on an instance and the whole point is not to build one --
	 * so the lookup is explicit here.
	 *
	 * Two more rules, both measured: it fires on the HEADER, before the body is
	 * read (a truncated payload behind a denied class name is still this
	 * exception, not a syntax error), and it is skipped for the incomplete
	 * carrier, because `allowed_classes: false` never builds the named class --
	 * php hands back __PHP_Incomplete_Class there without complaint.
	 */
	if( !bIncomplete && VmClassRefusesSerialize(pClass,PH7_CLASS_NOSERIALIZE) ){
		PH7_VmThrowException(ud->pCtx,"Exception",
			"Unserialization of '%z' is not allowed",&pClass->sDisp);
		ud->exc = 1;
		return 0;
	}
	if( !bIncomplete && VmClassRefusesSerialize(pClass,PH7_CLASS_NOSERIALIZE_SUBOK)
	 && PH7_ClassExtractMethod(pClass,"__wakeup",sizeof("__wakeup")-1) == 0
	 && PH7_ClassExtractMethod(pClass,"__unserialize",sizeof("__unserialize")-1) == 0 ){
		PH7_VmThrowException(ud->pCtx,"Exception",
			"Unserialization of '%z' is not allowed, unless unserialization methods "
			"are implemented in a subclass",&pClass->sDisp);
		ud->exc = 1;
		return 0;
	}
	if( bIncomplete ){
		pClass = ud->pVm->pIncClass;
		if( pClass == 0 ){ return 0; } /* defensive: the carrier is always installed */
	}
	if( PH7_VmClassResolving(pClass) ){
		/* Instantiating materializes the class's static table, so a default that
		 * threw at the declaration raises here — before any object exists —
		 * exactly as `new C` does. Propagated through ud->exc like a throwing
		 * __wakeup(), not as a parse failure. */
		sxi32 rcMat = PH7_VmMaterializeClassStatics(ud->pVm,pClass);
		if( rcMat != SXRET_OK ){ ud->exc = 1; return 0; }
	}
	if( bCustom ){
		/* php's object_custom(): the data must fit, and end at its `}`, before
		 * the class sees any of it */
		if( iDataLen < 0 || iDataLen >= (ph7_int64)(ud->zEnd - ud->zCur) ){
			VmErrorFormat(ud->pVm,PH7_CTX_WARNING,
				"Insufficient data for unserializing - %qd required, %qd present",
				iDataLen,(ph7_int64)(ud->zEnd - ud->zCur));
			if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
			return 0;
		}
		if( ud->zCur[count] != '}' ){
			if( ud->zErr == 0 ){ ud->zErr = ud->zCur + count; }
			return 0;
		}
		if( !bIncomplete ){
			pSerializable = PH7_VmLookupClass(ud->pVm,"Serializable",sizeof("Serializable")-1);
			if( pSerializable && !PH7_VmInstanceOf(pClass,pSerializable) ){
				pSerializable = 0;
			}
		}
		if( pSerializable == 0 ){
			/* a class that is not Serializable has nothing to read the data with:
			 * php warns and builds the object empty (the carrier included) */
			VmErrorFormat(ud->pVm,PH7_CTX_WARNING,
				"Class %z has no unserializer",&pClass->sDisp);
		}
	}
	if( !bIncomplete && !bCustom ){
		/* A Serializable class reads only its own C: form: an O: payload for one
		 * with no __unserialize() of its own is php's "Erroneous data format",
		 * blamed just past the '{' */
		ph7_class *pSer = PH7_VmLookupClass(ud->pVm,"Serializable",sizeof("Serializable")-1);
		if( pSer && PH7_VmInstanceOf(pClass,pSer)
		 && PH7_ClassExtractMethod(pClass,"__unserialize",sizeof("__unserialize")-1) == 0 ){
			VmErrorFormat(ud->pVm,PH7_CTX_WARNING,
				"Erroneous data format for unserializing '%z'",&pClass->sDisp);
			if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
			return 0;
		}
	}
	if( !bIncomplete
	 && (pClass->iFlags & (PH7_CLASS_INTERFACE|PH7_CLASS_TRAIT|PH7_CLASS_ENUM|PH7_CLASS_ABSTRACT)) ){
		/* php's object_init_ex(): "Cannot instantiate abstract class C" (or
		 * interface, trait, enum), thrown before any member is read */
		PH7_VmCheckInstantiable(ud->pCtx,pClass);
		ud->exc = 1;
		return 0;
	}
	pThis = PH7_NewClassInstance(ud->pVm,pClass);
	if( pThis == 0 ){ return 0; }
	pObjVal = ph7_context_new_scalar(ud->pCtx);
	if( pObjVal == 0 ){ PH7_ClassInstanceUnref(pThis); return 0; }
	pObjVal->x.pOther = pThis;       /* take the instance's single reference */
	MemObjSetType(pObjVal,MEMOBJ_OBJ);
	/* Publish it under its number NOW: a payload whose object refers to itself
	 * (`$o->self = $o`) writes `r:` at this number from inside the body below. */
	VmUnRefBind(ud,nMe,SXU32_HIGH,pObjVal,0);
	if( bStampName ){
		/* The magic member comes first (php's property order), holding the name
		 * the payload spelled — what get_class() lost and re-serialization needs. */
		ph7_value sName;
		PH7_MemObjInit(ud->pVm,&sName);
		PH7_MemObjStringAppend(&sName,zClass,nLen);
		VmUnserializeIncompleteProp(ud,pThis,
			PH7_INCOMPLETE_MAGIC_MEMBER,sizeof(PH7_INCOMPLETE_MAGIC_MEMBER)-1,&sName);
		PH7_MemObjRelease(&sName);
	}
	if( bCustom ){
		const char *zData = ud->zCur;
		if( pSerializable ){
			/* Serializable::unserialize($data) on the new object; no __wakeup() */
			ph7_class_method *pUn = PH7_ClassExtractMethod(pClass,"unserialize",sizeof("unserialize")-1);
			if( pUn ){
				ph7_value sData, sRes, *apArg[1];
				sxi32 rc;
				PH7_MemObjInit(ud->pVm,&sData);
				PH7_MemObjInit(ud->pVm,&sRes);
				PH7_MemObjStringAppend(&sData,zData,count);
				apArg[0] = &sData;
				rc = PH7_VmCallClassMethod(ud->pVm,pThis,pUn,&sRes,1,apArg);
				PH7_MemObjRelease(&sRes);
				PH7_MemObjRelease(&sData);
				if( rc == PH7_EXCEPTION || rc == PH7_ABORT || ud->pVm->nBoundaryRc != 0 ){
					ud->exc = 1;
					ph7_context_release_value(ud->pCtx,pObjVal);
					return 0;
				}
			}
		}
		ud->zCur = zData + count + 1; /* the data and its `}` */
		return pObjVal;
	}
	/* Does the class define __unserialize()? Then collect the pairs into an array.
	 * The carrier consults NO magic method: php calls neither __unserialize() nor
	 * __wakeup() for a class it refused to build — that is the option's point. */
	pMethod = bIncomplete ? 0
		: PH7_ClassExtractMethod(pClass,"__unserialize",sizeof("__unserialize")-1);
	if( pMethod ){
		pArrVal = ph7_context_new_array(ud->pCtx);
		if( pArrVal == 0 ){ ph7_context_release_value(ud->pCtx,pObjVal); return 0; }
	}
	ud->depth++;
	for( i = 0; i < count; i++ ){
		ph7_value *pKey, *pVal, *pSlot;
		VmClassAttr *pVmAttr;
		sxu32 nPropMe, nSlot;
		int nKey;
		const char *zKey;
		if( VmUnserializeShortContainer(ud) ){ goto fail; }
		if( pArrVal ){
			/* __unserialize(): the pairs are an ARRAY's, not properties. */
			if( !VmUnserializeMapEntry(ud,pArrVal) ){ goto fail; }
			continue;
		}
		pKey = VmUnserializeKey(ud);
		if( pKey == 0 ){ goto fail; }
		zKey = ph7_value_to_string(pKey,&nKey);
		/* The property is resolved — and a dynamic one created — BEFORE the value
		 * is read: its slot is what this value's back-reference number names. */
		pVmAttr = bIncomplete ? VmUnserializePropAttrRaw(ud,pThis,zKey,(sxu32)nKey)
		                      : VmUnserializeTargetAttr(ud,pThis,zKey,nKey);
		if( pVmAttr == 0 || pVmAttr->nIdx == SXU32_HIGH ){ goto fail; }
		if( !bIncomplete && pVmAttr->pAttr
		 && (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_HOOK_VIRTUAL) ){
			/* a virtual property has no store for a payload to fill: php says so,
			 * and the payload then fails where its value starts */
			ph7_context_throw_error_format(ud->pCtx,PH7_CTX_WARNING,
				"Cannot unserialize value for virtual property %z::$%z",
				&PH7_VmMemberOwnerClass(pVmAttr->pAttr->pDeclClass,pThis->pClass)->sDisp,
				&pVmAttr->pAttr->sName);
			if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
			goto fail;
		}
		if( VmUnPeekBackRef(ud) ){
			/* Two properties that shared one reference when the payload was
			 * written share one slot again. */
			sxu32 nTarget;
			if( !VmUnParseBackRef(ud,pVmAttr->nIdx,&nTarget) ){ goto fail; }
			if( !bIncomplete && pVmAttr->pAttr && (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_TYPED) ){
				/* php binds a typed property to the reference only if its value
				 * fits, checked STRICTLY (zend_verify_prop_assignable_by_ref with
				 * strict=1): a reference another typed property already holds must
				 * suit both types, anything else is the plain assignment refusal */
				ph7_value *pSrcVal = (ph7_value *)PH7_MemObjAt(&ud->pVm->aMemObj,nTarget);
				sxu8 bStrictIn = ud->pVm->bCurStrict;
				sxi32 rcBind = SXRET_OK;
				ud->pVm->bCurStrict = 1;
				if( pSrcVal ){
					rcBind = VmEnforcePropertyTypeOnRefBind(ud->pVm,pVmAttr,nTarget,pSrcVal);
				}
				ud->pVm->bCurStrict = bStrictIn;
				if( rcBind != SXRET_OK ){
					ud->exc = 1;
					goto fail;
				}
			}
			PH7_VmBindAttrRef(ud->pVm,pVmAttr,nTarget);
			continue;
		}
		nSlot = pVmAttr->nIdx;
		nPropMe = VmUnRefReserve(ud);
		VmUnRefBind(ud,nPropMe,nSlot,(ph7_value *)PH7_MemObjAt(&ud->pVm->aMemObj,nSlot),pVmAttr);
		pVal = VmUnserializeValue(ud,nPropMe);
		if( pVal == 0 ){ goto fail; }
		if( !bIncomplete && pVmAttr->pAttr && (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_TYPED)
		 && (pVal->iFlags & MEMOBJ_REAL) ){
			/* `d:2;` is a float to php, which no int property takes; PHL's whole
			 * real also answers to int, which the check below would accept */
			MemObjSetType(pVal,MEMOBJ_REAL);
		}
		if( !bIncomplete && pVmAttr->pAttr && (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_TYPED)
		 && VmEnforceTypedDefault(ud->pVm,PH7_VmAttrOwner(pVmAttr),pVmAttr->pAttr,pVal) != SXRET_OK ){
			/* php holds a declared property to its type here, STRICTLY (`"12"` is no
			 * int): "Cannot assign string to property A::$x of type int", and the
			 * object is given up -- marked as destructed, as a throwing __wakeup()'s
			 * is, so its __destruct() never runs */
			PH7_ClassInstanceCtorFailed(pThis);
			ud->exc = 1;
			goto fail;
		}
		pSlot = (ph7_value *)PH7_MemObjAt(&ud->pVm->aMemObj,pVmAttr->nIdx);
		if( pSlot ){ PH7_MemObjStore(pVal,pSlot); }
		/* The value IS now set (its type held above), so a typed property must no
		 * longer read as "uninitialized" — clear the per-instance UNINIT latch
		 * directly (routing through VmEnforcePropertyTypeOnStore would wrongly
		 * apply readonly/scope checks from global scope). */
		pVmAttr->iState &= ~VM_CLASS_ATTR_UNINIT;
		/* The pKey/pVal temporaries are not released per property (bulk-reclaimed
		 * at context teardown) — see the O(N^2) note in VmUnserializeMapEntry. */
	}
	ud->depth--;
	if( !VmUnExpect(ud,'}') ){
		/* the declared members are read: php blames where the '}' was due */
		if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
		ph7_context_release_value(ud->pCtx,pObjVal);
		return 0;
	}
	/* Wakeup protocol: __unserialize($array) first, else __wakeup(). unserialize()
	 * itself QUEUES the call, as php does: every one runs after the whole payload
	 * is read, in the order the objects were completed (see VmUnRunDelayed). */
	if( ud->pDelayed ){
		VmUnDelayed sEntry;
		if( pMethod == 0 ){
			pMethod = PH7_ClassExtractMethod(pClass,"__wakeup",sizeof("__wakeup")-1);
			pArrVal = 0;
		}
		if( pMethod ){
			sEntry.pThis = pThis;
			sEntry.pMethod = pMethod;
			sEntry.pArr = pArrVal;
			pThis->iRef++;
			SySetPut(ud->pDelayed,(const void *)&sEntry);
		}
		return pObjVal;
	}
	if( pMethod ){
		ph7_value sRes; sxi32 rc;
		void *pOuterLock = ud->pVm->pUnserializeOuter;
		PH7_MemObjInit(ud->pVm,&sRes);
		ud->pVm->pUnserializeOuter = 0; /* php's serialize_lock: a fresh context inside */
		rc = PH7_VmCallMagicMethod(ud->pVm,pThis,pMethod,&sRes,1,&pArrVal);
		ud->pVm->pUnserializeOuter = pOuterLock;
		PH7_MemObjRelease(&sRes);
		ph7_context_release_value(ud->pCtx,pArrVal);
		if( rc == PH7_EXCEPTION ){ ud->exc = 1; return 0; }
	}else{
		pMethod = PH7_ClassExtractMethod(pClass,"__wakeup",sizeof("__wakeup")-1);
		if( pMethod ){
			ph7_value sRes; sxi32 rc;
			void *pOuterLock = ud->pVm->pUnserializeOuter;
			PH7_MemObjInit(ud->pVm,&sRes);
			ud->pVm->pUnserializeOuter = 0;
			rc = PH7_VmCallMagicMethod(ud->pVm,pThis,pMethod,&sRes,0,0);
			ud->pVm->pUnserializeOuter = pOuterLock;
			PH7_MemObjRelease(&sRes);
			if( rc == PH7_EXCEPTION ){ ud->exc = 1; return 0; }
		}
	}
	return pObjVal;
fail:
	ud->depth--;
	/* php gives up an object whose members failed to read without ever running
	 * its __destruct(), when the object was going to be woken: always for an
	 * __unserialize() one (its array is what failed), and for a __wakeup() one --
	 * never for the incomplete-class carrier, which consults no magic method. */
	if( !bIncomplete && (pArrVal
	 || PH7_ClassExtractMethod(pClass,"__wakeup",sizeof("__wakeup")-1) != 0) ){
		PH7_ClassInstanceCtorFailed(pThis);
	}
	if( pArrVal ){ ph7_context_release_value(ud->pCtx,pArrVal); }
	ph7_context_release_value(ud->pCtx,pObjVal);
	return 0;
}
/* Parse E:<len>:"Class:CASE"; into the enum case SINGLETON (php 8.1). */
static ph7_value * VmUnserializeEnumCase(unserialize_data *ud)
{
	sxu32 nLen, nCls, i;
	const char *zBody;
	ph7_class *pClass;
	ph7_class_attr *pAttr;
	ph7_value *pSlot, *pOut;
	const char *zLen;
	if( !VmUnExpect(ud,'E') || !VmUnExpect(ud,':') ){ return 0; }
	zLen = ud->zCur;
	if( !VmUnParseUInt(ud,&nLen) ){ return 0; }
	if( !VmUnExpect(ud,':') || !VmUnExpect(ud,'"') ){ return 0; }
	/* Same two offset rules as the O: header above. */
	if( nLen < 1 || nLen > (sxu32)(ud->zEnd - ud->zCur) ){
		if( ud->zErr == 0 ){ ud->zErr = zLen; }
		return 0;
	}
	zBody = ud->zCur; ud->zCur += nLen;
	if( !VmUnExpect(ud,'"') ){
		if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
		return 0;
	}
	if( !VmUnExpect(ud,';') ){
		if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
		return 0;
	}
	/* php splits "Class:CASE" at the FIRST ':' (memchr), and refuses in this order:
	 * no colon, a class that is not there, a class that is no enum -- all three at
	 * the token's start -- then, with the cursor moved past `";`, a name that is no
	 * constant of the enum and a constant that is no case (var_unserializer.re). */
	nCls = nLen;
	for( i = 0 ; i < nLen ; i++ ){
		if( zBody[i] == ':' ){ nCls = i; break; }
	}
	if( nCls == nLen ){
		ph7_context_throw_error_format(ud->pCtx,PH7_CTX_WARNING,
			"Invalid enum name '%.*s' (missing colon)",(int)nLen,zBody);
		return 0;
	}
	pClass = nCls > 0 ? PH7_VmExtractClass(ud->pVm,zBody,nCls,FALSE,0) : 0;
	{
		ph7_class *pFirst = pClass;
		while( pClass && (pClass->iFlags & PH7_CLASS_ENUM) == 0 ){
			pClass = pClass->pNextName;
		}
		if( pClass == 0 ){
			/* An enum has no incomplete-object fallback: the case IDENTITY is the
			 * whole point of the E: tag, so there is nothing to stand in for it. */
			ph7_context_throw_error_format(ud->pCtx,PH7_CTX_WARNING,
				pFirst ? "Class '%.*s' is not an enum" : "Class '%.*s' not found",(int)nCls,zBody);
			return 0;
		}
	}
	pAttr = PH7_ClassExtractConstant(pClass,&zBody[nCls+1],nLen - nCls - 1);
	if( pAttr == 0 || (pAttr->iFlags & PH7_CLASS_ATTR_ENUMCASE) == 0 ){
		ph7_context_throw_error_format(ud->pCtx,PH7_CTX_WARNING,
			pAttr ? "%.*s::%.*s is not an enum case" : "Undefined constant %.*s::%.*s",
			(int)nCls,zBody,(int)(nLen - nCls - 1),&zBody[nCls+1]);
		if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
		return 0;
	}
	if( PH7_VmMaterializeClassConst(ud->pVm,pClass,pAttr) != SXRET_OK ){
		ud->exc = 1;
		return 0;
	}
	pSlot = (ph7_value *)PH7_MemObjAt(&ud->pVm->aMemObj,pAttr->nIdx);
	if( pSlot == 0 ){ return 0; }
	pOut = ph7_context_new_scalar(ud->pCtx);
	if( pOut ){ PH7_MemObjStore(pSlot,pOut); } /* retains the singleton */
	return pOut;
}
/*
 * Parse one value. Wrapped by VmUnserializeValue() so every failure records WHERE
 * it began: php reports the offset of the token it could not match, not the byte
 * its parser happened to stop on (`unserialize("i:1")` is "offset 0", the start of
 * the unterminated `i:` token, and a short array is the offset of the element it
 * went looking for). The first — innermost — failure to unwind wins, which is the
 * one php names.
 */
static ph7_value * VmUnserializeValueBody(unserialize_data *ud,sxu32 nMe);
static ph7_value * VmUnserializeValue(unserialize_data *ud,sxu32 nMe)
{
	const char *zStart = ud->zCur;
	ph7_value *pOut = VmUnserializeValueBody(ud,nMe);
	if( pOut == 0 && ud->zErr == 0 && !ud->exc ){
		ud->zErr = zStart;
	}
	return pOut;
}
static ph7_value * VmUnserializeValueBody(unserialize_data *ud,sxu32 nMe)
{
	ph7_value *pOut;
	char c;
	if( ud->depth > ud->maxDepth ){
		/* php reports the limit once, names the knob, then falls through to the
		 * generic "Error at offset" failure -- so latch it and keep unwinding. */
		if( !ud->depthErr ){
			ud->depthErr = 1;
			ph7_context_throw_error_format(ud->pCtx,PH7_CTX_WARNING,
				"Maximum depth of %d exceeded. The depth limit can be changed using "
				"the max_depth unserialize() option or the unserialize_max_depth ini setting",
				ud->maxDepth);
		}
		return 0;
	}
	if( ud->zCur >= ud->zEnd ){ return 0; }
	c = ud->zCur[0];
	switch( c ){
	case 'N': /* N; */
		if( ud->zCur+2 > ud->zEnd || ud->zCur[1] != ';' ){ return 0; }
		ud->zCur += 2;
		pOut = ph7_context_new_scalar(ud->pCtx);
		if( pOut ){ ph7_value_null(pOut); }
		return pOut;
	case 'b': /* b:0; / b:1; */
		if( ud->zCur+4 > ud->zEnd || ud->zCur[1] != ':'
		    || (ud->zCur[2] != '0' && ud->zCur[2] != '1') || ud->zCur[3] != ';' ){ return 0; }
		pOut = ph7_context_new_scalar(ud->pCtx);
		if( pOut ){ ph7_value_bool(pOut, ud->zCur[2]=='1'); }
		ud->zCur += 4;
		return pOut;
	case 'i': { /* i:<int>; */
		ph7_int64 v;
		int ovf = 0;
		if( !VmUnExpect(ud,'i') || !VmUnExpect(ud,':') ){ return 0; }
		if( !VmUnParseInt64(ud,&v,&ovf) || !VmUnExpect(ud,';') ){ return 0; }
		if( ovf ){
			/* php reports the clamp and keeps the saturated value, once per TOKEN --
			 * so an array of out-of-range integers warns once per element. Reported
			 * only after the token parses: a malformed one (`i:99...9X`) is php's
			 * "Error at offset" and nothing else. */
			ph7_context_throw_error_format(ud->pCtx,PH7_CTX_WARNING,
				"Numerical result out of range");
		}
		pOut = ph7_context_new_scalar(ud->pCtx);
		if( pOut ){ ph7_value_int64(pOut,v); }
		return pOut;
	}
	case 'd': { /* d:<float>; */
		/* php's lexer: "INF", "-INF", "NAN" exactly, or [+-]? then digits with
		 * at most one '.', then an optional COMPLETE exponent [eE][+-]?digits.
		 * Anything else -- a hex or `inf` spelling, a blank, an underscore, a
		 * dangling `e` -- is no token at all, and php's error offset is where
		 * the `d` stands. strtod() reads the accepted spelling: it is the
		 * correctly-rounded inverse of the repr VmSerializeReal emits, and is
		 * handed the source itself, so no mantissa is cut short (serialize_
		 * precision=100 writes ~100 digits). */
		const char *zTok = ud->zCur;
		const char *zStart,*z;
		double d = 0;
		int bOk = 0;
		if( !VmUnExpect(ud,'d') || !VmUnExpect(ud,':') ){ return 0; }
		zStart = z = ud->zCur;
		if( ud->zEnd - z >= 4 && SyMemcmp(z,"INF;",4) == 0 ){
			d = PH7_INF_VALUE(); z += 3; bOk = 1;
		}else if( ud->zEnd - z >= 5 && SyMemcmp(z,"-INF;",5) == 0 ){
			d = -PH7_INF_VALUE(); z += 4; bOk = 1;
		}else if( ud->zEnd - z >= 4 && SyMemcmp(z,"NAN;",4) == 0 ){
			d = PH7_NAN_VALUE(); z += 3; bOk = 1;
		}else{
			int nInt = 0,nFrac = 0,bDot = 0;
			if( z < ud->zEnd && (z[0] == '+' || z[0] == '-') ){ z++; }
			while( z < ud->zEnd && z[0] >= '0' && z[0] <= '9' ){ z++; nInt++; }
			if( z < ud->zEnd && z[0] == '.' ){
				bDot = 1;
				z++;
				while( z < ud->zEnd && z[0] >= '0' && z[0] <= '9' ){ z++; nFrac++; }
			}
			bOk = bDot ? (nInt + nFrac > 0) : (nInt > 0);
			if( bOk && z < ud->zEnd && (z[0] == 'e' || z[0] == 'E') ){
				int nExp = 0;
				z++;
				if( z < ud->zEnd && (z[0] == '+' || z[0] == '-') ){ z++; }
				while( z < ud->zEnd && z[0] >= '0' && z[0] <= '9' ){ z++; nExp++; }
				bOk = nExp > 0;
			}
			if( bOk ){
				d = strtod(zStart,0);
			}
		}
		if( !bOk || z >= ud->zEnd || z[0] != ';' ){
			if( ud->zErr == 0 ){ ud->zErr = zTok; }
			return 0;
		}
		ud->zCur = z + 1; /* skip ';' */
		pOut = ph7_context_new_scalar(ud->pCtx);
		if( pOut ){ ph7_value_double(pOut,d); }
		return pOut;
	}
	case 's': { /* s:<len>:"..."; */
		const char *zStr; int nStr;
		if( !VmUnParseString(ud,&zStr,&nStr) ){ return 0; }
		pOut = ph7_context_new_scalar(ud->pCtx);
		if( pOut ){ ph7_value_string(pOut,zStr,nStr); }
		return pOut;
	}
	case 'a':
		return VmUnserializeArray(ud,nMe);
	case 'O':
	case 'C':
		return VmUnserializeObject(ud,nMe);
	case 'E':
		return VmUnserializeEnumCase(ud);
	case 'r': { /* r:<n>; — the object written under that number */
		VmUnRef *pRec;
		sxu32 nId;
		if( !VmUnParseRefToken(ud,'r',&nId) ){ return 0; }
		pRec = VmUnRefAt(ud,nId);
		if( pRec == 0 || pRec->pVal == 0 || !ph7_value_is_object(pRec->pVal) ){
			/* php refuses an `r:` that does not name an object — including one
			 * naming the value being read (`r:1;` on its own). */
			if( ud->zErr == 0 ){ ud->zErr = ud->zCur; }
			return 0;
		}
		pOut = ph7_context_new_scalar(ud->pCtx);
		if( pOut ){ PH7_MemObjStore(pRec->pVal,pOut); } /* the SAME instance */
		return pOut;
	}
	case 'R': {
		/* A reference back-reference is a BIND, not a value: it needs the slot it
		 * is landing in, so every container parses its own (VmUnPeekBackRef). One
		 * reaching here is the OUTERMOST value, which nothing holds — php's
		 * `rval_ref == rval` refusal, blamed past the token it did read. */
		sxu32 nId;
		if( VmUnParseRefToken(ud,'R',&nId) ){
			if( ud->bShared && nMe != SXU32_HIGH && nMe == SySetUsed(&ud->aRef) && nId != nMe ){
				/* ...unless this call continues an outer one's table: then an
				 * earlier value is named, and the answer is that value. An `R:`
				 * takes no number of its own (php pushes none for it). */
				VmUnRef *pRec = VmUnRefAt(ud,nId);
				ph7_value *pSrc = 0;
				if( pRec ){
					pSrc = pRec->nSlot != SXU32_HIGH
						? (ph7_value *)PH7_MemObjAt(&ud->pVm->aMemObj,pRec->nSlot) : pRec->pVal;
				}
				if( pSrc ){
					(void)SySetPop(&ud->aRef);
					pOut = ph7_context_new_scalar(ud->pCtx);
					if( pOut ){ PH7_MemObjStore(pSrc,pOut); }
					return pOut;
				}
			}
			if( ud->zErr == 0 ){
				ud->zErr = ud->zCur;
			}
		}
		return 0;
	}
	default:
		return 0;
	}
}
/*
 * php's "X given" name for an option value.
 *
 * VmValueGivenName() answers through ph7_type_name(), which reports a WHOLE REAL
 * (2.0) as `int` because PHL caches the integer form in the same slot (the recorded
 * dual-flag model, and why ph7_value_is_int() is lenient). The option checks need
 * php's DECLARED type, so a real is named `float` whatever it caches — and the
 * int check below tests MEMOBJ_REAL first for the same reason.
 */
static const char * VmUnserializeOptionType(ph7_value *pVal, char *zBuf, sxu32 nBuf)
{
	if( ph7_value_is_float(pVal) ){
		return "float";
	}
	return VmValueGivenName(pVal,zBuf,nBuf);
}
/* The "allowed_classes" walk: php's checks per member, and the names it keeps. */
typedef struct class_list_ctx class_list_ctx;
struct class_list_ctx
{
	ph7_context *pCtx;
	ph7_value *pNames;   /* the names, as strings: what the parse matches against */
};
/* zend_is_valid_class_name(): 0-9 a-z A-Z _ \ and every byte from 0x80 */
static int VmUnserializeValidClassName(const char *z,int n)
{
	int i;
	for( i = 0 ; i < n ; ++i ){
		unsigned char c = (unsigned char)z[i];
		if( !((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
		 || c == '_' || c == '\\' || c >= 0x80) ){
			return 0;
		}
	}
	return 1;
}
/*
 * One member of an "allowed_classes" list, php's way: a string, or an object
 * cast to one (a Stringable works, any other is the cast's own Error), whose
 * every byte a class name may hold -- else a ValueError quoting it. Anything
 * else is the TypeError naming its type. The names are collected as strings,
 * so the parse never casts the caller's array (or calls a __toString() again).
 */
static int VmUnserializeClassListWalker(ph7_value *pKey, ph7_value *pData, void *pUserData)
{
	class_list_ctx *pList = (class_list_ctx *)pUserData;
	ph7_context *pCtx = pList->pCtx;
	char zGiven[64];
	ph7_value sName;
	const char *zName;
	int nName, nShow;
	SXUNUSED(pKey);
	if( !ph7_value_is_string(pData) && !ph7_value_is_object(pData) ){
		PH7_VmThrowException(pCtx,"TypeError",
			"unserialize(): Option \"allowed_classes\" must be an array of class names, "
			"%s given",VmUnserializeOptionType(pData,zGiven,sizeof(zGiven)));
		return SXERR_ABORT;
	}
	PH7_MemObjInit(pCtx->pVm,&sName);
	PH7_MemObjStore(pData,&sName);
	if( PH7_MemObjToStringUV(&sName) != SXRET_OK ){
		PH7_MemObjRelease(&sName);
		return SXERR_ABORT;   /* the cast threw */
	}
	zName = ph7_value_to_string(&sName,&nName);
	if( !VmUnserializeValidClassName(zName,nName) ){
		/* php quotes it with %s: up to the first NUL */
		for( nShow = 0 ; nShow < nName && zName[nShow] != 0 ; ++nShow ){}
		PH7_VmThrowException(pCtx,"ValueError",
			"unserialize(): Option \"allowed_classes\" must be an array of class names, "
			"\"%.*s\" given",nShow,zName);
		PH7_MemObjRelease(&sName);
		return SXERR_ABORT;
	}
	ph7_array_add_elem(pList->pNames,0,&sName);
	PH7_MemObjRelease(&sName);
	return PH7_OK;
}
/*
 * Validate unserialize()'s $options array, php's way.
 *
 * php checks the option map BEFORE parsing a single byte of $data, and the two
 * options it knows have distinct shapes: "allowed_classes" is `array|bool` and,
 * when it is an array, every element must be a class-name STRING; "max_depth" is
 * a non-negative `int`. Any other key is ignored, with no diagnostic. PHL used to
 * ignore the whole array, so a mistyped option silently did nothing at all.
 *
 * On success *piMaxDepth carries the effective depth limit, and the allowed-class
 * spec comes back through *pbAllowAll / *ppAllowedList. The list pointer aliases
 * the $options ARGUMENT's own element rather than a copy: the argument slot holds
 * its own reference for the whole builtin call and no userland name reaches that
 * copy, so a __wakeup() that rewrites (or unsets) the caller's array mid-parse
 * cannot move or free what this walks — php snapshots for the same reason.
 */
static sxi32 VmUnserializeCheckOptions(
	ph7_context *pCtx,      /* Call context (for the throw) */
	ph7_value *pOptions,    /* The $options array */
	int *piMaxDepth,        /* OUT: effective max_depth */
	int *pbAllowAll,        /* OUT: allowed_classes was absent or true */
	ph7_value **ppAllowedList /* OUT: the allowed_classes LIST, when one was given */
	)
{
	char zGiven[64];
	ph7_value *pOpt;
	pOpt = ph7_array_fetch(pOptions,"allowed_classes",sizeof("allowed_classes")-1);
	if( pOpt ){
		if( ph7_value_is_array(pOpt) ){
			class_list_ctx sList;
			sList.pCtx = pCtx;
			sList.pNames = ph7_context_new_array(pCtx);
			if( sList.pNames == 0 ){
				return PH7_ContextMemoryError(pCtx);
			}
			if( ph7_array_walk(pOpt,VmUnserializeClassListWalker,&sList) != PH7_OK ){
				return PH7_EXCEPTION; /* the walker already threw */
			}
			*ppAllowedList = sList.pNames;
		}else if( !ph7_value_is_bool(pOpt) ){
			return PH7_VmThrowException(pCtx,"TypeError",
				"unserialize(): Option \"allowed_classes\" must be of type array|bool, "
				"%s given",VmUnserializeOptionType(pOpt,zGiven,sizeof(zGiven)));
		}else{
			*pbAllowAll = ph7_value_to_bool(pOpt) != 0;
		}
	}
	pOpt = ph7_array_fetch(pOptions,"max_depth",sizeof("max_depth")-1);
	if( pOpt ){
		ph7_int64 iVal;
		if( ph7_value_is_float(pOpt) || !ph7_value_is_int(pOpt) ){
			return PH7_VmThrowException(pCtx,"TypeError",
				"unserialize(): Option \"max_depth\" must be of type int, %s given",
				VmUnserializeOptionType(pOpt,zGiven,sizeof(zGiven)));
		}
		iVal = ph7_value_to_int64(pOpt);
		if( iVal < 0 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"unserialize(): Option \"max_depth\" must be greater than or equal to 0");
		}
		/* php reads max_depth == 0 as UNLIMITED (the unserialize_max_depth ini
		 * uses the same convention), so it falls back to PHL's own recursion
		 * guard rather than rejecting everything nested — this parser is
		 * recursive-descent and cannot actually run unbounded. Anything above
		 * that guard is likewise capped by it. */
		if( iVal == 0 || iVal > (ph7_int64)SERIALIZE_MAX_DEPTH ){
			*piMaxDepth = SERIALIZE_MAX_DEPTH;
		}else{
			*piMaxDepth = (int)iVal;
		}
	}
	return PH7_OK;
}
/*
 * Unserialize ONE value from a buffer and report how many bytes it took --
 * php's php_var_unserialize(&p, ...) with the cursor left where the value ended.
 *
 * A legacy Serializable payload is a SEQUENCE of serialized values with one-byte
 * separators between them (SplObjectStorage writes `x:<count>;<obj>,<inf>;…m:<members>`),
 * and only the parser knows where each value stops -- scanning for the next ';'
 * works for a scalar and cuts an object payload in half. Nothing here writes to
 * pCtx->pRet, so a caller can run it in a loop without rule 54's reset dance.
 *
 * Answers SXRET_OK with *pnRead set, SXERR_SYNTAX on a malformed value, or
 * PH7_EXCEPTION when a __wakeup()/__unserialize() threw. Nothing is reported:
 * the caller words php's own diagnostic. *pnRead is set EITHER WAY -- on failure
 * it is where the parser gave up, which is the offset php's own message carries.
 */
PH7_PRIVATE sxi32 PH7_VmUnserializeOne(ph7_context *pCtx,const char *zIn,int nByte,int *pnRead,ph7_value *pOut)
{
	return PH7_VmUnserializeOneAt(pCtx,zIn,nByte,pnRead,pOut,0,0);
}
/*
 * The same, for the second and later values of a legacy payload php reads with ONE
 * var_hash (ArrayObject's `x:<flags><storage>;m:<members>`): nPre numbers are taken
 * before this value, as the earlier parts took them, so its back-references count
 * from where php's do. An earlier part's values cannot be named across the boundary
 * (each part is read on its own), and such a reference is refused like any bad one.
 * *pnUsed, when given, answers how many numbers the payload has used after it.
 */
PH7_PRIVATE sxi32 PH7_VmUnserializeOneAt(ph7_context *pCtx,const char *zIn,int nByte,int *pnRead,
	ph7_value *pOut,sxu32 nPre,sxu32 *pnUsed)
{
	unserialize_data ud;
	ph7_value *pVal;
	sxu32 n;
	if( pnRead ){
		*pnRead = 0;
	}
	if( nByte < 1 ){
		return SXERR_SYNTAX;
	}
	ud.pVm = pCtx->pVm;
	ud.pCtx = pCtx;
	ud.zCur = zIn;
	ud.zEnd = &zIn[nByte];
	ud.depth = 0;
	ud.maxDepth = SERIALIZE_MAX_DEPTH;
	ud.depthErr = 0;
	ud.zErr = 0;
	ud.shortErr = 0;
	ud.exc = 0;
	ud.allowAll = 1;
	ud.pAllowedList = 0;
	ud.pDelayed = 0;   /* a nested reader wakes each object as it completes */
	ud.bShared = 0;
	ud.pKeep = 0;
	if( pCtx->pVm->pUnserializeOuter ){
		/* read on behalf of an unserialize() in progress (ArrayObject's or
		 * SplObjectStorage's payload): php's nested read shares that call's
		 * context, so its allowed_classes and max_depth hold here too */
		unserialize_data *pOuter = (unserialize_data *)pCtx->pVm->pUnserializeOuter;
		ud.allowAll = pOuter->allowAll;
		ud.pAllowedList = pOuter->pAllowedList;
		ud.maxDepth = pOuter->maxDepth;
	}
	SySetInit(&ud.aRef,&pCtx->pVm->sAllocator,sizeof(VmUnRef));
	for( n = 0 ; n < nPre ; n++ ){
		VmUnRefReserve(&ud);
	}
	pVal = VmUnserializeValue(&ud,VmUnRefReserve(&ud));
	if( pnUsed ){
		*pnUsed = SySetUsed(&ud.aRef);
	}
	SySetRelease(&ud.aRef);
	if( ud.exc ){
		return PH7_EXCEPTION;
	}
	if( pVal == 0 && ud.shortErr ){
		/* php's PARSER says this itself, for whichever caller is reading
		 * (ArrayObject::unserialize(), SplObjectStorage::unserialize(), ...) */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Unexpected end of serialized data");
	}
	if( pnRead ){
		*pnRead = (int)((pVal == 0 && ud.zErr ? ud.zErr : ud.zCur) - zIn);
	}
	if( pVal == 0 ){
		return SXERR_SYNTAX;
	}
	if( pOut ){
		PH7_MemObjStore(pVal,pOut);
	}
	ph7_context_release_value(pCtx,pVal);
	return SXRET_OK;
}
/*
 * php's session decoder reads every variable with ONE var_hash, so a later
 * variable's `R:n` / `r:n` may name a value an earlier one put down. Between
 * Begin and End, PH7_VmUnserializeEntry() numbers into that shared table.
 */
typedef struct ph7_unser_share ph7_unser_share;
struct ph7_unser_share
{
	SySet aRef;
};
PH7_PRIVATE void PH7_VmUnserShareBegin(ph7_vm *pVm)
{
	ph7_unser_share *pSh = (ph7_unser_share *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(ph7_unser_share));
	if( pSh == 0 ){
		return;
	}
	SySetInit(&pSh->aRef,&pVm->sAllocator,sizeof(VmUnRef));
	pVm->pUnserShare = pSh;
}
PH7_PRIVATE void PH7_VmUnserShareEnd(ph7_vm *pVm)
{
	ph7_unser_share *pSh = (ph7_unser_share *)pVm->pUnserShare;
	if( pSh ){
		SySetRelease(&pSh->aRef);
		SyMemBackendFree(&pVm->sAllocator,pSh);
		pVm->pUnserShare = 0;
	}
}
/*
 * One session variable: the value at zIn becomes pArray's entry under the RAW
 * key zKey (php keeps "5" a string key here), parsed as a map entry is -- so
 * the variable takes a number of its own, and a top-level `R:n` binds the
 * entry to the slot it names instead of being refused as an outermost value.
 * Answers like PH7_VmUnserializeOne().
 */
PH7_PRIVATE sxi32 PH7_VmUnserializeEntry(ph7_context *pCtx,const char *zIn,int nByte,int *pnRead,
	ph7_value *pArray,const char *zKey,sxu32 nKey)
{
	ph7_unser_share *pSh = (ph7_unser_share *)pCtx->pVm->pUnserShare;
	ph7_hashmap *pMap = (ph7_hashmap *)pArray->x.pOther;
	ph7_hashmap_node *pNode = 0;
	unserialize_data ud;
	int bOk = 0;
	if( pnRead ){
		*pnRead = 0;
	}
	if( nByte < 1 || (pArray->iFlags & MEMOBJ_HASHMAP) == 0 ){
		return SXERR_SYNTAX;
	}
	ud.pVm = pCtx->pVm;
	ud.pCtx = pCtx;
	ud.zCur = zIn;
	ud.zEnd = &zIn[nByte];
	ud.depth = 0;
	ud.maxDepth = SERIALIZE_MAX_DEPTH;
	ud.depthErr = 0;
	ud.zErr = 0;
	ud.shortErr = 0;
	ud.exc = 0;
	ud.allowAll = 1;
	ud.pAllowedList = 0;
	ud.pDelayed = 0;
	ud.bShared = 0;
	ud.pKeep = 0;
	if( pSh ){
		ud.aRef = pSh->aRef;
	}else{
		SySetInit(&ud.aRef,&pCtx->pVm->sAllocator,sizeof(VmUnRef));
	}
	if( VmUnPeekBackRef(&ud) ){
		sxu32 nTarget, nSelf = SXU32_HIGH;
		if( HashmapLookupBlobKey(pMap,zKey,nKey,&pNode) == SXRET_OK && pNode ){
			nSelf = pNode->nValIdx;
		}
		if( VmUnParseBackRef(&ud,nSelf,&nTarget) ){
			ph7_value sKey;
			SyString sStr;
			SyStringInitFromBuf(&sStr,zKey,nKey);
			PH7_MemObjInitFromString(ud.pVm,&sKey,&sStr);
			bOk = PH7_HashmapInsertByRef(pMap,&sKey,nTarget) == SXRET_OK;
			PH7_MemObjRelease(&sKey);
		}
	}else{
		sxu32 nMe = VmUnRefReserve(&ud);
		ph7_value sNull;
		PH7_MemObjInit(ud.pVm,&sNull);
		PH7_HashmapInsertRawKey(pMap,zKey,nKey,&sNull);
		PH7_MemObjRelease(&sNull);
		if( HashmapLookupBlobKey(pMap,zKey,nKey,&pNode) == SXRET_OK && pNode ){
			sxu32 nSlot = pNode->nValIdx;
			ph7_value *pVal;
			VmUnRefBind(&ud,nMe,nSlot,(ph7_value *)PH7_MemObjAt(&ud.pVm->aMemObj,nSlot),0);
			pVal = VmUnserializeValue(&ud,nMe);
			if( pVal ){
				ph7_value *pSlot = (ph7_value *)PH7_MemObjAt(&ud.pVm->aMemObj,nSlot);
				if( pSlot ){
					PH7_MemObjStore(pVal,pSlot);
					/* a later variable's r:/R: must find the STORED value, not
					 * the temporary the parse handed back (released next) */
					VmUnRefBind(&ud,nMe,nSlot,pSlot,0);
				}
				ph7_context_release_value(pCtx,pVal);
				bOk = 1;
			}
		}
	}
	if( pSh ){
		pSh->aRef = ud.aRef;
	}else{
		SySetRelease(&ud.aRef);
	}
	if( ud.exc ){
		return PH7_EXCEPTION;
	}
	if( !bOk && ud.shortErr ){
		/* (the parser's own warning: session_decode() names it too) */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Unexpected end of serialized data");
	}
	if( pnRead ){
		*pnRead = (int)((!bOk && ud.zErr ? ud.zErr : ud.zCur) - zIn);
	}
	return bOk ? SXRET_OK : SXERR_SYNTAX;
}
/*
 * php's var_destroy(): the queued __unserialize()/__wakeup() calls, in order.
 * The first that throws (or bFailed, when the parse itself threw) ends them;
 * that object and every one not yet called are marked as already destructed,
 * so php runs no __destruct for an object it never woke. Each entry's own
 * reference is released after its turn. Answers the throw's status, if any.
 */
static sxi32 VmUnRunDelayed(ph7_context *pCtx,SySet *pSet,int bFailed)
{
	ph7_vm *pVm = pCtx->pVm;
	VmUnDelayed *aEntry = (VmUnDelayed *)SySetBasePtr(pSet);
	sxu32 i, n = SySetUsed(pSet);
	sxi32 rcOut = SXRET_OK;
	ph7_class_instance *pThrown = 0;
	for( i = 0 ; i < n ; ++i ){
		VmUnDelayed *pE = &aEntry[i];
		if( !bFailed ){
			ph7_value sRes;
			sxi32 rc;
			sxi32 nBrcIn = pVm->nBoundaryRc;
			sxu32 nFenceIn = pVm->nThrowFence;
			ph7_class_instance *pExcIn = pVm->pFencedExc;
			/* FENCED: php's exception unwinds out of unserialize() only after
			 * the rest of the queue is skipped and the returned value is freed,
			 * so a catch around the call runs after that -- not at the throw */
			pVm->pFencedExc = 0;
			pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
			PH7_MemObjInit(pVm,&sRes);
			rc = PH7_VmCallMagicMethod(pVm,pE->pThis,pE->pMethod,&sRes,
				pE->pArr ? 1 : 0,pE->pArr ? &pE->pArr : 0);
			PH7_MemObjRelease(&sRes);
			pVm->nThrowFence = nFenceIn;
			pThrown = pVm->pFencedExc;
			pVm->pFencedExc = pExcIn;
			if( pThrown ){
				pVm->nBoundaryRc = nBrcIn; /* nothing was caught in place */
				rc = PH7_EXCEPTION;
			}
			if( rc == PH7_EXCEPTION || rc == PH7_ABORT ){
				bFailed = 1;
				rcOut = rc;
				pE->pThis->iFlags |= CLASS_INSTANCE_DTOR_CALLED;
			}
		}else{
			pE->pThis->iFlags |= CLASS_INSTANCE_DTOR_CALLED;
		}
		if( pE->pArr ){
			ph7_context_release_value(pCtx,pE->pArr);
		}
		PH7_ClassInstanceUnref(pE->pThis);
	}
	SySetRelease(pSet);
	if( pThrown ){
		/* the value being returned goes first, as php's unwinding frees it */
		ph7_result_null(pCtx);
		rcOut = PH7_VmThrowInstance(pCtx,pThrown);   /* consumes the reference */
	}
	return rcOut;
}
/*
 * The nested half of unserialize(): a value read on behalf of an outer call
 * keeps the numbers it took. On a failure they name nothing any more; on success
 * every value the table names for this read is copied into a value slot of its
 * own that lives until the outermost call ends (the caller may take the answer
 * apart), and the table names that copy.
 */
static void VmUnKeepNested(ph7_context *pCtx,unserialize_data *pUd,sxu32 nRefIn,sxu32 nMe,ph7_value *pVal)
{
	sxu32 k;
	if( pVal == 0 || pUd->exc ){
		/* php keeps the numbers a failed call took -- what the payload
		 * reads next is numbered after them -- but they name nothing
		 * any more: a back-reference to one is refused */
		for( k = nRefIn + 1 ; k <= SySetUsed(&pUd->aRef) ; ++k ){
			VmUnRef *pRec = VmUnRefAt(pUd,k);
			if( pRec ){
				pRec->nSlot = SXU32_HIGH;
				pRec->pVal = 0;
				pRec->pAttr = 0;
			}
		}
	}else if( nMe != SXU32_HIGH && nMe <= SySetUsed(&pUd->aRef) ){
		/* The answer is released when this call returns, and every value
		 * INSIDE it the table names points into the answer's storage, which
		 * the caller is free to take apart (`list($this->p) =
		 * unserialize($s)`) -- so each is copied into a value slot of its
		 * own that lives until the outermost call ends, and the table names
		 * that. An `R:` binds to the slot; an object stays the SAME
		 * instance in its copy. A property keeps its own record: its object
		 * is held by the copy of the object's. */
		for( k = nRefIn + 1 ; k <= SySetUsed(&pUd->aRef) ; ++k ){
			VmUnRef *pRec = VmUnRefAt(pUd,k);
			ph7_value *pSrc,*pSlot;
			sxu32 nIdx;
			if( pRec == 0 || (k != nMe && pRec->pAttr != 0) ){
				continue;
			}
			pSrc = k == nMe ? pVal : pRec->nSlot != SXU32_HIGH
				? (ph7_value *)PH7_MemObjAt(&pCtx->pVm->aMemObj,pRec->nSlot) : pRec->pVal;
			if( pSrc == 0 ){
				continue;
			}
			pSlot = VmReserveMemObj(pCtx->pVm,&nIdx);
			if( pSlot == 0 ){
				continue;
			}
			PH7_MemObjInit(pCtx->pVm,pSlot);
			PH7_MemObjStore(pSrc,pSlot);
			pSlot->nIdx = nIdx;
			SySetPut(pUd->pKeep,(const void *)&nIdx);
			pRec->nSlot = nIdx;
			pRec->pVal = pSlot;
			pRec->pAttr = 0;
		}
	}
}
/*
 * One value of a legacy Serializable payload, read while an unserialize() is
 * suspended in that object's unserialize() method: php's nested reads CONTINUE the
 * outer call's var_hash, so the value takes the outer's next numbers, its
 * back-references may name what the outer payload put down (a `C:` payload whose
 * `R:3` is the inner flags), and its wakeups join the outer queue. Answers like
 * PH7_VmUnserializeOne(); only meaningful with pVm->pUnserializeOuter set.
 */
PH7_PRIVATE sxi32 PH7_VmUnserializeNestedOne(ph7_context *pCtx,const char *zIn,int nByte,int *pnRead,
	ph7_value *pOut)
{
	unserialize_data *pOuter = (unserialize_data *)pCtx->pVm->pUnserializeOuter;
	unserialize_data ud;
	ph7_value *pVal;
	sxu32 nRefIn,nMe;
	if( pnRead ){
		*pnRead = 0;
	}
	if( pOuter == 0 ){
		return PH7_VmUnserializeOne(pCtx,zIn,nByte,pnRead,pOut);
	}
	if( nByte < 1 ){
		return SXERR_SYNTAX;
	}
	ud.pVm = pCtx->pVm;
	ud.pCtx = pCtx;
	ud.zCur = zIn;
	ud.zEnd = &zIn[nByte];
	ud.depth = pOuter->depth;
	ud.maxDepth = pOuter->maxDepth;
	ud.depthErr = 0;
	ud.zErr = 0;
	ud.shortErr = 0;
	ud.exc = 0;
	ud.allowAll = pOuter->allowAll;
	ud.pAllowedList = pOuter->pAllowedList;
	ud.aRef = pOuter->aRef;
	ud.pDelayed = pOuter->pDelayed;
	ud.pKeep = pOuter->pKeep;
	ud.bShared = 1;
	nRefIn = SySetUsed(&ud.aRef);
	pCtx->pVm->pUnserializeOuter = (void *)&ud;
	nMe = VmUnRefReserve(&ud);
	pVal = VmUnserializeValue(&ud,nMe);
	pCtx->pVm->pUnserializeOuter = (void *)pOuter;
	VmUnKeepNested(pCtx,&ud,nRefIn,nMe,pVal);
	pOuter->aRef = ud.aRef; /* (the set may have grown) */
	if( ud.exc ){
		return PH7_EXCEPTION;
	}
	if( pVal == 0 && ud.shortErr ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Unexpected end of serialized data");
	}
	if( pnRead ){
		*pnRead = (int)((pVal == 0 && ud.zErr ? ud.zErr : ud.zCur) - zIn);
	}
	if( pVal == 0 ){
		return SXERR_SYNTAX;
	}
	if( pOut ){
		PH7_MemObjStore(pVal,pOut);
	}
	ph7_context_release_value(pCtx,pVal);
	return SXRET_OK;
}
/*
 * mixed unserialize(string $str)
 *  Create a PHP value from a stored representation. Returns false on failure.
 */
PH7_PRIVATE int vm_builtin_unserialize(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	unserialize_data ud;
	unserialize_data *pOuter;
	SySet sDelayed;
	SySet sKeep;
	sxu32 nRefIn = 0;
	sxu32 nTopSlot = SXU32_HIGH;   /* the outermost value's kept slot, if bound */
	const char *zIn;
	int nByte;
	int iMaxDepth = SERIALIZE_MAX_DEPTH;
	int bAllowAll = 1;
	ph7_value *pAllowedList = 0;
	ph7_value *pVal;
	if( nArg < 1 || !ph7_value_is_string(apArg[0]) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* No max_depth option: the unserialize_max_depth ini is php's default for it
	 * (0 = unlimited, capped by the recursive parser's own guard either way). */
	{
		ph7_int64 iIniDepth = PH7_VmIniGetInt(pCtx->pVm,"unserialize_max_depth",
			(sxi64)SERIALIZE_MAX_DEPTH);
		if( iIniDepth > 0 && iIniDepth < (ph7_int64)SERIALIZE_MAX_DEPTH ){
			iMaxDepth = (int)iIniDepth;
		}
	}
	/* php validates $options before touching $data — so a bad option throws even
	 * for input that would not have parsed anyway. */
	if( nArg > 1 && ph7_value_is_array(apArg[1]) ){
		sxi32 rc = VmUnserializeCheckOptions(pCtx,apArg[1],&iMaxDepth,&bAllowAll,&pAllowedList);
		if( rc != PH7_OK ){
			return rc;
		}
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	if( nByte < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ud.pVm = pCtx->pVm;
	ud.pCtx = pCtx;
	ud.zCur = zIn;
	ud.zEnd = &zIn[nByte];
	ud.depth = 0;
	ud.maxDepth = iMaxDepth;
	ud.depthErr = 0;
	ud.zErr = 0;
	ud.shortErr = 0;
	ud.exc = 0;
	ud.allowAll = bAllowAll;
	ud.pAllowedList = pAllowedList;
	ud.bShared = 0;
	SySetInit(&sDelayed,&pCtx->pVm->sAllocator,sizeof(VmUnDelayed));
	SySetInit(&sKeep,&pCtx->pVm->sAllocator,sizeof(sxu32));
	pOuter = (unserialize_data *)pCtx->pVm->pUnserializeOuter;
	if( pOuter ){
		/* Called while another unserialize() is suspended in a Serializable's
		 * unserialize() method: php's BG(unserialize).level is above zero and
		 * no serialize_lock is held, so this call CONTINUES that one's
		 * var_hash -- its values take the next numbers, an `R:`/`r:` here may
		 * name one the outer payload put down, and its wakeups join the outer
		 * queue, run when the outermost call ends. */
		ud.aRef = pOuter->aRef;
		ud.pDelayed = pOuter->pDelayed;
		ud.pKeep = pOuter->pKeep;
		ud.bShared = 1;
		/* ...and its depth count and options, unless this call's own options
		 * override them: a max_depth of its own restarts the count at zero */
		if( !(nArg > 1 && ph7_value_is_array(apArg[1])
		   && ph7_array_fetch(apArg[1],"max_depth",-1) != 0) ){
			ud.maxDepth = pOuter->maxDepth;
			ud.depth = pOuter->depth;
		}
		if( !(nArg > 1 && ph7_value_is_array(apArg[1])
		   && ph7_array_fetch(apArg[1],"allowed_classes",-1) != 0) ){
			ud.allowAll = pOuter->allowAll;
			ud.pAllowedList = pOuter->pAllowedList;
		}
		nRefIn = SySetUsed(&ud.aRef);
	}else{
		SySetInit(&ud.aRef,&pCtx->pVm->sAllocator,sizeof(VmUnRef));
		ud.pDelayed = &sDelayed;
		ud.pKeep = &sKeep;
	}
	{
		void *pOuterIn = pCtx->pVm->pUnserializeOuter;
		sxu32 nMe;
		pCtx->pVm->pUnserializeOuter = (void *)&ud;
		nMe = VmUnRefReserve(&ud);
		pVal = VmUnserializeValue(&ud,nMe);
		pCtx->pVm->pUnserializeOuter = pOuterIn;
		if( pOuter ){
			VmUnKeepNested(pCtx,&ud,nRefIn,nMe,pVal);
		}else if( pVal ){
			/* the outermost value's kept slot, if an `R:` bound something to it:
			 * php's answer is that REFERENCE, unwrapped after the wakeups run */
			VmUnRef *pTop = VmUnRefAt(&ud,nMe);
			if( pTop ){
				nTopSlot = pTop->nSlot;
				if( nTopSlot != SXU32_HIGH ){
					/* held for the answer: a wakeup unsetting the bound property
					 * breaks ITS reference, not the value php returns */
					VmPinMemObjSlotCounted(pCtx->pVm,nTopSlot);
				}
			}
		}
	}
	if( pOuter ){
		pOuter->aRef = ud.aRef; /* (the set may have grown) */
	}else{
		SySetRelease(&ud.aRef);
		{
			sxu32 *aKeep = (sxu32 *)SySetBasePtr(&sKeep);
			sxu32 k;
			for( k = 0 ; k < SySetUsed(&sKeep) ; ++k ){
				if( aKeep[k] != nTopSlot ){
					PH7_VmReleaseUnheldSlot(pCtx->pVm,aKeep[k]);
				}
			}
		}
	}
	SySetRelease(&sKeep);
	if( ud.exc ){
		/* The parse itself threw (a Serializable's unserialize(), a class that
		 * refuses): let the exception unwind, and wake nothing. */
		VmUnRunDelayed(pCtx,&sDelayed,1);
		if( nTopSlot != SXU32_HIGH ){
			VmUnpinMemObjSlot(pCtx->pVm,nTopSlot);
			PH7_VmReleaseUnheldSlot(pCtx->pVm,nTopSlot);
		}
		return PH7_EXCEPTION;
	}
	if( pVal == 0 ){
		/* php always reports WHERE the parse gave up; PH7 failed silently, so a
		 * corrupt payload was indistinguishable from a serialized `false`. */
		if( ud.shortErr ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
				"Unexpected end of serialized data");
		}
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Error at offset %d of %d bytes",
			(int)((ud.zErr ? ud.zErr : ud.zCur) - zIn),nByte);
		ph7_result_bool(pCtx,0);
		/* php still wakes what it built, after the warning */
		return VmUnRunDelayed(pCtx,&sDelayed,0);
	}
	if( ud.zCur < ud.zEnd ){
		/* php parses the FIRST value and keeps it, but says the rest was ignored. */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Extra data starting at offset %d of %d bytes",
			(int)(ud.zCur - zIn),nByte);
	}
	ph7_result_value(pCtx,pVal);
	ph7_context_release_value(pCtx,pVal);
	if( nTopSlot != SXU32_HIGH ){
		/* A property bound by `R:` to the outermost value holds a reference to
		 * what unserialize() returns: a __wakeup() writing it replaces the whole
		 * answer in php (`O:1:"W":1:{s:1:"r";R:1;}` with `$this->r = 'x'` answers
		 * 'x'). The kept slot stood in for that reference; it is read back once
		 * the wakeups have run. */
		sxi32 rcWake = VmUnRunDelayed(pCtx,&sDelayed,0);
		ph7_value *pTopVal = (ph7_value *)PH7_MemObjAt(&pCtx->pVm->aMemObj,nTopSlot);
		if( rcWake == PH7_OK && pTopVal ){
			ph7_result_value(pCtx,pTopVal);
		}
		VmUnpinMemObjSlot(pCtx->pVm,nTopSlot);
		PH7_VmReleaseUnheldSlot(pCtx->pVm,nTopSlot);
		return rcWake;
	}
	return VmUnRunDelayed(pCtx,&sDelayed,0);
}

/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
/*
 * This file implement an Object Oriented (OO) subsystem for the PH7 engine.
 */
/*
 * Create an empty class.
 * Return a pointer to a raw class (ph7_class instance) on success. NULL otherwise.
 */
PH7_PRIVATE ph7_class * PH7_NewRawClass(ph7_vm *pVm,const SyString *pName,sxu32 nLine)
{
	ph7_class *pClass;
	char *zName;
	/* Allocate a new instance */
	pClass = (ph7_class *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(ph7_class));
	if( pClass == 0 ){
		return 0;
	}
	/* Zero the structure */
	SyZero(pClass,sizeof(ph7_class));
	/* Duplicate class name */
	zName = SyMemBackendStrDup(&pVm->sAllocator,pName->zString,pName->nByte);
	if( zName == 0 ){
		SyMemBackendPoolFree(&pVm->sAllocator,pClass);
		return 0;
	}
	/* Initialize fields */
	SyStringInitFromBuf(&pClass->sName,zName,pName->nByte);
	/* The DISPLAY name: sName up to its first NUL. Only an anonymous class has one
	 * (PH7_CompileAnnonClass synthesizes php's `<prefix>@anonymous\0file:line$hex`),
	 * so for every other class this aliases the whole name and costs one scan of it
	 * at declaration time. */
	{
		sxu32 nCut = pName->nByte;
		if( pName->nByte > 0 ){
			sxu32 nPos = 0;
			if( SyByteFind(zName,pName->nByte,0,&nPos) == SXRET_OK ){
				nCut = nPos;
			}
		}
		SyStringInitFromBuf(&pClass->sDisp,zName,nCut);
	}
	/* php method names are CASE-INSENSITIVE ($o->FOO() finds foo(), and declaring
	 * both is a redeclaration), so the method table matches on them the same way
	 * hClass does for class names. Properties and class constants ARE case
	 * sensitive in php, so hAttr keeps the default exact comparator. */
	SyHashInit(&pClass->hMethod,&pVm->sAllocator,SyStrHash,SyStrnmicmp);
	SyHashInit(&pClass->hAttr,&pVm->sAllocator,0,0);
	SyHashInit(&pClass->hConst,&pVm->sAllocator,0,0);
	SyHashInit(&pClass->hDerived,&pVm->sAllocator,0,0);
	SySetInit(&pClass->aInterface,&pVm->sAllocator,sizeof(ph7_class *));
	SySetInit(&pClass->aTrait,&pVm->sAllocator,sizeof(ph7_class *));
	SySetInit(&pClass->aAttrs,&pVm->sAllocator,sizeof(ph7_attribute));
	SySetInit(&pClass->aEnumCases,&pVm->sAllocator,sizeof(ph7_class_attr *));
	SySetInit(&pClass->aDefCache,&pVm->sAllocator,sizeof(sxu32));
	pClass->nLine = nLine;
	if( pVm->bCompilingBuiltin ){
		/* Defined by an embedded builtin chunk: internal, no defining file.
		 * Class compilers merge further flags with |= so this survives. */
		pClass->iFlags |= PH7_CLASS_INTERNAL;
	}else{
		/* Alias the VM-lifetime path dup on top of the include stack */
		SyString *pFile = (SyString *)SySetPeek(&pVm->aFiles);
		if( pFile ){
			SyStringDupPtr(&pClass->sFile,pFile);
		}
	}
	/* All done */
	return pClass;
}
/*
 * Allocate and initialize a new class attribute.
 * Return a pointer to the class attribute on success. NULL otherwise.
 */
PH7_PRIVATE ph7_class_attr * PH7_NewClassAttr(ph7_vm *pVm,const SyString *pName,sxu32 nLine,sxi32 iProtection,sxi32 iFlags)
{
	ph7_class_attr *pAttr;
	char *zName;
	pAttr = (ph7_class_attr *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(ph7_class_attr));
	if( pAttr == 0 ){
		return 0;
	}
	/* Zero the structure */
	SyZero(pAttr,sizeof(ph7_class_attr));
	SySetInit(&pAttr->aAttrs,&pVm->sAllocator,sizeof(ph7_attribute));
	/* Duplicate attribute name */
	zName = SyMemBackendStrDup(&pVm->sAllocator,pName->zString,pName->nByte);
	if( zName == 0 ){
		SyMemBackendPoolFree(&pVm->sAllocator,pAttr);
		return 0;
	}
	/* Initialize fields */
	SySetInit(&pAttr->aByteCode,&pVm->sAllocator,sizeof(VmInstr));
	SySetInit(&pAttr->aUnionAlts,&pVm->sAllocator,sizeof(ph7_type_alt));
	SyStringInitFromBuf(&pAttr->sName,zName,pName->nByte);
	pAttr->iProtection = iProtection;
	pAttr->nIdx = SXU32_HIGH;
	pAttr->iFlags = iFlags;
	pAttr->nLine = nLine;
	return pAttr;
}
/*
 * Allocate and initialize a new class method.
 * Return a pointer to the class method on success. NULL otherwise
 * This function associate with the newly created method an automatically generated
 * random unique name.
 */
PH7_PRIVATE ph7_class_method * PH7_NewClassMethod(ph7_vm *pVm,ph7_class *pClass,const SyString *pName,sxu32 nLine,
	sxi32 iProtection,sxi32 iFlags,sxi32 iFuncFlags)
{
	ph7_class_method *pMeth;
	SyHashEntry *pEntry;
	SyString *pNamePtr;
	char zSalt[10];
	char *zName;
	sxu32 nByte;
	/* Allocate a new class method instance */
	pMeth = (ph7_class_method *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(ph7_class_method));
	if( pMeth == 0 ){
		return 0;
	}
	/* Zero the structure */
	SyZero(pMeth,sizeof(ph7_class_method));
	/* Check for an already installed method with the same name */
	pEntry = SyHashGet(&pClass->hMethod,(const void *)pName->zString,pName->nByte);
	if( pEntry == 0 ){
		/* Associate an unique VM name to this method */
		nByte = sizeof(zSalt) + pName->nByte + SyStringLength(&pClass->sName)+sizeof(char)*7/*[[__'\0'*/;
		zName = (char *)SyMemBackendAlloc(&pVm->sAllocator,nByte);
		if( zName == 0 ){
			SyMemBackendPoolFree(&pVm->sAllocator,pMeth);
			return 0;
		}
		pNamePtr = &pMeth->sVmName;
		/* Generate a random string */
		PH7_VmRandomString(&(*pVm),zSalt,sizeof(zSalt));
		pNamePtr->nByte = SyBufferFormat(zName,nByte,"[__%z@%z_%.*s]",&pClass->sName,pName,sizeof(zSalt),zSalt);
		pNamePtr->zString = zName;
	}else{
		/* Method is condidate for 'overloading' */
		ph7_class_method *pCurrent = (ph7_class_method *)pEntry->pUserData;
		pNamePtr = &pMeth->sVmName;
		/* Use the same VM name */
		SyStringDupPtr(pNamePtr,&pCurrent->sVmName);
		zName = (char *)pNamePtr->zString;
	}
	/* Every method keeps the visibility it was DECLARED with, `__destruct`
	 * included. It used to be forced public here "because the engine invokes it
	 * internally" -- but the engine's teardown reaches it through
	 * PH7_VmCallClassMethod, which never consults the visibility, so the force
	 * bought nothing and cost the declaration: a private destructor reflected as
	 * public (isPrivate() false, modifiers 1), was listed by get_class_methods()
	 * from outside the class, printed `private` nowhere in its Reflection export,
	 * and could be called as `$o->__destruct()` from any scope. __construct has
	 * kept its declared visibility since band A #4, and php enforces that one at
	 * `new`; a method named like the class is a PLAIN method (PHP-4 constructors
	 * removed in 8.0) and keeps its own too. */
	/* Initialize method fields */
	pMeth->iProtection = iProtection;
	pMeth->iFlags = iFlags;
	pMeth->nLine = nLine;
	PH7_VmInitFuncState(&(*pVm),&pMeth->sFunc,&zName[sizeof(char)*4/*[__@*/+SyStringLength(&pClass->sName)],
		pName->nByte,iFuncFlags|VM_FUNC_CLASS_METHOD
			|((iFlags & PH7_CLASS_ATTR_STATIC) ? VM_FUNC_METHOD_STATIC : 0),pClass);
	return pMeth;
}
/*
 * Check if the given name have a class method associated with it.
 * Return the desired method [i.e: ph7_class_method instance] on success. NULL otherwise.
 */
PH7_PRIVATE ph7_class_method * PH7_ClassExtractMethod(ph7_class *pClass,const char *zName,sxu32 nByte)
{
	SyHashEntry *pEntry;
	/* Perform a hash lookup */
	pEntry = SyHashGet(&pClass->hMethod,(const void *)zName,nByte);
	if( pEntry == 0 ){
		/* No such entry */
		return 0;
	}
	/* Point to the desired method */
	return (ph7_class_method *)pEntry->pUserData;
}
/*
 * Is this method name one of the hidden methods a property HOOK compiles into
 * (__phl_hook_get_NAME / __phl_hook_set_NAME)? The engine dispatches hooks
 * through them so that inheritance and `parent::$x::get()` work, but php has no
 * method there at all: every door that answers a method NAME to a script --
 * get_class_methods(), method_exists(), the callable screens, Reflection's
 * lookups -- asks this first and answers as if nothing were declared. Method
 * lookups fold case, so the screen does too.
 */
PH7_PRIVATE int PH7_ClassMethodIsHook(const char *zName,sxu32 nByte)
{
	static const sxu32 nPfx = sizeof("__phl_hook_get_")-1;
	return nByte > nPfx
	 && (SyStrnicmp(zName,"__phl_hook_get_",nPfx) == 0
	  || SyStrnicmp(zName,"__phl_hook_set_",nPfx) == 0);
}
/*
 * Check if the given name is a class attribute.
 * Return the desired attribute [i.e: ph7_class_attr instance] on success.NULL otherwise.
 */
PH7_PRIVATE ph7_class_attr * PH7_ClassExtractAttribute(ph7_class *pClass,const char *zName,sxu32 nByte)
{
	SyHashEntry *pEntry;
	/* Perform a hash lookup */
	pEntry = SyHashGet(&pClass->hAttr,(const void *)zName,nByte);
	if( pEntry == 0 ){
		/* No such entry */
		return 0;
	}
	/* Point to the desierd method */
	return (ph7_class_attr *)pEntry->pUserData;
}
/*
 * php's MANGLED storage name for one property, as an instance of pClass files it.
 *
 * php makes a split this engine did not: `ce->properties_info` is keyed by the
 * PLAIN name and is where every visibility decision is made, while the object's
 * own slot table is keyed by a MANGLED one -- "\0DeclaringClass\0name" for a
 * private property, the bare name for everything else. Two things follow from it,
 * and both were wrong here.
 *
 * `class A { private $q; } class B extends A { private $q; }` has TWO slots on one
 * object, each reachable only from its own declaring class, where PHL had one --
 * so a base method reading its own private got the CHILD's value, with nothing to
 * announce it. And a base's private is INVISIBLE from outside rather than merely
 * inaccessible: a lookup by the plain name finds nothing at all, which is why php
 * answers `$b->q` with "Undefined property: B::$q" and not with the visibility
 * refusal it words for `$a->q`.
 *
 * The declaring class is fixed per attribute, so the mangled name is built once
 * and cached on it. A property this class DECLARED keeps its plain name -- php
 * mangles the storage name there too, but nothing else in this engine ever sees
 * the difference, and the plain key is what every lookup that does not know about
 * a scope already asks for.
 */
PH7_PRIVATE const SyString * PH7_ClassAttrStorageName(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr)
{
	ph7_class *pDecl;
	sxu32 nCls,nName;
	char *zKey;
	if( pAttr->iProtection != PH7_CLASS_PROT_PRIVATE
	 || (pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_DYNAMIC)) != 0 ){
		return &pAttr->sName;
	}
	pDecl = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
	if( pDecl == 0 || pDecl == pClass ){
		return &pAttr->sName;
	}
	if( pDecl->iFlags & PH7_CLASS_INTERNAL ){
		/* An ENGINE class's slot keeps its plain name on every object below it:
		 * the C bodies that own that storage address it by name (a DateTime's
		 * timestamp, a PDOStatement's handle), and a subclass instance whose slots
		 * were renamed read as an object whose parent constructor never ran. php
		 * mangles an internal private too; nothing here can see the difference,
		 * because an engine class's private is not a name user code declares. */
		return &pAttr->sName;
	}
	if( SyStringLength(&pAttr->sStoreName) > 0 ){
		return &pAttr->sStoreName;
	}
	nCls = SyStringLength(&pDecl->sName);
	nName = SyStringLength(&pAttr->sName);
	/* Class-lifetime, like sName's own dup: an attribute outlives every instance
	 * whose table points at this key. */
	zKey = (char *)SyMemBackendAlloc(&pVm->sAllocator,nCls + nName + 3);
	if( zKey == 0 ){
		return &pAttr->sName;
	}
	zKey[0] = 0;
	SyMemcpy((const void *)SyStringData(&pDecl->sName),(void *)&zKey[1],nCls);
	zKey[1+nCls] = 0;
	SyMemcpy((const void *)SyStringData(&pAttr->sName),(void *)&zKey[nCls+2],nName);
	zKey[nCls+nName+2] = 0;
	SyStringInitFromBuf(&pAttr->sStoreName,zKey,nCls + nName + 2);
	return &pAttr->sStoreName;
}
/*
 * One bit of sixty-four for a property NAME, taken from the name's own hash.
 *
 * The two masks below are how a property access decides, without a lookup, that no
 * mangled slot can be involved. They have to be SHARP: a mask built from a few
 * bytes of the name collides with whatever ordinary property a class reads in its
 * hot loop, and one unlucky pair then puts the whole workload back on the slow
 * path -- measured, 65.3 million times on the phpcs step, out of 65.8 million that
 * got past a length-and-three-bytes signature. So the bit comes from the same hash
 * the lookup itself uses, which the caller has already computed for the instance
 * probe (SyHashKey) and hands down.
 *
 * Every side of this asks a class's hAttr for the hash rather than naming a hash
 * function, because a bit set under one function and tested under another would
 * make a scope's private stop resolving -- silently, and only for the names that
 * collide. All the property tables share one function; this is what keeps that a
 * fact rather than an assumption.
 */
static sxu64 OoShadowNameBit(sxu32 nHash)
{
	return ((sxu64)1) << (nHash & 63);
}
/*
 * Note, on the class that DECLARES it, that this name is one of its own private
 * instance properties. Called from every path that files an attribute in a class's
 * hAttr under its plain name.
 *
 * Only an instance property counts: a private STATIC and a private CONSTANT are
 * never reached through an object's slot table, and OoScopePrivateAttr refuses
 * both explicitly.
 */
PH7_PRIVATE void PH7_ClassNotePrivateName(ph7_class *pClass,ph7_class_attr *pAttr)
{
	if( pAttr->iProtection == PH7_CLASS_PROT_PRIVATE
	 && (pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT)) == 0 ){
		pClass->nPrivName |= OoShadowNameBit(SyHashKey(&pClass->hAttr,
			(const void *)SyStringData(&pAttr->sName),SyStringLength(&pAttr->sName)));
	}
}
/*
 * Which PROPERTY does `name` mean, seen from the class whose code is RUNNING?
 *
 * php's zend_get_parent_private_property: a scope that declares a private of this
 * name owns a slot of its own on every instance below it, and that slot -- not
 * whatever the object's class holds under the plain name -- is what its code
 * means. Answers 0 when the executing scope has no such private, which leaves the
 * caller on the ordinary plain-name path.
 */
static ph7_class_attr * OoScopePrivateAttr(ph7_vm *pVm,ph7_class *pClass,const char *zName,
	sxu32 nName,sxu32 nHash)
{
	ph7_class *pScope;
	SyHashEntry *pEntry;
	ph7_class_attr *pOwn;
	sxu64 nBit;
	if( nName < 1 ){
		return 0;
	}
	if( (pClass->iFlags & PH7_CLASS_SHADOW_PROP) == 0 ){
		/* No property of this class is filed under a mangled name, so it holds no
		 * slot the plain probe cannot reach. Reaching one at all takes a scope this
		 * class DESCENDS from, and inheriting that scope's private is exactly what
		 * sets the flag -- so this is the whole test, and every ordinary property
		 * access skips the frame walk below on it. */
		return 0;
	}
	nBit = OoShadowNameBit(nHash);
	if( (pClass->nShadowName & nBit) == 0 ){
		/* ...and the flag alone is not enough. A class that inherits ONE private
		 * property pays for the walk below on every access to every OTHER property
		 * it has, and on the phpcs step that was 79.4 million hash lookups made to
		 * answer "no" -- 99.4% of the ones this function made, and 14% of every
		 * lookup the engine did. The mask names the plain names a mangled slot
		 * could be hiding under, so a miss is the complete answer: nothing can be
		 * reached under a name this class holds no mangled slot for. */
		return 0;
	}
	pScope = PH7_VmCallerScope(&(*pVm));
	if( pScope == 0 || pScope == pClass ){
		return 0;   /* global scope, or the object's own class: the plain name IS the slot */
	}
	if( (pScope->nPrivName & nBit) == 0 ){
		/* ...and the same question from the other side, which is the one that
		 * decides: the scope can only mean a mangled slot for a name it declares
		 * PRIVATE itself. A class inherits many more mangled names than it
		 * declares private ones, so this mask is the sparser of the two, and the
		 * pair of them is what leaves this lookup to the accesses that need it. */
		return 0;
	}
	pEntry = SyHashGetHashed(&pScope->hAttr,(const void *)zName,nName,nHash);
	pOwn = pEntry ? (ph7_class_attr *)pEntry->pUserData : 0;
	if( pOwn == 0
	 || pOwn->iProtection != PH7_CLASS_PROT_PRIVATE
	 || (pOwn->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT)) != 0
	 || PH7_VmMemberOwnerClass(pOwn->pDeclClass,pScope) != pScope
	 || !PH7_VmInstanceOf(pClass,pScope) ){
		return 0;
	}
	return pOwn;
}
/*
 * php presents an object's properties by their PLAIN names, so two slots that
 * unmangle to the same one -- a base's private and the subclass's own property --
 * collide on every surface that walks the object BY NAME: `foreach` and
 * get_object_vars(). php keeps the FIRST accessible one in storage order and drops
 * the rest, which is base-first, so a base method iterating a subclass instance
 * sees its OWN `$q` and never the child's. Only the RAW surfaces show both --
 * (array), serialize(), var_dump(), get_mangled_object_vars() -- and those key by
 * the mangled name, where nothing collides.
 *
 * TRUE when an EARLIER entry of this object's table carries the same plain name
 * and is itself accessible from here.
 */
PH7_PRIVATE int PH7_ClassInstanceAttrShadowed(ph7_vm *pVm,ph7_class_instance *pThis,SyHashEntry *pEntry)
{
	VmClassAttr *pMe = (VmClassAttr *)pEntry->pUserData;
	SyString *pName;
	SyHashEntry *pWalk;
	if( (pThis->pClass->iFlags & PH7_CLASS_SHADOW_PROP) == 0 || pMe == 0 ){
		return 0;   /* no mangled slot on this class: no name can collide */
	}
	pName = &pMe->pAttr->sName;
	{
		/* The running scope's own private of the name is what the name MEANS there,
		 * even once unset() took its slot out of the object (php resolves the
		 * property_info by declaration, zend_get_parent_private_property). */
		ph7_class_attr *pOwn = OoScopePrivateAttr(&(*pVm),pThis->pClass,
			SyStringData(pName),SyStringLength(pName),
			SyHashKey(&pThis->pClass->hAttr,(const void *)SyStringData(pName),SyStringLength(pName)));
		if( pOwn && pOwn != pMe->pAttr ){
			return 1;
		}
	}
	for( pWalk = SyHashFirstEntry(&pThis->hAttr) ; pWalk && pWalk != pEntry ;
	     pWalk = SyHashEntryNext(pWalk) ){
		VmClassAttr *pOther = (VmClassAttr *)pWalk->pUserData;
		if( pOther == 0 || pOther->pAttr == pMe->pAttr ){
			continue;
		}
		if( SyStringLength(&pOther->pAttr->sName) != SyStringLength(pName)
		 || SyMemcmp((const void *)SyStringData(&pOther->pAttr->sName),
			(const void *)SyStringData(pName),SyStringLength(pName)) != 0 ){
			continue;
		}
		/* Any DECLARED property of the name the scope can reach takes it -- php
		 * resolves the name to that property_info first -- whether or not this
		 * surface shows it: a base's private set-only virtual, or one never
		 * initialized, still hides a child's public of the same name from the
		 * base's scope. (A static or a per-object hidden slot is no candidate.) */
		if( !PH7_ATTR_UNPRESENTED(pOther)
		 && PH7_VmClassAttrAccess(&(*pVm),pThis->pClass,pOther->pAttr,FALSE) ){
			return 1;
		}
	}
	return 0;
}
/*
 * PH7_ClassExtractAttribute, told which scope is asking: the executing class's own
 * private wins over the same name declared further down the chain.
 */
PH7_PRIVATE ph7_class_attr * PH7_ClassScopedAttribute(ph7_vm *pVm,ph7_class *pClass,const char *zName,sxu32 nName)
{
	ph7_class_attr *pOwn = OoScopePrivateAttr(&(*pVm),pClass,zName,nName,
		nName > 0 ? SyHashKey(&pClass->hAttr,(const void *)zName,nName) : 0);
	if( pOwn ){
		return pOwn;
	}
	return PH7_ClassExtractAttribute(pClass,zName,nName);
}
/*
 * PH7_ClassInstanceAttrEntry, told which scope is asking. When the executing class
 * declares a private of this name, its MANGLED slot is the only one it can mean --
 * so a miss there is a miss, and never falls back to the plain name (php's fetch
 * stops at the property_info it resolved; an `unset()` of that slot reads as
 * undefined even when a public property of the same name sits beside it).
 */
PH7_PRIVATE SyHashEntry * PH7_ClassInstanceScopedAttrEntry(ph7_vm *pVm,ph7_class_instance *pThis,
	const char *zName,sxu32 nName,sxu32 nHash)
{
	ph7_class_attr *pOwn = OoScopePrivateAttr(&(*pVm),pThis->pClass,zName,nName,nHash);
	if( pOwn ){
		/* The MANGLED key is a different string, so the caller's hash says nothing
		 * about it -- this is the 0.6% of accesses that really do mean a scope's
		 * private, and they hash their own key. */
		const SyString *pKey = PH7_ClassAttrStorageName(&(*pVm),pThis->pClass,pOwn);
		return SyHashGet(&pThis->hAttr,(const void *)SyStringData(pKey),SyStringLength(pKey));
	}
	if( nName > 0 ){
		return SyHashGetHashed(&pThis->hAttr,(const void *)zName,nName,nHash);
	}
	return PH7_ClassInstanceAttrEntry(pThis,zName,nName);
}
/*
 * Check if the given name is a class CONSTANT (or enum case).
 * php keeps constants and properties in separate namespaces, so constants live
 * in a dedicated table (hConst) and never collide with a same-named property.
 * Return the desired constant [ph7_class_attr with PH7_CLASS_ATTR_CONSTANT] on
 * success, NULL otherwise.
 */
PH7_PRIVATE ph7_class_attr * PH7_ClassExtractConstant(ph7_class *pClass,const char *zName,sxu32 nByte)
{
	SyHashEntry *pEntry;
	pEntry = SyHashGet(&pClass->hConst,(const void *)zName,nByte);
	if( pEntry == 0 ){
		return 0;
	}
	return (ph7_class_attr *)pEntry->pUserData;
}
/*
 * Install a class attribute in the corresponding container.
 * A constant (or enum case) goes to hConst, a property to hAttr — php's two
 * separate member namespaces, so `const C` and `public $C` coexist.
 * Return SXRET_OK on success. Any other return value indicates failure.
 */
PH7_PRIVATE sxi32 PH7_ClassInstallAttr(ph7_class *pClass,ph7_class_attr *pAttr)
{
	SyString *pName = &pAttr->sName;
	sxi32 rc;
	/* Remember where this attribute was originally declared so that later
	 * inheritance/trait copies still know the declaring class (needed for
	 * PHP-compatible error messages on typed properties). */
	if( pAttr->pDeclClass == 0 ){
		pAttr->pDeclClass = pClass;
	}
	if( pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT ){
		rc = SyHashInsertTail(&pClass->hConst,(const void *)pName->zString,pName->nByte,pAttr);
	}else{
		rc = SyHashInsertTail(&pClass->hAttr,(const void *)pName->zString,pName->nByte,pAttr);
		PH7_ClassNotePrivateName(pClass,pAttr);
	}
	return rc;
}
/*
 * Install a class method in the corresponding container.
 * Return SXRET_OK on success. Any other return value indicates failure.
 */
PH7_PRIVATE sxi32 PH7_ClassInstallMethod(ph7_class *pClass,ph7_class_method *pMeth)
{
	SyString *pName = &pMeth->sFunc.sName;
	sxi32 rc;
	rc = SyHashInsert(&pClass->hMethod,(const void *)pName->zString,pName->nByte,pMeth);
	return rc;
}
/*
 * ---------------------------------------------------------------------------
 * php's rendering of a USER function's DECLARATION.
 *
 * The text an incompatible-override fatal prints on either side of "must be
 * compatible with": `B::f(int $a, ?string $b = null): string`. It is php's
 * zend_get_function_declaration, and until this shipped both sides of that
 * sentence were bare names -- `B::f() must be compatible with A::f()` -- which
 * says the declarations disagree without saying how.
 *
 * A parameter is `[type ][&][...]$name[ = default]`; the return type follows as
 * `: T` and is omitted entirely when the declaration has none.
 * ---------------------------------------------------------------------------
 */
/* A character that belongs to a type NAME, as opposed to the punctuation that
 * separates the parts of a declared type (`?A`, `A|B`, `(A&B)|null`). */
static int OoDeclNameChar(int c)
{
	return !(c == '|' || c == '&' || c == '?' || c == '(' || c == ')'
		|| c == ' ' || c == '\t');
}
/*
 * A declared type as php prints it in a declaration.
 *
 * The stored text is already php's canonical order (`string|int` for both
 * spellings of it, `?A` for `A|null`, an intersection as written), so only the
 * names that are relative to WHERE the declaration was written move:
 *
 *   self / parent  resolved against the DECLARING class -- so the same trait
 *                  method reads `A $a` in one composing class and `B $a` in the
 *                  next, which is what php prints.
 *   static         left as written; php has no class to resolve it to at link
 *                  time either.
 *   iterable       expanded to the two types it stands for. Only the standalone
 *                  spellings reach here (a COMPOUND type stored it expanded
 *                  already), so `?iterable` is `Traversable|array|null` rather
 *                  than `?Traversable|array` -- the whole text, not a token.
 *
 * VmHintTextResolvedEx answers the same question for a DIAGNOSTIC and for
 * Reflection, and is not reused here for one reason: it writes into a fixed
 * caller buffer and truncates. A diagnostic naming a type can afford that; a
 * declaration this sentence is asking the reader to COMPARE with another cannot,
 * so this one appends to the blob and has no length to run out of.
 */
static void OoDeclType(ph7_class *pScope,const SyString *pDeclared,SyBlob *pOut)
{
	const char *z = pDeclared ? SyStringData(pDeclared) : 0;
	sxu32 n = z ? SyStringLength(pDeclared) : 0;
	sxu32 i = 0;
	if( n < 1 ){
		return;
	}
	if( n == 8 && SyStrnicmp(z,"iterable",8) == 0 ){
		SyBlobAppend(pOut,"Traversable|array",sizeof("Traversable|array")-1);
		return;
	}
	if( n == 9 && z[0] == '?' && SyStrnicmp(&z[1],"iterable",8) == 0 ){
		SyBlobAppend(pOut,"Traversable|array|null",sizeof("Traversable|array|null")-1);
		return;
	}
	while( i < n ){
		sxu32 nStart;
		const SyString *pWrite;
		SyString sTok;
		if( !OoDeclNameChar(z[i]) ){
			SyBlobAppend(pOut,&z[i],sizeof(char));
			i++;
			continue;
		}
		nStart = i;
		while( i < n && OoDeclNameChar(z[i]) ){
			i++;
		}
		SyStringInitFromBuf(&sTok,&z[nStart],i - nStart);
		pWrite = &sTok;
		if( pScope ){
			if( sTok.nByte == sizeof("self")-1
			 && SyStrnicmp(sTok.zString,"self",sizeof("self")-1) == 0 ){
				pWrite = &pScope->sName;
			}else if( sTok.nByte == sizeof("parent")-1
			 && SyStrnicmp(sTok.zString,"parent",sizeof("parent")-1) == 0
			 && pScope->pBase ){
				pWrite = &pScope->pBase->sName;
			}
		}
		SyBlobAppend(pOut,SyStringData(pWrite),SyStringLength(pWrite));
	}
}
/* The instructions of a compiled default, without the OP_DONE the compiler
 * terminates every one of them with. */
static sxu32 OoDeclDefLength(SySet *pByteCode)
{
	sxu32 n = SySetUsed(pByteCode);
	while( n > 0 ){
		VmInstr *pIn = (VmInstr *)SySetAt(pByteCode,n - 1);
		if( pIn == 0 || (pIn->iOp != PH7_OP_DONE && pIn->iOp != PH7_OP_NOOP) ){
			break;
		}
		n--;
	}
	return n;
}
/*
 * TRUE when every instruction of a compiled default is a LITERAL load or a pure
 * value operator -- the run php's constant folder would try to reduce. A LOADC
 * still carrying PH7_LOADC_EXPAND is a constant NAME, which php deliberately
 * does NOT fold (it prints the name); anything that reads a variable, calls
 * something or builds an object is not a constant expression at all.
 *
 * This is the screen PH7_VmEvalConstExpr's block comment requires. It is the
 * SySet twin of the instanceof folder's GenStateInstanceofFoldsLhs, which asks
 * the same question of the generator's live stream.
 */
/*
 * TRUE when constant load pIn names one of the ENGINE's constants, which php's
 * compiler substitutes: iEngine 1 when the name cannot mean a namespaced
 * constant (no namespace), 2 when only a fully qualified one can (inside one).
 */
static int OoLoadsEngineConstant(ph7_vm *pVm,VmInstr *pIn,int iEngine)
{
	ph7_value *pLit;
	const char *zName;
	sxu32 nName;
	SyHashEntry *pEntry;
	if( iEngine == 0 || (iEngine == 2 && (pIn->iP1 & PH7_LOADC_ABSOLUTE) == 0) ){
		return 0;
	}
	pLit = (ph7_value *)SySetAt(&pVm->aLitObj,(sxu32)pIn->iP2);
	if( pLit == 0 || (pLit->iFlags & MEMOBJ_STRING) == 0 ){
		return 0;
	}
	zName = (const char *)SyBlobData(&pLit->sBlob);
	nName = SyBlobLength(&pLit->sBlob);
	while( nName > 0 && zName[0] == '\\' ){
		zName++;
		nName--;
	}
	if( nName > 2 && zName[0] == '_' && zName[1] == '_' ){
		return 0; /* a magic constant left to the run time (a trait's __CLASS__) */
	}
	pEntry = SyHashGet(&pVm->hConstant,(const void *)zName,nName);
	return pEntry && ((ph7_constant *)pEntry->pUserData)->bUserDefined == 0;
}
/*
 * The value of the ENGINE constant pIn loads, which php's compiler folds into the
 * default (so Reflection prints `9223372036854775807`, not `PHP_INT_MAX`). Answers
 * 0, writing nothing, for any other load.
 */
PH7_PRIVATE int PH7_ClassEngineConstantValue(ph7_vm *pVm,VmInstr *pIn,ph7_value *pOut)
{
	ph7_value *pLit;
	const char *zName;
	sxu32 nName;
	SyHashEntry *pEntry;
	ph7_constant *pCons;
	if( !OoLoadsEngineConstant(pVm,pIn,1) ){
		return 0;
	}
	pLit = (ph7_value *)SySetAt(&pVm->aLitObj,(sxu32)pIn->iP2);
	zName = (const char *)SyBlobData(&pLit->sBlob);
	nName = SyBlobLength(&pLit->sBlob);
	while( nName > 0 && zName[0] == '\\' ){
		zName++;
		nName--;
	}
	pEntry = SyHashGet(&pVm->hConstant,(const void *)zName,nName);
	if( pEntry == 0 ){
		return 0;
	}
	pCons = (ph7_constant *)pEntry->pUserData;
	pCons->xExpand(pOut,pCons->pUserData);
	return 1;
}
static int OoDeclDefScreenEx(ph7_vm *pVm,SySet *pByteCode,sxu32 nLen,int *pnNames,int iEngine)
{
	sxu32 n;
	for( n = 0 ; n < nLen ; ++n ){
		VmInstr *pIn = (VmInstr *)SySetAt(pByteCode,n);
		if( pIn == 0 ){
			return 0;
		}
		switch( pIn->iOp ){
		case PH7_OP_LOADC:
			if( (pIn->iP1 & PH7_LOADC_EXPAND) && !OoLoadsEngineConstant(pVm,pIn,iEngine) ){
				if( pnNames == 0 ){
					return 0; /* a constant NAME -- php keeps it unfolded */
				}
				(*pnNames)++;
			}
			break;
		case PH7_OP_MEMBER:
			if( pnNames == 0 || pIn->iP1 == 0 ){
				return 0;
			}
			/* A CLASS constant (`P::K`, `self::K`): a name too, but one this screen
			 * never lets run -- the lookup may reach an autoloader. */
			*pnNames = -0x10000;
			break;
		case PH7_OP_LOAD_MAP: case PH7_OP_LOAD_IDX:
		case PH7_OP_CAT: case PH7_OP_SNAPSHOT:
		case PH7_OP_CVT_INT: case PH7_OP_CVT_STR: case PH7_OP_CVT_REAL:
		case PH7_OP_CVT_BOOL: case PH7_OP_CVT_NUMC: case PH7_OP_CVT_NULL:
		case PH7_OP_UMINUS: case PH7_OP_UPLUS: case PH7_OP_BITNOT: case PH7_OP_LNOT:
		case PH7_OP_MUL: case PH7_OP_DIV: case PH7_OP_MOD: case PH7_OP_POW:
		case PH7_OP_ADD: case PH7_OP_SUB: case PH7_OP_SHL: case PH7_OP_SHR:
		case PH7_OP_LT: case PH7_OP_LE: case PH7_OP_GT: case PH7_OP_GE:
		case PH7_OP_SPACESHIP: case PH7_OP_EQ: case PH7_OP_NEQ:
		case PH7_OP_TEQ: case PH7_OP_TNE:
		case PH7_OP_BAND: case PH7_OP_BXOR: case PH7_OP_BOR:
		case PH7_OP_LAND: case PH7_OP_LOR: case PH7_OP_LXOR:
		case PH7_OP_JMP: case PH7_OP_JZ: case PH7_OP_JNZ:
		case PH7_OP_POP: case PH7_OP_DUP: case PH7_OP_NOOP:
			break;
		default:
			return 0;
		}
	}
	return nLen > 0;
}
static int OoDeclDefScreen(SySet *pByteCode,sxu32 nLen,int *pnNames)
{
	return OoDeclDefScreenEx(0,pByteCode,nLen,pnNames,0);
}
static int OoDeclDefFoldable(SySet *pByteCode,sxu32 nLen)
{
	return OoDeclDefScreen(pByteCode,nLen,0);
}
/*
 * PH7_ClassFoldDefault at COMPILE time, where php's compiler also substitutes
 * the engine's own constants (`float $f = PHP_INT_MAX` folds, and so converts);
 * bNamespaced: the declaration is inside a namespace, where only a fully
 * qualified name can be one of those.
 */
/*
 * The class constant a `Cls::NAME` triple (LOADC class, LOADC name, static MEMBER)
 * names, when php's compiler would substitute it (zend_try_ct_eval_class_const):
 * `self` or the class being declared (pScope), or a class already declared --
 * never `static`/`parent`, never one an autoloader would have to find -- whose
 * constant this scope may read and which is not a trait's.
 */
static const SyString * OoDeclLiteral(ph7_vm *pVm,VmInstr *pIn,SyString *pOut);
static ph7_class_attr * OoCompileClassConstant(ph7_vm *pVm,ph7_class *pScope,VmInstr *pCls,VmInstr *pName)
{
	SyString sCls,sName;
	ph7_class *pClass = 0;
	ph7_class_attr *pAttr;
	if( OoDeclLiteral(pVm,pCls,&sCls) == 0 || OoDeclLiteral(pVm,pName,&sName) == 0 ){
		return 0;
	}
	if( sCls.nByte == sizeof("self")-1 && SyStrnicmp(sCls.zString,"self",sizeof("self")-1) == 0 ){
		pClass = pScope;
	}else if( (sCls.nByte == sizeof("static")-1 && SyStrnicmp(sCls.zString,"static",sCls.nByte) == 0)
	       || (sCls.nByte == sizeof("parent")-1 && SyStrnicmp(sCls.zString,"parent",sCls.nByte) == 0) ){
		return 0;
	}else{
		const char *zName = sCls.zString;
		sxu32 nName = sCls.nByte;
		SyHashEntry *pEntry;
		PH7_VmClassNameAnchor(&zName,&nName);
		if( pScope && nName == pScope->sName.nByte
		 && SyStrnicmp(zName,pScope->sName.zString,nName) == 0 ){
			pClass = pScope;
		}else if( (pEntry = PH7_VmClassEntry(pVm,zName,nName)) != 0 ){
			pClass = (ph7_class *)pEntry->pUserData;
		}
	}
	if( pClass == 0 || (pClass->iFlags & PH7_CLASS_TRAIT) ){
		return 0;
	}
	pAttr = PH7_ClassExtractConstant(pClass,sName.zString,sName.nByte);
	if( pAttr == 0 || (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0
	 || (pAttr->iFlags & PH7_CLASS_ATTR_ENUMCASE) /* an object, never its backing value */
	 || (pAttr->pDeclClass && (pAttr->pDeclClass->iFlags & PH7_CLASS_TRAIT)) ){
		return 0;
	}
	if( pAttr->iProtection == PH7_CLASS_PROT_PRIVATE || pAttr->iProtection == PH7_CLASS_PROT_PROTECTED ){
		if( pClass != pScope ){
			return 0;
		}
	}
	return pAttr;
}
static int OoFoldCompile(ph7_vm *pVm,SySet *pByteCode,ph7_value *pOut,int bNamespaced,ph7_class *pScope,int nDepth);
/*
 * A copy of pByteCode in which every class constant php's compiler substitutes
 * is its folded value already (one LOADC, then two NOOPs, so no jump target
 * moves). Answers 0 when nothing was substituted.
 */
static int OoSubstClassConstants(ph7_vm *pVm,SySet *pByteCode,SySet *pCopy,int bNamespaced,ph7_class *pScope,int nDepth)
{
	sxu32 nLen = SySetUsed(pByteCode),n;
	int nSubst = 0;
	for( n = 0 ; n < nLen ; ++n ){
		SySetPut(pCopy,SySetAt(pByteCode,n));
	}
	for( n = 0 ; n + 2 < nLen ; ++n ){
		VmInstr *aIn = (VmInstr *)SySetBasePtr(pCopy);
		ph7_class_attr *pAttr;
		ph7_value sVal,*pLit;
		sxu32 nIdx;
		if( aIn[n].iOp != PH7_OP_LOADC || aIn[n+1].iOp != PH7_OP_LOADC
		 || aIn[n+2].iOp != PH7_OP_MEMBER || aIn[n+2].iP1 != 1 || aIn[n+2].iP2 != PH7_MEMBER_READ ){
			continue;
		}
		pAttr = OoCompileClassConstant(pVm,pScope,&aIn[n],&aIn[n+1]);
		if( pAttr == 0 || SySetUsed(&pAttr->aByteCode) < 1 ){
			continue;
		}
		PH7_MemObjInit(pVm,&sVal);
		if( !OoFoldCompile(pVm,&pAttr->aByteCode,&sVal,bNamespaced,pScope,nDepth + 1)
		 || (sVal.iFlags & (MEMOBJ_OBJ|MEMOBJ_RES)) ){
			PH7_MemObjRelease(&sVal);
			continue;
		}
		pLit = PH7_ReserveConstObj(pVm,&nIdx);
		if( pLit == 0 ){
			PH7_MemObjRelease(&sVal);
			continue;
		}
		PH7_MemObjInit(pVm,pLit);
		PH7_MemObjStore(&sVal,pLit);
		PH7_MemObjRelease(&sVal);
		aIn = (VmInstr *)SySetBasePtr(pCopy);
		aIn[n].iP1 = 0;
		aIn[n].iP2 = (sxi32)nIdx;
		/* plain no-ops: a NOOP's P1 can be a flag (PH7_NOOP_ARRAYKEY) */
		aIn[n+1].iOp = PH7_OP_NOOP;
		aIn[n+1].iP1 = 0;
		aIn[n+1].iP2 = 0;
		aIn[n+2].iOp = PH7_OP_NOOP;
		aIn[n+2].iP1 = 0;
		aIn[n+2].iP2 = 0;
		nSubst++;
		n += 2;
	}
	return nSubst;
}
static int OoFoldCompile(ph7_vm *pVm,SySet *pByteCode,ph7_value *pOut,int bNamespaced,ph7_class *pScope,int nDepth)
{
	SySet sCopy;
	int bOk;
	if( nDepth > 8 ){
		return 0;
	}
	SySetInit(&sCopy,&pVm->sAllocator,sizeof(VmInstr));
	if( OoSubstClassConstants(pVm,pByteCode,&sCopy,bNamespaced,pScope,nDepth) ){
		pByteCode = &sCopy;
	}
	bOk = OoDeclDefScreenEx(pVm,pByteCode,OoDeclDefLength(pByteCode),0,bNamespaced ? 2 : 1)
		&& PH7_VmEvalConstExpr(pVm,pByteCode,pOut);
	SySetRelease(&sCopy);
	return bOk;
}
PH7_PRIVATE int PH7_ClassFoldDefaultCompile(ph7_vm *pVm,SySet *pByteCode,ph7_value *pOut,int bNamespaced,ph7_class *pScope)
{
	return OoFoldCompile(pVm,pByteCode,pOut,bNamespaced,pScope,0);
}
/*
 * The value a compiled default FOLDS to, or FALSE where php's compiler would have
 * kept it an expression (a constant name, a class constant, anything that throws
 * or warns). *pOut is the caller's, initialized, and released by it.
 */
PH7_PRIVATE int PH7_ClassFoldDefault(ph7_vm *pVm,SySet *pByteCode,ph7_value *pOut)
{
	return OoDeclDefFoldable(pByteCode,OoDeclDefLength(pByteCode))
		&& PH7_VmEvalConstExpr(pVm,pByteCode,pOut);
}
/*
 * What php's LINKING resolves a default to -- constant names included, the
 * way zend_update_class_constants does before it compares. 1: resolved into
 * *pOut. 0: it names a constant this compile cannot resolve yet (php would
 * know it by the time the class links). -1: not a constant expression of that
 * shape at all.
 */
static int OoResolveDefault(ph7_vm *pVm,SySet *pByteCode,ph7_value *pOut)
{
	int nNames = 0;
	if( !OoDeclDefScreen(pByteCode,OoDeclDefLength(pByteCode),&nNames) || nNames == 0 ){
		return -1;
	}
	if( nNames < 0 ){
		return 0; /* a class constant: php's linking resolves it, not this compile */
	}
	return PH7_VmEvalConstExpr(pVm,pByteCode,pOut) ? 1 : 0;
}
/* The literal a LOADC pushes, or 0 when the operand is not a string one. */
static const SyString * OoDeclLiteral(ph7_vm *pVm,VmInstr *pIn,SyString *pOut)
{
	ph7_value *pLit;
	if( pIn == 0 || pIn->iOp != PH7_OP_LOADC ){
		return 0;
	}
	pLit = (ph7_value *)SySetAt(&pVm->aLitObj,(sxu32)pIn->iP2);
	if( pLit == 0 || (pLit->iFlags & MEMOBJ_STRING) == 0 ){
		return 0;
	}
	SyStringInitFromBuf(pOut,SyBlobData(&pLit->sBlob),SyBlobLength(&pLit->sBlob));
	return pOut;
}
/*
 * A FOLDED default value, spelled php's way.
 *
 * php's own spellings, and they are not the export's: a string is SINGLE-quoted,
 * printed RAW (no escaping at all) and TRUNCATED to ten bytes with `...` inside
 * the quotes; `null` is lower-case; an array shows only whether it is empty.
 */
static void OoDeclValue(SyBlob *pOut,ph7_value *pVal)
{
	if( pVal->iFlags & MEMOBJ_NULL ){
		SyBlobAppend(pOut,"null",sizeof("null")-1);
		return;
	}
	if( pVal->iFlags & MEMOBJ_BOOL ){
		SyBlobAppend(pOut,pVal->x.iVal ? "true" : "false",pVal->x.iVal ? 4 : 5);
		return;
	}
	if( pVal->iFlags & MEMOBJ_STRING ){
		sxu32 nStr = SyBlobLength(&pVal->sBlob);
		SyBlobAppend(pOut,"'",sizeof(char));
		if( nStr > 0 ){
			SyBlobAppend(pOut,SyBlobData(&pVal->sBlob),(nStr > 10 ? (sxu32)10 : nStr));
		}
		if( nStr > 10 ){
			SyBlobAppend(pOut,"...",sizeof("...")-1);
		}
		SyBlobAppend(pOut,"'",sizeof(char));
		return;
	}
	if( pVal->iFlags & MEMOBJ_HASHMAP ){
		ph7_hashmap *pMap = (ph7_hashmap *)pVal->x.pOther;
		SyBlobAppend(pOut,
			(pMap && pMap->nEntry > 0) ? "[...]" : "[]",
			(pMap && pMap->nEntry > 0) ? sizeof("[...]")-1 : sizeof("[]")-1);
		return;
	}
	if( pVal->iFlags & (MEMOBJ_INT|MEMOBJ_REAL) ){
		/* php prints the value's own string cast, which is where `1.0` reads `1`,
		 * `1e100` reads `1.0E+100` and INF reads `INF`. */
		PH7_MemObjToString(pVal);
		SyBlobAppend(pOut,SyBlobData(&pVal->sBlob),SyBlobLength(&pVal->sBlob));
		return;
	}
	SyBlobAppend(pOut,"<expression>",sizeof("<expression>")-1);
}
/*
 * The text after `= ` in a parameter default.
 *
 * php prints what its compiler FOLDED the expression to, with two deliberate
 * exceptions it leaves unfolded and prints as source: a lone constant reference
 * keeps its NAME (`= M_PI`, `= PHP_INT_MAX`) and a class constant keeps
 * `Class::NAME` as written (`= self::K`, `= MyEnum::Foo`). `X::class` is not
 * one of those -- it folds to the class-name STRING, so it prints `'X'`.
 * Everything it could not reduce is php's `<expression>`.
 */
static void OoDeclDefault(ph7_vm *pVm,ph7_class *pScope,SySet *pByteCode,SyBlob *pOut)
{
	sxu32 nLen = OoDeclDefLength(pByteCode);
	SyString sOne, sTwo;
	if( nLen == 1 ){
		VmInstr *pIn = (VmInstr *)SySetAt(pByteCode,0);
		if( pIn && pIn->iOp == PH7_OP_LOADC && (pIn->iP1 & PH7_LOADC_EXPAND)
		 && OoDeclLiteral(pVm,pIn,&sOne) ){
			/* A constant NAME, as php's compiler resolved it: an unqualified one
			 * names its `use const` import or `current-namespace\NAME` (the
			 * candidate the instruction carries in p3), a qualified one itself. */
			if( pIn->p3 ){
				SyBlobAppend(pOut,(const char *)pIn->p3,SyStrlen((const char *)pIn->p3));
			}else{
				SyBlobAppend(pOut,SyStringData(&sOne),SyStringLength(&sOne));
			}
			return;
		}
	}
	if( nLen == 3 ){
		VmInstr *pCls = (VmInstr *)SySetAt(pByteCode,0);
		VmInstr *pMem = (VmInstr *)SySetAt(pByteCode,1);
		VmInstr *pOp  = (VmInstr *)SySetAt(pByteCode,2);
		if( pOp && pOp->iOp == PH7_OP_MEMBER && pOp->iP1 == 1
		 && pOp->iP2 == PH7_MEMBER_READ
		 && OoDeclLiteral(pVm,pCls,&sOne) && OoDeclLiteral(pVm,pMem,&sTwo) ){
			if( sTwo.nByte == sizeof("class")-1
			 && SyStrnicmp(sTwo.zString,"class",sizeof("class")-1) == 0 ){
				/* `self::class` -- the only ::class spelling the compiler leaves for
				 * the runtime (a named class folds to its own literal, and lands on
				 * the value path below). php folded it too, to the STRING. */
				SyBlob sName;
				ph7_class *pCurr = 0;
				if( pScope ){
					pCurr = (sOne.nByte == sizeof("parent")-1
						&& SyStrnicmp(sOne.zString,"parent",sizeof("parent")-1) == 0)
						? pScope->pBase : pScope;
				}
				if( pCurr ){
					SyBlobInit(&sName,&pVm->sAllocator);
					SyBlobAppend(&sName,"'",sizeof(char));
					SyBlobAppend(&sName,SyStringData(&pCurr->sName),SyStringLength(&pCurr->sName));
					SyBlobAppend(&sName,"'",sizeof(char));
					SyBlobAppend(pOut,SyBlobData(&sName),SyBlobLength(&sName));
					SyBlobRelease(&sName);
					return;
				}
			}else{
				SyBlobAppend(pOut,SyStringData(&sOne),SyStringLength(&sOne));
				SyBlobAppend(pOut,"::",sizeof("::")-1);
				SyBlobAppend(pOut,SyStringData(&sTwo),SyStringLength(&sTwo));
				return;
			}
		}
	}
	if( OoDeclDefFoldable(pByteCode,nLen) ){
		ph7_value sVal;
		int bFolded;
		PH7_MemObjInit(pVm,&sVal);
		bFolded = PH7_VmEvalConstExpr(pVm,pByteCode,&sVal);
		if( bFolded ){
			OoDeclValue(pOut,&sVal);
		}
		PH7_MemObjRelease(&sVal);
		if( bFolded ){
			return;
		}
	}
	SyBlobAppend(pOut,"<expression>",sizeof("<expression>")-1);
}
/*
 * `Owner::name` as a variance sentence prints it. A property HOOK is compiled into
 * a hidden method, and php names it after its property instead -- `J::$p::get`,
 * never `J::__phl_hook_get_p`. A method that returns BY REFERENCE is `& Owner::name`
 * (zend_get_function_declaration's prefix).
 */
static void OoMethodQualName(const SyString *pOwner,ph7_vm_func *pFunc,SyBlob *pOut)
{
	SyString sProp;
	const char *zKind;
	if( pFunc->iFlags & VM_FUNC_REF_RETURN ){
		SyBlobAppend(pOut,"& ",sizeof("& ")-1);
	}
	if( PH7_VmHookSplitName(&pFunc->sName,&sProp,&zKind) ){
		SyBlobFormat(pOut,"%z::$%z::%s",pOwner,&sProp,zKind);
	}else{
		SyBlobFormat(pOut,"%z::%z",pOwner,&pFunc->sName);
	}
}
/*
 * php hands each rendered declaration to its error formatter as a C STRING, so a
 * declaration carrying a NUL byte -- `function f($a = "\0")` -- is cut there and
 * the sentence carries on with what follows it (`A::f($a = '` and then ` in ... on
 * line N`). Reproduced rather than left as a whole-blob write, which is the one
 * shape where the two engines would disagree byte for byte.
 */
static int OoDeclCLen(SyBlob *pDecl)
{
	const char *z = (const char *)SyBlobData(pDecl);
	sxu32 n = SyBlobLength(pDecl), i;
	for( i = 0 ; i < n ; ++i ){
		if( z[i] == 0 ){
			return (int)i;
		}
	}
	return (int)n;
}
/*
 * `(int $a, ?string $b = null): string` -- everything php prints after the
 * method's name. pScope is the class the declaration was written FOR (a trait
 * method's composing class, not the trait), which is what `self` and `parent`
 * resolve against.
 */
PH7_PRIVATE void PH7_ClassRenderDecl(ph7_vm *pVm,ph7_class *pScope,ph7_vm_func *pFunc,SyBlob *pOut)
{
	ph7_vm_func_arg *aArgs = (ph7_vm_func_arg *)SySetBasePtr(&pFunc->aArgs);
	sxu32 nArg = SySetUsed(&pFunc->aArgs);
	sxu32 i,nRequired = 0;
	/* php prints a default only past the last REQUIRED parameter: one declared
	 * optional ahead of a required one is required, and prints as such. */
	for( i = 0 ; i < nArg ; ++i ){
		if( SySetUsed(&aArgs[i].aByteCode) == 0 && !(aArgs[i].iFlags & VM_FUNC_ARG_VARIADIC) ){
			nRequired = i + 1;
		}
	}
	SyBlobAppend(pOut,"(",sizeof(char));
	for( i = 0 ; i < nArg ; ++i ){
		if( i > 0 ){
			SyBlobAppend(pOut,", ",sizeof(", ")-1);
		}
		if( SyStringLength(&aArgs[i].sTypeName) > 0 ){
			OoDeclType(pScope,&aArgs[i].sTypeName,pOut);
			SyBlobAppend(pOut," ",sizeof(char));
		}
		if( aArgs[i].iFlags & VM_FUNC_ARG_BY_REF ){
			SyBlobAppend(pOut,"&",sizeof(char));
		}
		if( aArgs[i].iFlags & VM_FUNC_ARG_VARIADIC ){
			SyBlobAppend(pOut,"...",sizeof("...")-1);
		}
		SyBlobAppend(pOut,"$",sizeof(char));
		SyBlobAppend(pOut,SyStringData(&aArgs[i].sName),SyStringLength(&aArgs[i].sName));
		if( SySetUsed(&aArgs[i].aByteCode) > 0 && i >= nRequired ){
			SyBlobAppend(pOut," = ",sizeof(" = ")-1);
			OoDeclDefault(pVm,pScope,&aArgs[i].aByteCode,pOut);
		}
	}
	SyBlobAppend(pOut,")",sizeof(char));
	if( SyStringLength(&pFunc->sReturnTypeName) > 0 ){
		SyBlobAppend(pOut,": ",sizeof(": ")-1);
		OoDeclType(pScope,&pFunc->sReturnTypeName,pOut);
	}
}
/*
 * ---------------------------------------------------------------------------
 * Method-override compatibility: php's declared-type LATTICE.
 *
 * php rejects an override whose signature is incompatible with the parent's --
 * a return type is COVARIANT (the child may only narrow), a parameter type is
 * CONTRAVARIANT (the child may only widen), and the arity/by-reference shape
 * must let every call the parent accepts reach the child. This used to be a
 * deliberately SKIP-BY-DEFAULT approximation: it decided a bare scalar against a
 * bare scalar and a loaded class against a loaded class, and accepted everything
 * subtle -- a union, an intersection, `mixed`, `object`, `iterable`, `void`,
 * `never`, `self`/`static`, or a variadic signature. Fourteen shapes php refuses
 * compiled here in silence.
 *
 * The lattice below is php's, derived from the oracle: a declared type is a
 * DISJUNCTION of intersection GROUPS, each group a conjunction of ATOMS, and
 *
 *     child ⊆ parent   iff   every child group is a subtype of SOME parent group
 *     Gc ⊆ Gp          iff   every atom of Gp has SOME atom of Gc under it
 *
 * which is all a plain union, an intersection and a DNF type need between them.
 * `bUnknown` is what is left of the old skip: a shape this cannot model (a type
 * naming a class no autoload-free lookup finds, `parent` with no base, more
 * atoms than the bound) is still ACCEPTED, because refusing valid php is the
 * one failure mode that matters here.
 * ---------------------------------------------------------------------------
 */
#define OVB_INT      0x0001
#define OVB_FLOAT    0x0002
#define OVB_STRING   0x0004
#define OVB_BOOL     0x0008
#define OVB_FALSE    0x0010
#define OVB_TRUE     0x0020
#define OVB_ARRAY    0x0040
#define OVB_OBJECT   0x0080  /* the `object` pseudo-type: every class at once */
#define OVB_CALLABLE 0x0100
#define OVB_NULL     0x0200
#define OVB_VOID     0x0400
#define OVB_STATIC   0x0800  /* `static`: the CALLED class of the declaring one */
#define OVB_CLS      0x1000  /* a named class/interface, resolved into pCls */
#define OV_MAX_ATOM  16      /* bounds the on-stack atom array; over it, bUnknown */

typedef struct OvAtom OvAtom;
struct OvAtom {
	sxu32 nBit;      /* OVB_* */
	ph7_class *pCls; /* the class, when nBit == OVB_CLS; 0 for one nothing has loaded */
	const SyString *pName; /* ...whose resolved NAME is then all there is */
	sxu32 nGroup;    /* intersection group: atoms sharing one are ANDed */
};
typedef struct OvType OvType;
struct OvType {
	int bAbsent;  /* no declared type at all -- not a type, an ABSENCE (see below) */
	int bMixed;   /* `mixed`: the top type */
	int bNever;   /* `never`: the bottom type, a subtype of everything */
	int bUnknown; /* a shape this lattice does not model -- accept whatever it meets */
	int bUnres;   /* some class atom names a class nothing has loaded (pCls == 0) */
	int nAtom;
	sxu32 nNextGroup;
	OvAtom a[OV_MAX_ATOM];
};
static void OvInit(OvType *pT)
{
	SyZero(pT,sizeof(*pT));
}
static void OvAddAtom(OvType *pT,sxu32 nBit,ph7_class *pCls,sxu32 nGroup)
{
	if( pT->nAtom >= OV_MAX_ATOM ){
		pT->bUnknown = 1;
		return;
	}
	pT->a[pT->nAtom].nBit = nBit;
	pT->a[pT->nAtom].pCls = pCls;
	pT->a[pT->nAtom].pName = 0;
	pT->a[pT->nAtom].nGroup = nGroup;
	pT->nAtom++;
	if( nGroup >= pT->nNextGroup ){
		pT->nNextGroup = nGroup + 1;
	}
}
/* One atom written as a NAME: a class, or one of the pseudo-types php parses as
 * a class-name atom. `iterable` is TWO types, so it contributes two atoms in two
 * groups -- it is a union, never an intersection member (php forbids the latter). */
static void OvAddName(ph7_vm *pVm,ph7_class *pScope,OvType *pT,const SyString *pName,sxu32 nGroup)
{
	static const struct { const char *z; sxu32 n; sxu32 nBit; } aWord[] = {
		{ "callable",8, OVB_CALLABLE }, { "false",5, OVB_FALSE }, { "true",4, OVB_TRUE },
		{ "object",6, OVB_OBJECT },     { "null",4,  OVB_NULL },  { "void",4,  OVB_VOID },
		{ "static",6, OVB_STATIC },     { "int",3,   OVB_INT },   { "float",5, OVB_FLOAT },
		{ "string",6, OVB_STRING },     { "bool",4,  OVB_BOOL },  { "array",5, OVB_ARRAY }
	};
	const char *z = SyStringData(pName);
	sxu32 n = SyStringLength(pName), i;
	SyHashEntry *pE;
	if( n < 1 ){
		pT->bUnknown = 1;
		return;
	}
	if( n == sizeof("mixed")-1 && SyStrnicmp(z,"mixed",n) == 0 ){
		pT->bMixed = 1;
		return;
	}
	if( n == sizeof("never")-1 && SyStrnicmp(z,"never",n) == 0 ){
		pT->bNever = 1;
		return;
	}
	if( n == sizeof("iterable")-1 && SyStrnicmp(z,"iterable",n) == 0 ){
		ph7_class *pTrav = PH7_VmExtractClass(pVm,"Traversable",sizeof("Traversable")-1,FALSE,0);
		if( pTrav == 0 ){
			pT->bUnknown = 1;
			return;
		}
		OvAddAtom(pT,OVB_ARRAY,0,pT->nNextGroup);
		OvAddAtom(pT,OVB_CLS,pTrav,pT->nNextGroup);
		return;
	}
	for( i = 0 ; i < SX_ARRAYSIZE(aWord) ; ++i ){
		if( n == aWord[i].n && SyStrnicmp(z,aWord[i].z,n) == 0 ){
			OvAddAtom(pT,aWord[i].nBit,0,nGroup);
			return;
		}
	}
	if( n == sizeof("self")-1 && SyStrnicmp(z,"self",n) == 0 ){
		if( pScope == 0 ){
			pT->bUnknown = 1;
			return;
		}
		OvAddAtom(pT,OVB_CLS,pScope,nGroup);
		return;
	}
	if( n == sizeof("parent")-1 && SyStrnicmp(z,"parent",n) == 0 ){
		if( pScope == 0 || pScope->pBase == 0 ){
			pT->bUnknown = 1;
			return;
		}
		OvAddAtom(pT,OVB_CLS,pScope->pBase,nGroup);
		return;
	}
	/* A real class name, resolved WITHOUT autoloading: a miss is a forward
	 * reference or a class no lookup can produce. It stays an atom of its own,
	 * known only by name -- php's unresolved class, which still decides every
	 * question its name or its being SOME class answers (OvCheck). */
	pE = PH7_VmClassEntry(pVm,z,n);
	if( pE == 0 ){
		/* ...except the class being declared, which is not filed yet while its
		 * own inheritance runs. */
		if( pScope != 0 && SyStringLength(&pScope->sName) == n
		 && SyStrnicmp(SyStringData(&pScope->sName),z,n) == 0 ){
			OvAddAtom(pT,OVB_CLS,pScope,nGroup);
			return;
		}
		/* ...and a class whose own pairs are settling further out, which is
		 * linked in every way this lattice asks about (PH7_ClassSettleObligations). */
		{
			VmClassObligeSet *pSet;
			for( pSet = pVm->pSettling ; pSet ; pSet = pSet->pOuter ){
				ph7_class *pNear = pSet->pClass;
				if( pNear && SyStringLength(&pNear->sName) == n
				 && SyStrnicmp(SyStringData(&pNear->sName),z,n) == 0 ){
					OvAddAtom(pT,OVB_CLS,pNear,nGroup);
					return;
				}
			}
		}
		i = (sxu32)pT->nAtom;
		OvAddAtom(pT,OVB_CLS,0,nGroup);
		if( (sxu32)pT->nAtom > i ){
			pT->a[i].pName = pName;
			pT->bUnres = 1;
		}
		return;
	}
	OvAddAtom(pT,OVB_CLS,(ph7_class *)pE->pUserData,nGroup);
}
/* One atom given as a MEMOBJ_* code plus, for SXU32_HIGH, its name. */
static void OvAddCode(ph7_vm *pVm,ph7_class *pScope,OvType *pT,sxu32 nType,
	const SyString *pName,sxu32 nGroup)
{
	switch( nType ){
	case MEMOBJ_INT:     OvAddAtom(pT,OVB_INT,0,nGroup);    return;
	case MEMOBJ_REAL:    OvAddAtom(pT,OVB_FLOAT,0,nGroup);  return;
	case MEMOBJ_STRING:  OvAddAtom(pT,OVB_STRING,0,nGroup); return;
	case MEMOBJ_BOOL:    OvAddAtom(pT,OVB_BOOL,0,nGroup);   return;
	case MEMOBJ_HASHMAP: OvAddAtom(pT,OVB_ARRAY,0,nGroup);  return;
	case MEMOBJ_OBJ:     OvAddAtom(pT,OVB_OBJECT,0,nGroup); return;
	case MEMOBJ_VOID:    OvAddAtom(pT,OVB_VOID,0,nGroup);   return;
	case MEMOBJ_NEVER:   pT->bNever = 1;                    return;
	/* php 8.2's standalone `null`, which the parser records BOTH as this code and
	 * as the nullable flag; the second atom the flag adds is the same type. */
	case MEMOBJ_NULL:    OvAddAtom(pT,OVB_NULL,0,nGroup);   return;
	default: break;
	}
	if( nType == SXU32_HIGH ){
		OvAddName(pVm,pScope,pT,pName,nGroup);
		return;
	}
	pT->bUnknown = 1;
}
/*
 * The union alternatives, or the single type, of one declaration.
 *
 * The stored intersection-group ids are RE-MAPPED rather than used as they come:
 * `iterable` is an alternative that expands into TWO groups of its own, so a
 * later alternative's stored id would otherwise land in the group Traversable
 * had just been given and read as `Traversable&int`. A group with more than one
 * member is an intersection, which `iterable` may not appear in at all (php
 * refuses `iterable&X`) -- if one ever did, the whole type is undecidable.
 */
static void OvFromDecl(ph7_vm *pVm,ph7_class *pScope,OvType *pT,sxu32 nType,
	const SyString *pClass,SySet *pAlts,int bNullable)
{
	OvInit(pT);
	if( SySetUsed(pAlts) > 0 ){
		ph7_type_alt *aAlt = (ph7_type_alt *)SySetBasePtr(pAlts);
		sxu32 aMap[PHL_UNION_MAX_ALTS];
		sxu32 aCount[PHL_UNION_MAX_ALTS];
		sxu32 i, n = SySetUsed(pAlts);
		for( i = 0 ; i < PHL_UNION_MAX_ALTS ; ++i ){
			aMap[i] = SXU32_HIGH;
			aCount[i] = 0;
		}
		for( i = 0 ; i < n ; ++i ){
			if( aAlt[i].nGroup >= PHL_UNION_MAX_ALTS ){
				pT->bUnknown = 1;
				return;
			}
			aCount[aAlt[i].nGroup]++;
		}
		for( i = 0 ; i < n ; ++i ){
			sxu32 g = aAlt[i].nGroup;
			int bIter = ( aAlt[i].nType == SXU32_HIGH
				&& SyStringLength(&aAlt[i].sClass) == sizeof("iterable")-1
				&& SyStrnicmp(SyStringData(&aAlt[i].sClass),"iterable",sizeof("iterable")-1) == 0 );
			if( bIter && aCount[g] > 1 ){
				pT->bUnknown = 1;
				return;
			}
			if( aMap[g] == SXU32_HIGH ){
				aMap[g] = pT->nNextGroup;
				pT->nNextGroup++;
			}
			OvAddCode(pVm,pScope,pT,aAlt[i].nType,&aAlt[i].sClass,aMap[g]);
		}
	}else if( nType != 0 ){
		OvAddCode(pVm,pScope,pT,nType,pClass,pT->nNextGroup);
	}
	if( bNullable ){
		OvAddAtom(pT,OVB_NULL,0,pT->nNextGroup);
	}
	/* Nothing written at all: an ABSENCE, which is not the same as `mixed` --
	 * php skips the check on the side that has none, so a missing PARAMETER type
	 * accepts any parent and a missing RETURN type is refused under a declared
	 * one (`f(): int` overridden by `f()` is a fatal, `f(): mixed` is not). */
	if( pT->nAtom == 0 && !pT->bMixed && !pT->bNever && !pT->bUnknown ){
		pT->bAbsent = 1;
	}
}
static void OvFromArg(ph7_vm *pVm,ph7_class *pScope,ph7_vm_func_arg *pA,OvType *pT)
{
	OvFromDecl(pVm,pScope,pT,pA->nType,&pA->sClass,&pA->aUnionAlts,
		(pA->iFlags & VM_FUNC_ARG_NULLABLE) != 0);
}
static void OvFromReturn(ph7_vm *pVm,ph7_class *pScope,ph7_vm_func *pF,OvType *pT)
{
	OvFromDecl(pVm,pScope,pT,pF->nReturnType,&pF->sReturnClass,&pF->aReturnUnion,
		(pF->iFlags & VM_FUNC_RETURN_NULLABLE) != 0);
}
/*
 * Is the single atom *pC under the single atom *pP? `object` is over every class
 * (and over `static`, which IS one), `bool` is over `false` and `true`, and
 * `static` is under any class the declaring class is an instance of -- but
 * nothing except another `static` is under IT, since the called class may be a
 * subclass nobody has written yet.
 */
/* pC is under the class pP: an instance of it, or -- for Stringable -- a class
 * declaring __toString, which php makes Stringable from its declaration on
 * (this linker adds the interface after the class's own overrides are checked) */
static int OvClassUnder(ph7_class *pC,ph7_class *pP)
{
	if( PH7_VmInstanceOf(pC,pP) ){
		return 1;
	}
	return pP->sName.nByte == sizeof("Stringable")-1
		&& SyStrnicmp(pP->sName.zString,"Stringable",sizeof("Stringable")-1) == 0
		&& SyHashGet(&pC->hMethod,"__toString",sizeof("__toString")-1) != 0;
}
static int OvAtomLE(const OvAtom *pC,const OvAtom *pP,ph7_class *pSubScope,int bHope)
{
	if( pP->nBit == OVB_CLS && pC->nBit == OVB_CLS && (pP->pCls == 0 || pC->pCls == 0) ){
		/* An unloaded class is under itself by NAME (php's case-insensitive
		 * shortcut, taken before any lookup) and is otherwise whatever bHope says. */
		if( pP->pCls == 0 && pC->pCls == 0 && SyStringLength(pP->pName) == SyStringLength(pC->pName)
		 && SyStrnicmp(SyStringData(pP->pName),SyStringData(pC->pName),SyStringLength(pP->pName)) == 0 ){
			return 1;
		}
		return bHope;
	}
	if( pP->nBit == OVB_OBJECT ){
		if( pC->nBit == OVB_CLS && pC->pCls == 0 ){
			/* Any class is an object, but php still LOOKS the name up (for named
			 * types that may one day be no class), so one nothing has loaded is
			 * unresolved under `object` too: "Could not check compatibility" */
			return bHope;
		}
		return pC->nBit == OVB_OBJECT || pC->nBit == OVB_CLS || pC->nBit == OVB_STATIC;
	}
	if( pP->nBit == OVB_BOOL ){
		return pC->nBit == OVB_BOOL || pC->nBit == OVB_FALSE || pC->nBit == OVB_TRUE;
	}
	if( pP->nBit == OVB_CALLABLE && pC->nBit == OVB_CLS ){
		/* Closure is the one class php puts under `callable` -- not one with an
		 * __invoke() -- and an unloaded name is whatever bHope says */
		if( pC->pCls == 0 ){
			return bHope;
		}
		return pC->pCls->sName.nByte == sizeof("Closure")-1
			&& SyStrnicmp(pC->pCls->sName.zString,"Closure",sizeof("Closure")-1) == 0;
	}
	if( pP->nBit == OVB_STATIC ){
		if( pC->nBit == OVB_STATIC ){
			return 1;
		}
		/* php's one exception, and a library really writes it: in a FINAL class
		 * `self` IS `static`, because no subclass can ever exist for the called
		 * class to be. It is the class ITSELF and nothing else -- naming the
		 * PARENT is still a fatal, even from a final child (an enum carries the
		 * final flag, so its own name works the same way). */
		if( pC->nBit == OVB_CLS && pSubScope != 0 && pC->pCls == pSubScope
		 && (pSubScope->iFlags & PH7_CLASS_FINAL) != 0 ){
			return 1;
		}
		return 0;
	}
	if( pP->nBit == OVB_CLS ){
		if( pC->nBit == OVB_CLS ){
			return OvClassUnder(pC->pCls,pP->pCls);
		}
		if( pC->nBit == OVB_STATIC ){
			if( pP->pCls == 0 ){
				return bHope;
			}
			return (pSubScope && OvClassUnder(pSubScope,pP->pCls)) ? 1 : 0;
		}
		return 0;
	}
	return pC->nBit == pP->nBit;
}
/* Gc ⊆ Gp: every atom of the parent group has some atom of the child group under
 * it (an intersection is under X as soon as ONE of its members is). */
static int OvGroupLE(const OvType *pC,sxu32 gC,const OvType *pP,sxu32 gP,ph7_class *pSubScope,int bHope)
{
	int i, j;
	for( j = 0 ; j < pP->nAtom ; ++j ){
		int bCovered = 0;
		if( pP->a[j].nGroup != gP ){
			continue;
		}
		for( i = 0 ; i < pC->nAtom && !bCovered ; ++i ){
			if( pC->a[i].nGroup == gC && OvAtomLE(&pC->a[i],&pP->a[j],pSubScope,bHope) ){
				bCovered = 1;
			}
		}
		if( !bCovered ){
			return 0;
		}
	}
	return 1;
}
/* child ⊆ parent (pSubScope is the SUBTYPE side's declaring class, which is what
 * a `static` atom there stands for). Both are normalized and neither is
 * absent/mixed/never/unknown -- OvCheck settled those. */
static int OvSubtype(const OvType *pC,const OvType *pP,ph7_class *pSubScope,int bHope)
{
	sxu32 gC, gP;
	int bAnyC = 0;
	for( gC = 0 ; gC < pC->nNextGroup ; ++gC ){
		int i, bHasC = 0, bCovered = 0;
		for( i = 0 ; i < pC->nAtom ; ++i ){
			if( pC->a[i].nGroup == gC ){ bHasC = 1; break; }
		}
		if( !bHasC ){
			continue;
		}
		bAnyC = 1;
		for( gP = 0 ; gP < pP->nNextGroup && !bCovered ; ++gP ){
			int j, bHasP = 0;
			for( j = 0 ; j < pP->nAtom ; ++j ){
				if( pP->a[j].nGroup == gP ){ bHasP = 1; break; }
			}
			if( bHasP && OvGroupLE(pC,gC,pP,gP,pSubScope,bHope) ){
				bCovered = 1;
			}
		}
		if( !bCovered ){
			return 0;
		}
	}
	return bAnyC;
}
#define OV_OK    0 /* the pair is compatible */
#define OV_BAD   1 /* php refuses it */
#define OV_UNRES 2 /* only a class nothing has loaded yet can decide it */
/*
 * One declared-type pair, in one variance direction. bCovariant = 1 for a return
 * type (the child must be UNDER the parent), 0 for a parameter (over it).
 *
 * The two ABSENCES are asymmetric and that asymmetry is php's: the side with no
 * declared type is simply not checked, so a parameter the CHILD left untyped is
 * always fine and a return the child left untyped is a fatal under any declared
 * parent -- `mixed` included, even though `mixed` is the top type.
 */
static int OvCheck(const OvType *pP,const OvType *pC,int bCovariant,
	ph7_class *pParentScope,ph7_class *pChildScope)
{
	const OvType *pSub = bCovariant ? pC : pP;   /* must be the subtype */
	const OvType *pSup = bCovariant ? pP : pC;
	/* `static` is decided against the scope of whichever side is the SUBTYPE --
	 * the class whose called-class it stands for. */
	ph7_class *pSubScope = bCovariant ? pChildScope : pParentScope;
	int bSubVoid, bSupVoid, i;
	if( bCovariant && pP->bAbsent ){
		return OV_OK;   /* nothing to be under */
	}
	if( bCovariant && pC->bAbsent ){
		/* The ONE place an absent type is not simply the top type: a child that
		 * declares no RETURN type is refused under any parent that declares one,
		 * `mixed` included. Everywhere else absence reads as `mixed` below. */
		return OV_BAD;
	}
	if( !bCovariant && pC->bAbsent ){
		return OV_OK;   /* an untyped parameter accepts whatever the parent's did */
	}
	if( pP->bUnknown || pC->bUnknown ){
		return OV_OK;   /* a shape this lattice does not model -- accept */
	}
	/* `void` pairs with `void` and with nothing else -- not even with `mixed`,
	 * which is over every other type. Decided before the top/bottom shortcuts. */
	bSubVoid = bSupVoid = 0;
	for( i = 0 ; i < pSub->nAtom ; ++i ){ if( pSub->a[i].nBit == OVB_VOID ) bSubVoid = 1; }
	for( i = 0 ; i < pSup->nAtom ; ++i ){ if( pSup->a[i].nBit == OVB_VOID ) bSupVoid = 1; }
	if( bSubVoid != bSupVoid && !pSub->bNever ){
		return OV_BAD;
	}
	if( pSub->bNever ){
		return OV_OK;   /* the bottom type is under everything */
	}
	if( pSup->bMixed || pSup->bAbsent ){
		return OV_OK;   /* ...and the top type is over everything */
	}
	if( pSub->bMixed || pSub->bAbsent || pSup->bNever ){
		return OV_BAD;
	}
	/* An unloaded class is decided both ways: as a class that is under nothing
	 * it is not named, then as one that could be under any. Holding the first
	 * way is php's success, failing the second its error -- a `null` or an
	 * `int` no class can stand for -- and between them is php's UNRESOLVED. */
	if( OvSubtype(pSub,pSup,pSubScope,0) ){
		return OV_OK;
	}
	if( (pSub->bUnres || pSup->bUnres) && OvSubtype(pSub,pSup,pSubScope,1) ){
		return OV_UNRES;
	}
	return OV_BAD;
}
/*
 * A set hook's parameter is a CONTRAVARIANT position against its property's type:
 * php refuses one that does not accept every value the property can hold, so
 * `int $x { set(string $v) }` and `?int $x { set(int $v) }` are "must be
 * compatible with property type" while `set(int|string $v)` and `set(mixed $v)`
 * are not. FALSE only for a pair the lattice refuses outright.
 */
static void OvNoteUnres(ph7_gen_state *pGen,const OvType *pSub,const OvType *pSup);
static void OvRecordOblige(ph7_gen_state *pGen,ph7_class *pBase,ph7_class *pSub,
	void *pParent,void *pChild,int bProp,int bCtorExempt);
/*
 * The same pair at COMPILE time, where a class it names may not be loaded yet.
 * Such a pair is php's variance obligation: the class is linked where its
 * statement runs, the names are autoloaded there -- the property's type first --
 * and the pair is asked again (OoSettleObligations), refused if still open. With
 * no obligation set to keep it (`-l`, a check compile) it is let through, as
 * php's lint, which links nothing, lets it through.
 */
PH7_PRIVATE int PH7_ClassHookParamCheck(ph7_gen_state *pGen,ph7_class *pClass,ph7_class_attr *pAttr,
	ph7_class_method *pMeth)
{
	ph7_vm *pVm = pGen->pVm;
	ph7_class *pScope = VmHintScopeDeclared(pClass);
	ph7_vm_func_arg *pArg = (ph7_vm_func_arg *)SySetBasePtr(&pMeth->sFunc.aArgs);
	OvType sP,sC;
	int iRes;
	if( SySetUsed(&pMeth->sFunc.aArgs) < 1 ){
		return 1;
	}
	OvFromDecl(pVm,pScope,&sP,pAttr->nType,&pAttr->sClass,&pAttr->aUnionAlts,
		(pAttr->iFlags & PH7_CLASS_ATTR_NULLABLE) != 0);
	OvFromArg(pVm,pScope,pArg,&sC);
	iRes = OvCheck(&sP,&sC,/* bCovariant */ 0,pScope,pScope);
	if( iRes == OV_UNRES ){
		if( pGen->bObligeRun ){
			return 0;   /* settling: what stays unresolved is refused */
		}
		if( pGen->pOblige ){
			OvNoteUnres(&(*pGen),&sP,&sC);
			OvRecordOblige(&(*pGen),pClass,pClass,pAttr,pMeth,2,0);
		}
		return 1;
	}
	return iRes != OV_BAD;
}
PH7_PRIVATE int PH7_ClassHookParamAccepts(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,
	ph7_vm_func_arg *pArg)
{
	ph7_class *pScope = VmHintScopeDeclared(pClass);
	OvType sP,sC;
	OvFromDecl(pVm,pScope,&sP,pAttr->nType,&pAttr->sClass,&pAttr->aUnionAlts,
		(pAttr->iFlags & PH7_CLASS_ATTR_NULLABLE) != 0);
	OvFromArg(pVm,pScope,pArg,&sC);
	return OvCheck(&sP,&sC,/* bCovariant */ 0,pScope,pScope) != OV_BAD;
}
/*
 * A pair left UNRESOLVED is php's variance obligation: the class is declared
 * where its statement runs, and every name the check could not look up is
 * autoloaded there before the pair is asked again. These keep the names, in the
 * order php's checker asks for them -- the SUBTYPE side of a pair first, then
 * the side it must be under -- and say which one a still-open pair names.
 */
static const SyString * OvFirstUnres(const OvType *pSub,const OvType *pSup)
{
	const OvType *aSide[2];
	int i, k;
	aSide[0] = pSub;
	aSide[1] = pSup;
	for( k = 0 ; k < 2 ; ++k ){
		for( i = 0 ; i < aSide[k]->nAtom ; ++i ){
			if( aSide[k]->a[i].nBit == OVB_CLS && aSide[k]->a[i].pCls == 0 ){
				return aSide[k]->a[i].pName;
			}
		}
	}
	return 0;
}
static void OvNoteUnres(ph7_gen_state *pGen,const OvType *pSub,const OvType *pSup)
{
	const OvType *aSide[2];
	SySet *pNames;
	int i, k;
	if( pGen->pOblige == 0 ){
		return;
	}
	pNames = &pGen->pOblige->aName;
	aSide[0] = pSub;
	aSide[1] = pSup;
	for( k = 0 ; k < 2 ; ++k ){
		for( i = 0 ; i < aSide[k]->nAtom ; ++i ){
			const SyString *pName = aSide[k]->a[i].pName;
			SyString *aHave = (SyString *)SySetBasePtr(pNames);
			sxu32 n;
			if( aSide[k]->a[i].nBit != OVB_CLS || aSide[k]->a[i].pCls != 0 || pName == 0 ){
				continue;
			}
			for( n = 0 ; n < SySetUsed(pNames) ; ++n ){
				if( aHave[n].nByte == pName->nByte
				 && SyStrnicmp(aHave[n].zString,pName->zString,pName->nByte) == 0 ){
					break;
				}
			}
			if( n >= SySetUsed(pNames) ){
				SySetPut(pNames,(const void *)pName);
			}
		}
	}
}
static void OvRecordOblige(ph7_gen_state *pGen,ph7_class *pBase,ph7_class *pSub,
	void *pParent,void *pChild,int bProp,int bCtorExempt)
{
	VmClassOblige sRec;
	if( pGen->pOblige == 0 ){
		return;
	}
	sRec.pBase = pBase;
	sRec.pSub = pSub;
	sRec.pParent = pParent;
	sRec.pChild = pChild;
	sRec.bProp = (sxu8)bProp;   /* 0 a method's pair, 1 a property's, 2 a set hook's, 3 a constant's */
	sRec.bCtorExempt = (sxu8)bCtorExempt;
	SySetPut(&pGen->pOblige->aOblige,(const void *)&sRec);
}
/*
 * ---------------------------------------------------------------------------
 * The ARITY half, which is not the type lattice's: php asks whether every call
 * the parent's declaration accepts can reach the child.
 * ---------------------------------------------------------------------------
 */
/* php's required_num_args: how many arguments a caller MUST supply. */
static sxu32 OvReqArgs(ph7_vm_func *pF)
{
	ph7_vm_func_arg *a = (ph7_vm_func_arg *)SySetBasePtr(&pF->aArgs);
	sxu32 n = SySetUsed(&pF->aArgs), i, nReq = 0;
	for( i = 0 ; i < n ; ++i ){
		if( (a[i].iFlags & VM_FUNC_ARG_VARIADIC) || SySetUsed(&a[i].aByteCode) > 0 ){
			continue; /* a variadic tail and a defaulted parameter are both optional */
		}
		nReq = i + 1;
	}
	return nReq;
}
static int OvIsVariadic(ph7_vm_func *pF)
{
	ph7_vm_func_arg *a = (ph7_vm_func_arg *)SySetBasePtr(&pF->aArgs);
	sxu32 n = SySetUsed(&pF->aArgs);
	return n > 0 && (a[n-1].iFlags & VM_FUNC_ARG_VARIADIC) != 0;
}
/* The parameter that ANSWERS position i: the one declared there, or the variadic
 * tail, which keeps answering for every position past its own. */
static ph7_vm_func_arg * OvArgAt(ph7_vm_func *pF,sxu32 i)
{
	ph7_vm_func_arg *a = (ph7_vm_func_arg *)SySetBasePtr(&pF->aArgs);
	sxu32 n = SySetUsed(&pF->aArgs);
	if( i < n ){
		return &a[i];
	}
	if( n > 0 && (a[n-1].iFlags & VM_FUNC_ARG_VARIADIC) ){
		return &a[n-1];
	}
	return 0;
}
/*
 * php's PROTOTYPE of the constructor pMeth, as pClass holds it: the abstract
 * constructor it implements, from a base class or an interface, or NULL. php
 * threads that prototype down the chain -- a concrete override inherits its
 * parent's -- and judges every later override against it rather than against the
 * concrete parent the variance exemption would wave through. So `C::__construct()`
 * under `B`'s concrete `__construct(int $a)` over `A`'s abstract one is checked
 * against `A::__construct(int $a)`, however many classes stand between. The root
 * wins: an abstract restatement in between takes ITS prototype too. An interface
 * the declaring class implements states the prototype last, as php sets it last.
 */
static ph7_class_method * OoCtorProto(ph7_class *pClass,ph7_class_method *pMeth,
	ph7_class **ppOwner)
{
	ph7_class_method *pProto = 0, *pUp;
	ph7_class *pDecl = pClass, **apIface;
	sxu32 n;
	/* the class that DECLARED pMeth: an inherited one is the same struct above */
	while( pDecl->pBase && PH7_ClassExtractMethod(pDecl->pBase,"__construct",
		sizeof("__construct")-1) == pMeth ){
		pDecl = pDecl->pBase;
	}
	if( pDecl->pBase && (pUp = PH7_ClassExtractMethod(pDecl->pBase,"__construct",
		sizeof("__construct")-1)) != 0 ){
		ph7_class *pOwner = pDecl->pBase;
		ph7_class_method *pRoot = OoCtorProto(pDecl->pBase,pUp,&pOwner);
		if( pRoot == 0 ){
			pRoot = pUp;
			pOwner = pDecl->pBase;
		}
		if( pRoot->iFlags & PH7_CLASS_ATTR_ABSTRACT ){
			pProto = pRoot;
			*ppOwner = pOwner;
		}
	}
	apIface = (ph7_class **)SySetBasePtr(&pDecl->aInterface);
	for( n = 0 ; n < SySetUsed(&pDecl->aInterface) ; ++n ){
		pUp = PH7_ClassExtractMethod(apIface[n],"__construct",sizeof("__construct")-1);
		if( pUp && pUp != pMeth ){
			pProto = pUp;
			*ppOwner = apIface[n];
		}
	}
	return pProto;
}
/*
 * The trait a composed method is NAMED after: the one pClass used that carries
 * it. php re-scopes a trait's methods to whatever composes them, so a method
 * `trait O { use I; }` flattened is O's by the time a class uses O.
 */
static ph7_class * OoTraitCarrying(ph7_class *pClass,ph7_class_method *pMeth)
{
	ph7_class **apTrait = (ph7_class **)SySetBasePtr(&pClass->aTrait);
	SyString *pName = &pMeth->sFunc.sName;
	sxu32 n;
	for( n = 0 ; n < SySetUsed(&pClass->aTrait) ; ++n ){
		if( PH7_ClassExtractMethod(apTrait[n],pName->zString,pName->nByte) == pMeth ){
			return apTrait[n];
		}
	}
	return (ph7_class *)pMeth->sFunc.pUserData;
}
/*
 * A NATIVE declaration's type TEXT into the lattice: `?T` or `A|B|...`, which is
 * every shape php's own stubs write for a parameter or a return. A DNF group or
 * an intersection is a shape none of them uses, and is accepted (bUnknown), as
 * is a class this build never loaded: its atom would point into aPiece[], which
 * dies with the caller long before an unresolved-class sentence could print it.
 */
static void OvFromText(ph7_vm *pVm,ph7_class *pScope,OvType *pT,const char *z,int n,
	SyString aPiece[OV_MAX_ATOM])
{
	const char *zEnd = &z[n];
	int nPiece = 0;
	OvInit(pT);
	if( z < zEnd && z[0] == '@' ){
		z++;   /* the tentative marker is not part of the type */
	}
	if( z < zEnd && z[0] == '?' ){
		OvAddAtom(pT,OVB_NULL,0,pT->nNextGroup);
		z++;
	}
	while( z < zEnd && !pT->bUnknown ){
		const char *zStop = z;
		while( zStop < zEnd && zStop[0] != '|' ){
			if( zStop[0] == '(' || zStop[0] == '&' ){
				pT->bUnknown = 1;
			}
			zStop++;
		}
		if( nPiece >= OV_MAX_ATOM ){
			pT->bUnknown = 1;
			break;
		}
		SyStringInitFromBuf(&aPiece[nPiece],z,(sxu32)(zStop - z));
		OvAddName(pVm,pScope,pT,&aPiece[nPiece],pT->nNextGroup);
		if( pT->bUnres ){
			pT->bUnknown = 1;
		}
		nPiece++;
		z = zStop < zEnd ? zStop + 1 : zEnd;
	}
	if( pT->nAtom == 0 && !pT->bMixed && !pT->bNever && !pT->bUnknown ){
		pT->bAbsent = 1;
	}
}
/*
 * `(mixed $key): mixed` -- a NATIVE method's declaration as php's variance
 * sentences print it, from the signature table's text: the `~` type marker gone,
 * a string default in the stub's double quotes,
 * `= !` (declared required) printing no default and `= ?` (optional, nothing
 * printable) php's own `= <default>`, and a tentative return type printed as the
 * type it is.
 */
static void OoRenderNativeDecl(ph7_vm *pVm,ph7_user_func *pNative,SyBlob *pOut)
{
	ph7_sig_param sArg;
	int i, nArg;
	const char *zRet = pNative->zRet;
	SyZero(&sArg,sizeof(sArg));
	nArg = PH7_NativeSigParam(pNative->zSig,-1,&sArg);
	SyBlobAppend(pOut,"(",sizeof(char));
	for( i = 0 ; i < nArg ; ++i ){
		PH7_NativeSigParam(pNative->zSig,i,&sArg);
		if( i > 0 ){
			SyBlobAppend(pOut,", ",sizeof(", ")-1);
		}
		if( SyStringLength(&sArg.sType) > 0 ){
			SyBlobAppend(pOut,SyStringData(&sArg.sType),SyStringLength(&sArg.sType));
			SyBlobAppend(pOut," ",sizeof(char));
		}
		if( sArg.bByRef ){
			SyBlobAppend(pOut,"&",sizeof(char));
		}
		if( sArg.bVariadic ){
			SyBlobAppend(pOut,"...",sizeof("...")-1);
		}
		SyBlobAppend(pOut,"$",sizeof(char));
		SyBlobAppend(pOut,SyStringData(&sArg.sName),SyStringLength(&sArg.sName));
		if( sArg.bOptional && !sArg.bVariadic ){
			SyBlobAppend(pOut," = ",sizeof(" = ")-1);
			if( SyStringLength(&sArg.sDef) > 0 ){
				PH7_NativeSigDefaultText(pVm,&sArg.sDef,pOut);
			}else{
				SyBlobAppend(pOut,"<default>",sizeof("<default>")-1);
			}
		}
	}
	SyBlobAppend(pOut,")",sizeof(char));
	if( zRet && zRet[0] ){
		if( zRet[0] == '@' ){
			zRet++;
		}
		SyBlobFormat(pOut,": %s",zRet);
	}
}
/*
 * php's TENTATIVE return type: the `@`-marked zRet of a native method. A user
 * override that leaves it out, or declares one php's covariance refuses, is not
 * the fatal a declared return type would make it -- it is an E_DEPRECATED at the
 * child's declaration, unless the child carries `#[\ReturnTypeWillChange]`:
 *
 *   Return type of B::count() should either be compatible with
 *   Countable::count(): int, or the #[\ReturnTypeWillChange] attribute should be
 *   used to temporarily suppress the notice
 *
 * Asked only once the parameters were judged compatible (OoNativeParamsBad),
 * as php asks it: a parameter refusal is the fatal whatever the return says.
 */
static sxi32 OoTentativeReturnCheck(ph7_gen_state *pGen,ph7_class *pParentName,
	ph7_class *pParentOwner,ph7_vm_func *pPF,ph7_class *pChildName,
	ph7_class *pChildOwner,ph7_class_method *pChild)
{
	static const char zWill[] = "ReturnTypeWillChange";
	ph7_vm *pVm = pGen->pVm;
	ph7_vm_func *pCF = &pChild->sFunc;
	ph7_attribute *aAttr = (ph7_attribute *)SySetBasePtr(&pCF->aAttrs);
	SyString aPiece[OV_MAX_ATOM];
	const char *zRet;
	OvType sP, sC;
	sxu32 n;
	if( pGen->bDeclCheck || pPF->pNative == 0 || SyStringLength(&pPF->sReturnTypeName) > 0 ){
		return SXRET_OK;   /* a deferred declaration's check links nothing */
	}
	zRet = pPF->pNative->zRet;
	if( zRet == 0 || zRet[0] != '@' ){
		return SXRET_OK;   /* none, or a real one, which OoNativeReturnBad judged */
	}
	zRet++;
	for( n = 0 ; n < SySetUsed(&pCF->aAttrs) ; ++n ){
		if( aAttr[n].sName.nByte == sizeof(zWill)-1
		 && SyStrnicmp(aAttr[n].sName.zString,zWill,sizeof(zWill)-1) == 0 ){
			return SXRET_OK;
		}
	}
	OvFromText(pVm,pParentOwner,&sP,zRet,(int)SyStrlen(zRet),aPiece);
	if( sP.bUnknown ){
		return SXRET_OK;
	}
	OvFromReturn(pVm,pChildOwner,pCF,&sC);
	if( !sC.bAbsent && OvCheck(&sP,&sC,/* bCovariant */ 1,pParentOwner,pChildOwner) != OV_BAD ){
		return SXRET_OK;
	}
	{
		SyBlob sChild, sParent, sCName, sPName;
		sxi32 rc;
		int bQuiet = pGen->bDeclQuiet;
		SyBlobInit(&sChild,&pVm->sAllocator);
		SyBlobInit(&sParent,&pVm->sAllocator);
		SyBlobInit(&sCName,&pVm->sAllocator);
		SyBlobInit(&sPName,&pVm->sAllocator);
		PH7_ClassRenderDecl(pVm,pChildOwner,pCF,&sChild);
		OoRenderNativeDecl(pVm,pPF->pNative,&sParent);
		OoMethodQualName(&pChildName->sDisp,pCF,&sCName);
		OoMethodQualName(&pParentName->sName,pPF,&sPName);
		/* A deferred declaration's real compile is quiet about what its check
		 * already said -- but the check links nothing, so this sentence is said
		 * HERE, where the class links, or nowhere. */
		pGen->bDeclQuiet = 0;
		rc = PH7_GenCompileError(&(*pGen),8192 /* E_DEPRECATED */,pChild->nLine,
			"Return type of %.*s%.*s should either be compatible with %.*s%.*s, "
			"or the #[\\ReturnTypeWillChange] attribute should be used to temporarily "
			"suppress the notice",
			(int)SyBlobLength(&sCName),(const char *)SyBlobData(&sCName),
			OoDeclCLen(&sChild),(const char *)SyBlobData(&sChild),
			(int)SyBlobLength(&sPName),(const char *)SyBlobData(&sPName),
			(int)SyBlobLength(&sParent),(const char *)SyBlobData(&sParent));
		pGen->bDeclQuiet = bQuiet;
		SyBlobRelease(&sChild);
		SyBlobRelease(&sParent);
		SyBlobRelease(&sCName);
		SyBlobRelease(&sPName);
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
}
/*
 * php's arity and parameter rules with a NATIVE parent, whose parameters are the
 * text of its signature table rather than compiled records -- the same three
 * arity rules, the same exact by-reference match and the same contravariant type
 * question PH7_ClassCheckOverrideCompat asks of a compiled parent. Nothing was
 * asked here: `count($x)` over `Countable::count()` and `offsetGet($a, $b)` over
 * `ArrayIterator::offsetGet(mixed $key)` compiled where php refuses both.
 *
 * A row the table leaves unenforced (zSig 0) declares nothing to judge against.
 * Answers 1 on a clear incompatibility; a pair only an unloaded class decides
 * sets *ppUnres, as the compiled walk does.
 */
static int OoNativeParamsBad(ph7_gen_state *pGen,ph7_user_func *pNative,
	ph7_class *pParentOwner,ph7_vm_func *pCF,ph7_class *pChildOwner,const SyString **ppUnres)
{
	ph7_vm *pVm = pGen->pVm;
	ph7_sig_param sLast, sPa;
	SyString aPiece[OV_MAX_ATOM];
	sxu32 nCArg = SySetUsed(&pCF->aArgs), nPReq = 0, nPos, k;
	int nPArg, bPVar = 0, iRes, i;
	OvType sP, sC;
	if( pNative->zSig == 0 ){
		return 0;
	}
	SyZero(&sLast,sizeof(sLast));
	SyZero(&sPa,sizeof(sPa));
	nPArg = PH7_NativeSigParam(pNative->zSig,-1,&sLast);
	for( i = 0 ; i < nPArg ; ++i ){
		PH7_NativeSigParam(pNative->zSig,i,&sLast);
		if( !sLast.bOptional ){
			nPReq = (sxu32)i + 1;
		}
	}
	bPVar = nPArg > 0 && sLast.bVariadic;
	if( bPVar && !OvIsVariadic(pCF) ){
		return 1;  /* the parent takes any number; the child must too */
	}
	if( OvReqArgs(pCF) > nPReq ){
		return 1;  /* the child DEMANDS an argument the parent's callers do not pass */
	}
	if( !OvIsVariadic(pCF) && nCArg < (sxu32)nPArg ){
		return 1;  /* ...and it must still ACCEPT every one they do */
	}
	nPos = (sxu32)nPArg > nCArg ? (sxu32)nPArg : nCArg;
	for( k = 0 ; k < nPos ; ++k ){
		ph7_vm_func_arg *pCa = OvArgAt(pCF,k);
		if( k < (sxu32)nPArg ){
			PH7_NativeSigParam(pNative->zSig,(int)k,&sPa);
		}else if( bPVar ){
			sPa = sLast;   /* the variadic tail answers every later position */
		}else{
			continue;
		}
		if( pCa == 0 ){
			continue;
		}
		if( sPa.bByRef != ((pCa->iFlags & VM_FUNC_ARG_BY_REF) != 0) ){
			return 1;
		}
		OvFromText(pVm,pParentOwner,&sP,SyStringData(&sPa.sType),(int)SyStringLength(&sPa.sType),aPiece);
		OvFromArg(pVm,pChildOwner,pCa,&sC);
		iRes = OvCheck(&sP,&sC,/* bCovariant */ 0,pParentOwner,pChildOwner);
		if( iRes == OV_BAD ){
			return 1;
		}
		if( iRes == OV_UNRES ){
			if( *ppUnres == 0 ){
				*ppUnres = OvFirstUnres(&sP,&sC);
			}
			OvNoteUnres(&(*pGen),&sP,&sC);
		}
	}
	return 0;
}
/*
 * A native parent's REAL (not tentative) return type, covariantly: a child that
 * leaves it out or widens it is the same fatal a compiled parent's makes it.
 */
static int OoNativeReturnBad(ph7_gen_state *pGen,ph7_user_func *pNative,
	ph7_class *pParentOwner,ph7_vm_func *pCF,ph7_class *pChildOwner,const SyString **ppUnres)
{
	ph7_vm *pVm = pGen->pVm;
	const char *zRet = pNative->zRet;
	SyString aPiece[OV_MAX_ATOM];
	OvType sP, sC;
	int iRes;
	int bTentative = zRet != 0 && zRet[0] == '@';
	if( zRet == 0 || zRet[0] == 0 || (bTentative && zRet[1] == 0) ){
		return 0;
	}
	if( bTentative ){
		/* A TENTATIVE type php refuses is the deprecation OoTentativeReturnCheck
		 * words -- but one it cannot decide without a class nothing loaded is the
		 * same "Could not check compatibility" a real one would be */
		zRet++;
	}
	OvFromText(pVm,pParentOwner,&sP,zRet,(int)SyStrlen(zRet),aPiece);
	OvFromReturn(pVm,pChildOwner,pCF,&sC);
	if( bTentative && sC.bAbsent ){
		return 0;
	}
	iRes = OvCheck(&sP,&sC,/* bCovariant */ 1,pParentOwner,pChildOwner);
	if( bTentative && iRes == OV_BAD ){
		return 0;
	}
	if( iRes == OV_UNRES ){
		if( *ppUnres == 0 ){
			*ppUnres = OvFirstUnres(&sC,&sP);
		}
		OvNoteUnres(&(*pGen),&sC,&sP);
	}
	return iRes == OV_BAD;
}
/* A parent's declaration for a variance sentence: compiled, or a native row's text. */
static void OoRenderParentDecl(ph7_vm *pVm,ph7_class *pScope,ph7_vm_func *pFunc,SyBlob *pOut)
{
	if( (pFunc->iFlags & VM_FUNC_NATIVE) && pFunc->pNative ){
		OoRenderNativeDecl(pVm,pFunc->pNative,pOut);
	}else{
		PH7_ClassRenderDecl(pVm,pScope,pFunc,pOut);
	}
}
/*
 * Check a child method's signature against the parent method it overrides.
 * Emits a PHP-style "Declaration of … must be compatible …" fatal on a clear
 * incompatibility.
 *
 * bCtorExempt tells the two regimes php has for `__construct` apart: an
 * INHERITED constructor is exempt from variance entirely (a child may declare
 * whatever it likes), while one an INTERFACE or an `abstract` declaration states
 * is checked like any other method -- `interface I { __construct(int $a); }`
 * really does constrain every implementor's constructor. Its second bit,
 * PH7_OVERRIDE_ANY_LEVEL, says the parent is a trait's abstract REQUIREMENT:
 * pBase is then the class composing it, which `self` in it resolves against,
 * while the sentences name the trait; it has no constructor prototype and no
 * access level to keep. PH7_OVERRIDE_CHILD_DECL names the child after the
 * trait that declared it the same way.
 */
PH7_PRIVATE sxi32 PH7_ClassCheckOverrideCompat(ph7_gen_state *pGen, ph7_class *pBase, ph7_class *pSub,
	ph7_class_method *pParent, ph7_class_method *pChild, int bCtorExempt)
{
	ph7_vm *pVm = pGen->pVm;
	ph7_vm_func *pPF = &pParent->sFunc;
	ph7_vm_func *pCF = &pChild->sFunc;
	SyString *pMName = &pCF->sName;
	/* php names the class that DECLARED each side, not the one the walk reached it
	 * through: `class A { f() } class B extends A {} class C extends B { f() }` is
	 * `C::f() must be compatible with A::f()`, and a trait method belongs to the
	 * class that composed it. That owner is also what `self`, `parent` and `static`
	 * in either declaration resolve against, so the two questions are one. */
	ph7_class *pChildOwner = PH7_VmMemberOwnerClass((ph7_class *)pCF->pUserData,pSub);
	ph7_class *pParentOwner = PH7_VmMemberOwnerClass((ph7_class *)pPF->pUserData,pBase);
	ph7_class *pChildName, *pParentName;
	sxu32 nPArg, nCArg, nPos, k;
	int bPVar, bCVar;
	int bBad = 0;
	int iRes;
	const SyString *pUnres = 0; /* the first class an unresolved pair names */
	sxi32 iLevel = pParent->iProtection;
	OvType sP, sC;
	if( pChildOwner == 0 ){
		pChildOwner = pSub;
	}
	if( pParentOwner == 0 ){
		pParentOwner = pBase;
	}
	pChildName = pChildOwner;
	if( (bCtorExempt & PH7_OVERRIDE_CHILD_DECL) && pCF->pUserData ){
		pChildName = OoTraitCarrying(pSub,pChild);
	}
	pParentName = pParentOwner;
	if( (bCtorExempt & PH7_OVERRIDE_ANY_LEVEL) && pPF->pUserData ){
		pParentName = OoTraitCarrying(pBase,pParent);
	}
	/*
	 * php's modifier screens, ahead of the signature and in its order: static-ness
	 * must match, an inherited method may not turn abstract, and -- past the
	 * constructor exemption -- the access level may only widen. None of the three
	 * was asked: `static function f()` over an instance `f()` (from a class, an
	 * interface or a trait's requirement) compiled, as did `protected` over
	 * `public` and an `abstract` restatement of a concrete method. A native method
	 * is screened too: its modifiers are php's, its signature only is a string.
	 * A property hook's modifiers were judged with its property, and a settled
	 * obligation was screened when it was first recorded.
	 */
	if( !pGen->bObligeRun && !PH7_ClassMethodIsHook(pMName->zString,pMName->nByte) ){
		sxi32 iCS = pChild->iFlags & PH7_CLASS_ATTR_STATIC;
		const char *zErr = 0;
		if( iCS != (pParent->iFlags & PH7_CLASS_ATTR_STATIC) ){
			zErr = iCS ? "Cannot make non static method %z::%z() static in class %z"
			           : "Cannot make static method %z::%z() non static in class %z";
		}else if( (pChild->iFlags & PH7_CLASS_ATTR_ABSTRACT) != 0
		 && (pParent->iFlags & PH7_CLASS_ATTR_ABSTRACT) == 0 ){
			zErr = "Cannot make non abstract method %z::%z() abstract in class %z";
		}
		if( zErr ){
			return PH7_GenCompileError(&(*pGen),E_ERROR,pChild->nLine,zErr,
				&pParentName->sDisp,pMName,&pChildName->sDisp);
		}
	}
	if( (bCtorExempt & (1|PH7_OVERRIDE_ANY_LEVEL)) == 1
	 && pMName->nByte == sizeof("__construct")-1
	 && SyStrnmicmp(pMName->zString,"__construct",pMName->nByte) == 0 ){
		/* An inherited constructor is judged against its abstract PROTOTYPE, and is
		 * exempt only when it has none. The level the child must keep is still the
		 * direct parent's; the sentences name the prototype's class. */
		ph7_class *pProtoOwner = 0;
		ph7_class_method *pProto = OoCtorProto(pBase,pParent,&pProtoOwner);
		if( pProto ){
			pBase = pProtoOwner;
			pParent = pProto;
			pPF = &pProto->sFunc;
			pParentOwner = PH7_VmMemberOwnerClass((ph7_class *)pPF->pUserData,pBase);
			if( pParentOwner == 0 ){
				pParentOwner = pBase;
			}
			pParentName = pParentOwner;
		}else if( (pParent->iFlags & PH7_CLASS_ATTR_ABSTRACT) == 0 ){
			return SXRET_OK;
		}
	}
	if( !pGen->bObligeRun && (bCtorExempt & PH7_OVERRIDE_ANY_LEVEL) == 0
	 && !PH7_ClassMethodIsHook(pMName->zString,pMName->nByte)
	 && pChild->iProtection > iLevel ){
		static const char *azLevel[] = { "", "public", "protected", "private" };
		return PH7_GenCompileError(&(*pGen),E_ERROR,pChild->nLine,
			"Access level to %z::%z() must be %s (as in class %z)%s",
			&pChildOwner->sDisp,pMName,azLevel[iLevel],&pParentOwner->sDisp,
			iLevel == PH7_CLASS_PROT_PUBLIC ? "" : " or weaker");
	}
	/*
	 * A NATIVE method declares its parameters in a zSig STRING, so its aArgs set
	 * is empty: reading that as "declares no parameters" made every override of
	 * one incompatible (a user class extending DOMDocument, a Reflection class, a
	 * native enum's cases()/from()). A user child is judged against the TEXT
	 * instead; an engine-declared child is compatible by construction.
	 */
	if( ((pPF->iFlags | pCF->iFlags) & VM_FUNC_NATIVE) != 0 ){
		if( (pPF->iFlags & VM_FUNC_NATIVE) == 0 || pPF->pNative == 0
		 || (pCF->iFlags & (VM_FUNC_NATIVE|VM_FUNC_INTERNAL)) != 0 ){
			return SXRET_OK;
		}
		bBad = OoNativeParamsBad(&(*pGen),pPF->pNative,pParentOwner,pCF,pChildOwner,&pUnres);
		if( !bBad && pUnres == 0 && pPF->pNative->zRet && pPF->pNative->zRet[0] == '@' ){
			/* (an undecidable tentative return is the unresolved verdict below; a
			 * refused one is the deprecation) */
			(void)OoNativeReturnBad(&(*pGen),pPF->pNative,pParentOwner,pCF,pChildOwner,&pUnres);
			if( pUnres == 0 ){
				return OoTentativeReturnCheck(&(*pGen),pParentName,pParentOwner,pPF,
					pChildName,pChildOwner,pChild);
			}
		}
		if( !bBad ){
			bBad = OoNativeReturnBad(&(*pGen),pPF->pNative,pParentOwner,pCF,pChildOwner,&pUnres);
		}
		goto judged;
	}
	/*
	 * Arity, php's three rules -- every call the parent's declaration accepts must
	 * reach the child. A VARIADIC signature is not the exception this used to make
	 * of it (the whole rule stood aside, so `f(string ...$b)` overridden by `f()`
	 * compiled): it is the tail that keeps ANSWERING past its own position.
	 */
	nPArg = SySetUsed(&pPF->aArgs);
	nCArg = SySetUsed(&pCF->aArgs);
	bPVar = OvIsVariadic(pPF);
	bCVar = OvIsVariadic(pCF);
	if( !bBad && bPVar && !bCVar ){
		bBad = 1;  /* the parent takes any number; the child must too */
	}
	if( !bBad && OvReqArgs(pCF) > OvReqArgs(pPF) ){
		bBad = 1;  /* the child DEMANDS an argument the parent's callers do not pass */
	}
	if( !bBad && (pPF->iFlags & VM_FUNC_REF_RETURN) && (pCF->iFlags & VM_FUNC_REF_RETURN) == 0 ){
		bBad = 1;  /* a by-reference return is covariant: the child must keep it */
	}
	if( !bBad && !bCVar && nCArg < nPArg ){
		bBad = 1;  /* ...and it must still ACCEPT every one they do */
	}
	/* Every position both signatures answer: the type contravariantly, and the
	 * by-reference-ness php requires to MATCH exactly (nothing checked it here). A
	 * position only the CHILD declares is unconstrained -- the arity rules above
	 * already made it optional. */
	nPos = nPArg > nCArg ? nPArg : nCArg;
	for( k = 0 ; !bBad && k < nPos ; ++k ){
		ph7_vm_func_arg *pPa = OvArgAt(pPF,k);
		ph7_vm_func_arg *pCa = OvArgAt(pCF,k);
		if( pPa == 0 || pCa == 0 ){
			continue;
		}
		if( ((pPa->iFlags ^ pCa->iFlags) & VM_FUNC_ARG_BY_REF) != 0 ){
			bBad = 1;
			break;
		}
		OvFromArg(pVm,pParentOwner,pPa,&sP);
		OvFromArg(pVm,pChildOwner,pCa,&sC);
		iRes = OvCheck(&sP,&sC,/* bCovariant */ 0,pParentOwner,pChildOwner);
		bBad = iRes == OV_BAD;
		if( iRes == OV_UNRES ){
			/* the parent's type is the side that must be under the child's */
			if( pUnres == 0 ){
				pUnres = OvFirstUnres(&sP,&sC);
			}
			OvNoteUnres(&(*pGen),&sP,&sC);
		}
	}
	/* Return type -- covariant, and asked after the parameters, as php asks it. */
	if( !bBad ){
		OvFromReturn(pVm,pParentOwner,pPF,&sP);
		OvFromReturn(pVm,pChildOwner,pCF,&sC);
		iRes = OvCheck(&sP,&sC,/* bCovariant */ 1,pParentOwner,pChildOwner);
		bBad = iRes == OV_BAD;
		if( iRes == OV_UNRES ){
			if( pUnres == 0 ){
				pUnres = OvFirstUnres(&sC,&sP);
			}
			OvNoteUnres(&(*pGen),&sC,&sP);
		}
	}
judged:
	if( !bBad && pUnres ){
		/* A pair only a class nothing has loaded can decide. While the file
		 * compiles that is php's obligation, settled where the declaration runs;
		 * once it runs, a class still missing is php's refusal to guess. */
		if( !pGen->bObligeRun ){
			OvRecordOblige(&(*pGen),pBase,pSub,(void *)pParent,(void *)pChild,0,bCtorExempt);
			return SXRET_OK;
		}
		{
			SyBlob sChild, sParent, sCName, sPName;
			sxi32 rc;
			SyBlobInit(&sChild,&pVm->sAllocator);
			SyBlobInit(&sParent,&pVm->sAllocator);
			SyBlobInit(&sCName,&pVm->sAllocator);
			SyBlobInit(&sPName,&pVm->sAllocator);
			PH7_ClassRenderDecl(pVm,pChildOwner,pCF,&sChild);
			OoRenderParentDecl(pVm,pParentOwner,pPF,&sParent);
			OoMethodQualName(&pChildName->sDisp,pCF,&sCName);
			OoMethodQualName(&pParentName->sName,pPF,&sPName);
			rc = PH7_GenCompileError(&(*pGen),E_ERROR,pChild->nLine,
				"Could not check compatibility between %.*s%.*s and %.*s%.*s, because class %z is not available",
				(int)SyBlobLength(&sCName),(const char *)SyBlobData(&sCName),
				OoDeclCLen(&sChild),(const char *)SyBlobData(&sChild),
				(int)SyBlobLength(&sPName),(const char *)SyBlobData(&sPName),
				OoDeclCLen(&sParent),(const char *)SyBlobData(&sParent),pUnres);
			SyBlobRelease(&sChild);
			SyBlobRelease(&sParent);
			SyBlobRelease(&sCName);
			SyBlobRelease(&sPName);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
	}
	if( bBad ){
		SyBlob sChild, sParent, sCName, sPName;
		sxi32 rc;
		SyBlobInit(&sChild,&pVm->sAllocator);
		SyBlobInit(&sParent,&pVm->sAllocator);
		SyBlobInit(&sCName,&pVm->sAllocator);
		SyBlobInit(&sPName,&pVm->sAllocator);
		PH7_ClassRenderDecl(pVm,pChildOwner,pCF,&sChild);
		OoRenderParentDecl(pVm,pParentOwner,pPF,&sParent);
		OoMethodQualName(&pChildName->sDisp,pCF,&sCName);
		OoMethodQualName(&pParentName->sName,pPF,&sPName);
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,pChild->nLine,
			"Declaration of %.*s%.*s must be compatible with %.*s%.*s",
			(int)SyBlobLength(&sCName),(const char *)SyBlobData(&sCName),
			OoDeclCLen(&sChild),(const char *)SyBlobData(&sChild),
			(int)SyBlobLength(&sPName),(const char *)SyBlobData(&sPName),
			OoDeclCLen(&sParent),(const char *)SyBlobData(&sParent));
		SyBlobRelease(&sChild);
		SyBlobRelease(&sParent);
		SyBlobRelease(&sCName);
		SyBlobRelease(&sPName);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	return SXRET_OK;
}
/*
 * Every method the sub-INTERFACE declares ITSELF, judged against the same name in
 * one parent. php checks a restated interface method exactly as it checks an
 * overriding class method, and words the refusal the same way -- PHL checked
 * neither, and instead refused the restatement outright when it came from a
 * parent past the first (see the collected-parents comment in the interface
 * compiler).
 *
 * Called while hMethod still holds only this interface's own declarations, which
 * is the one moment the two sets are separable.
 */
PH7_PRIVATE sxi32 PH7_ClassInterfaceCheckRedeclare(ph7_gen_state *pGen,ph7_class *pSub,
	ph7_class *pParent)
{
	SyHashEntry *pEntry;
	SyHashResetLoopCursor(&pSub->hMethod);
	while((pEntry = SyHashGetNextEntry(&pSub->hMethod)) != 0 ){
		ph7_class_method *pOwn = (ph7_class_method *)pEntry->pUserData;
		SyString *pName = &pOwn->sFunc.sName;
		SyHashEntry *pUp = SyHashGet(&pParent->hMethod,
			(const void *)pName->zString,pName->nByte);
		if( pUp && PH7_ClassCheckOverrideCompat(&(*pGen),pParent,pSub,
			(ph7_class_method *)pUp->pUserData,pOwn,0) == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	return SXRET_OK;
}
/*
 * Perform an inheritance operation.
 * According to the PHP language reference manual
 *  When you extend a class, the subclass inherits all of the public and protected methods
 *  from the parent class. Unless a class Overwrites those methods, they will retain their original
 *  functionality.
 *  This is useful for defining and abstracting functionality, and permits the implementation
 *  of additional functionality in similar objects without the need to reimplement all of the shared
 *  functionality.
 *  Example #1 Inheritance Example
 * <?php
 * class foo
 * {
 *   public function printItem($string)
 *   {
 *       echo 'Foo: ' . $string . PHP_EOL;
 *   }
 *
 *   public function printPHP()
 *   {
 *       echo 'PHP is great.' . PHP_EOL;
 *   }
 * }
 * class bar extends foo
 * {
 *   public function printItem($string)
 *   {
 *       echo 'Bar: ' . $string . PHP_EOL;
 *   }
 * }
 * $foo = new foo();
 * $bar = new bar();
 * $foo->printItem('baz'); // Output: 'Foo: baz'
 * $foo->printPHP();       // Output: 'PHP is great'
 * $bar->printItem('baz'); // Output: 'Bar: baz'
 * $bar->printPHP();       // Output: 'PHP is great'
 *
 * This function return SXRET_OK if the inheritance operation was successfully performed.
 * Any other return value indicates failure and the upper layer must generate an appropriate
 * error message.
 */
/*
 * A redeclared property keeps every hook of its parent's that it does not
 * write itself -- php's inherit_property_hook. A hook is a method
 * (__phl_hook_get_NAME), so the method copy that follows brings the body
 * down already; what the redeclaration lost is the FLAG that makes an access
 * dispatch it, and without it `class C extends P { public $x { set => ...; } }`
 * read the backing store where php runs P's get. An abstract parent hook is
 * the one exception: a property that already performs the operation -- a
 * backed one always reads, and writes unless readonly -- satisfies it, and
 * nothing is inherited.
 *
 * A child over a BACKED parent is backed too, whatever its own hook bodies
 * reference: php keeps the parent's slot for it. Over a virtual parent the
 * child's own answer stands.
 */
static void OoInheritPropertyHooks(ph7_class *pBase,ph7_class_attr *pParent,ph7_class_attr *pChild)
{
	static const sxi32 aKind[2] = { PH7_CLASS_ATTR_HOOK_GET, PH7_CLASS_ATTR_HOOK_SET };
	int i;
	if( (pParent->iFlags & PH7_CLASS_ATTR_HOOK_VIRTUAL) == 0 ){
		pChild->iFlags &= ~PH7_CLASS_ATTR_HOOK_VIRTUAL;
	}
	for( i = 0 ; i < 2 ; i++ ){
		ph7_class_method *pHook;
		char zHName[128];
		sxu32 nHName;
		if( (pParent->iFlags & aKind[i]) == 0 || (pChild->iFlags & aKind[i]) != 0 ){
			continue;
		}
		nHName = SyBufferFormat(zHName,sizeof(zHName),i ? "__phl_hook_set_%z" : "__phl_hook_get_%z",
			&pParent->sName);
		pHook = PH7_ClassExtractMethod(pBase,zHName,nHName);
		if( pHook && (pHook->iFlags & PH7_CLASS_ATTR_ABSTRACT)
		 && (pChild->iFlags & PH7_CLASS_ATTR_HOOK_VIRTUAL) == 0
		 && (i == 0 || (pChild->iFlags & PH7_CLASS_ATTR_READONLY) == 0) ){
			continue;
		}
		pChild->iFlags |= aKind[i];
	}
}
/*
 * A property's SET visibility as php's flags hold it, on the PH7_CLASS_PROT_*
 * scale, or 0 when it has none: an explicit private(set)/protected(set) (the
 * compiler already dropped one equal to the read visibility), else the
 * protected(set) php gives a public readonly property nothing else spelled.
 */
static sxi32 OoPropSetLevel(const ph7_class_attr *pAttr)
{
	if( pAttr->iFlags & PH7_CLASS_ATTR_PRIVATE_SET ){
		return PH7_CLASS_PROT_PRIVATE;
	}
	if( pAttr->iFlags & PH7_CLASS_ATTR_PROTECTED_SET ){
		return PH7_CLASS_PROT_PROTECTED;
	}
	if( (pAttr->iFlags & (PH7_CLASS_ATTR_READONLY|PH7_CLASS_ATTR_PUBLIC_SET)) == PH7_CLASS_ATTR_READONLY
	 && pAttr->iProtection == PH7_CLASS_PROT_PUBLIC ){
		return PH7_CLASS_PROT_PROTECTED;
	}
	return 0;
}
/*
 * A class constant against the TYPED one it overrides: php's rule is covariant --
 * the child's type under the parent's -- and a child that declares no type is
 * refused under any parent that does. pOwner is the class that declared the
 * parent constant.
 */
PH7_PRIVATE sxi32 PH7_ClassConstTypeCheck(ph7_gen_state *pGen,ph7_class *pSub,ph7_class *pOwner,
	ph7_class_attr *pParent,ph7_class_attr *pChild)
{
	ph7_vm *pVm = pGen->pVm;
	ph7_class *pPScope,*pCScope;
	OvType sP, sC;
	char zType[192];
	int iRes;
	if( (pParent->iFlags & PH7_CLASS_ATTR_TYPED) == 0 ){
		return SXRET_OK;
	}
	pPScope = VmHintScopeDeclared(pParent->pDeclClass);
	pCScope = PH7_VmMemberOwnerClass(pChild->pDeclClass,pSub);
	OvFromDecl(pVm,pPScope,&sP,pParent->nType,&pParent->sClass,&pParent->aUnionAlts,
		(pParent->iFlags & PH7_CLASS_ATTR_NULLABLE) != 0);
	if( pChild->iFlags & PH7_CLASS_ATTR_TYPED ){
		OvFromDecl(pVm,pCScope,&sC,pChild->nType,&pChild->sClass,&pChild->aUnionAlts,
			(pChild->iFlags & PH7_CLASS_ATTR_NULLABLE) != 0);
	}else{
		OvInit(&sC);
		sC.bAbsent = 1;
	}
	iRes = OvCheck(&sP,&sC,1,pPScope,pCScope);
	if( iRes == OV_OK ){
		return SXRET_OK;
	}
	if( iRes == OV_UNRES && !pGen->bObligeRun ){
		/* a class not loaded yet decides it: php's obligation, asked again where
		 * the declaration runs (with no set to keep it, a lint, it stands) */
		if( pGen->pOblige ){
			OvNoteUnres(&(*pGen),&sC,&sP);
			OvRecordOblige(&(*pGen),pOwner,pSub,(void *)pParent,(void *)pChild,3,0);
		}
		return SXRET_OK;
	}
	return PH7_GenCompileError(&(*pGen),E_ERROR,pSub->nLine,
		"Type of %z::%z must be compatible with %z::%z of type %s",
		&pSub->sDisp,&pChild->sName,&pOwner->sDisp,&pParent->sName,
		VmHintTextResolved(pVm,&pParent->sTypeName,pPScope,zType,sizeof(zType)));
}
/*
 * php's do_inherit_property screen for a property the subclass REDECLARES over a
 * non-private one of its base, in php's order: static-ness, readonly-ness, the
 * set access level, the access level, then the declared type. A child may add a
 * set visibility only as far as the parent's -- its explicit one, else its read
 * visibility -- and anything under a get-only virtual parent, which has no set. Every one is reported on the subclass's
 * line and names the class that DECLARED the parent property.
 *
 * The type is INVARIANT -- `int` over `?int` is refused as surely as `string`
 * over `int` -- except under a virtual hooked parent with one hook: a get-only
 * one may only be narrowed (covariant), a set-only one only widened. Both
 * directions go through the override lattice, so `string|int` over `int|string`
 * is the same type and a shape it cannot model is accepted. A class nothing has
 * loaded leaves an invariant pair UNRESOLVED unless its name alone answers it,
 * and php's obligation then refuses it: no class loaded later is both under and
 * over a differently named one. A variant pair it leaves open is accepted, since
 * a class declared further down the file may still answer it. An untyped side is
 * an ABSENCE, never `mixed`: an untyped child under a typed parent is refused
 * (`mixed` included), and a typed one under an untyped parent has its own
 * sentence.
 */
static sxi32 OoCheckPropRedeclare(ph7_gen_state *pGen,ph7_class *pSub,ph7_class *pBase,
	ph7_class_attr *pParent,ph7_class_attr *pChild)
{
	static const char *azProt[] = { "", "public", "protected", "private" };
	ph7_class *pOwner = PH7_VmMemberOwnerClass(pParent->pDeclClass,pBase);
	/* The class that declared the CHILD property: the subclass for a
	 * redeclaration, but an inherited one answering an interface keeps its own. */
	ph7_class *pChildOwner = PH7_VmMemberOwnerClass(pChild->pDeclClass,pSub);
	const SyString *pName = &pParent->sName;
	sxi32 iPS = pParent->iFlags & PH7_CLASS_ATTR_STATIC;
	sxi32 iCS = pChild->iFlags & PH7_CLASS_ATTR_STATIC;
	if( iPS != iCS ){
		return PH7_GenCompileError(&(*pGen),E_ERROR,pSub->nLine,
			"Cannot redeclare %s%z::$%z as %s%z::$%z",
			iPS ? "static " : "non static ",&pOwner->sDisp,pName,
			iCS ? "static " : "non static ",&pSub->sDisp,pName);
	}
	if( (pParent->iFlags & PH7_CLASS_ATTR_READONLY) != (pChild->iFlags & PH7_CLASS_ATTR_READONLY)
	 && (pParent->iFlags & PH7_CLASS_ATTR_ABSTRACT) == 0 ){
		return PH7_GenCompileError(&(*pGen),E_ERROR,pSub->nLine,
			"Cannot redeclare %s property %z::$%z as %s %z::$%z",
			(pParent->iFlags & PH7_CLASS_ATTR_READONLY) ? "readonly" : "non-readonly",&pOwner->sDisp,pName,
			(pChild->iFlags & PH7_CLASS_ATTR_READONLY) ? "readonly" : "non-readonly",&pSub->sDisp,pName);
	}
	if( OoPropSetLevel(pChild) != 0
	 && (pParent->iFlags & (PH7_CLASS_ATTR_HOOK_VIRTUAL|PH7_CLASS_ATTR_HOOK_SET)) != PH7_CLASS_ATTR_HOOK_VIRTUAL ){
		sxi32 iPSet = OoPropSetLevel(pParent);
		if( OoPropSetLevel(pChild) > (iPSet ? iPSet : pParent->iProtection) ){
			return PH7_GenCompileError(&(*pGen),E_ERROR,pSub->nLine,
				"Set access level of %z::$%z must be %s (as in class %z)%s",
				&pSub->sDisp,pName,
				iPSet == PH7_CLASS_PROT_PRIVATE ? "private(set)" : iPSet ? "protected(set)" : "omitted",
				&pOwner->sDisp,iPSet ? " or weaker" : "");
		}
	}
	if( pChild->iProtection > pParent->iProtection && pParent->iProtection >= PH7_CLASS_PROT_PUBLIC
	 && pParent->iProtection <= PH7_CLASS_PROT_PRIVATE ){
		return PH7_GenCompileError(&(*pGen),E_ERROR,pSub->nLine,
			"Access level to %z::$%z must be %s (as in class %z)%s",
			&pSub->sDisp,pName,azProt[pParent->iProtection],&pOwner->sDisp,
			pParent->iProtection == PH7_CLASS_PROT_PUBLIC ? "" : " or weaker");
	}
	{
		/* php's inherit_property_hook, which runs BEFORE the types are compared: a
		 * hook both sides write is a method override, refused if the parent's is
		 * final and otherwise judged as one -- so a get hook widening the type is
		 * the hook's `Declaration of C::$p::get(): string must be compatible ...`,
		 * and an unloaded class its "Could not check compatibility". The method
		 * walk in PH7_ClassInherit leaves hook methods to this screen. */
		static const sxi32 aKind[2] = { PH7_CLASS_ATTR_HOOK_GET, PH7_CLASS_ATTR_HOOK_SET };
		int i;
		for( i = 0 ; i < 2 ; i++ ){
			ph7_class_method *pPHook, *pCHook;
			char zHName[128];
			sxu32 nHName;
			sxi32 rc;
			if( (pParent->iFlags & aKind[i]) == 0 || (pChild->iFlags & aKind[i]) == 0 ){
				continue;
			}
			nHName = SyBufferFormat(zHName,sizeof(zHName),i ? "__phl_hook_set_%z" : "__phl_hook_get_%z",
				pName);
			pPHook = PH7_ClassExtractMethod(pBase,zHName,nHName);
			pCHook = PH7_ClassExtractMethod(pSub,zHName,nHName);
			if( pPHook == 0 || pCHook == 0 || pPHook == pCHook ){
				continue;
			}
			if( pPHook->iFlags & PH7_CLASS_ATTR_FINAL ){
				ph7_class *pHOwner = PH7_VmMemberOwnerClass((ph7_class *)pPHook->sFunc.pUserData,pBase);
				return PH7_GenCompileError(&(*pGen),E_ERROR,pSub->nLine,
					"Cannot override final property hook %z::$%z::%s()",
					pHOwner ? &pHOwner->sDisp : &pBase->sDisp,pName,i ? "set" : "get");
			}
			rc = PH7_ClassCheckOverrideCompat(&(*pGen),pBase,pSub,pPHook,pCHook,0);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
		}
	}
	if( pParent->iFlags & PH7_CLASS_ATTR_TYPED ){
		ph7_vm *pVm = pGen->pVm;
		ph7_class *pPScope = VmHintScopeDeclared(pParent->pDeclClass);
		/* 1: get-only virtual parent (covariant), 2: set-only (contravariant) */
		int iVariance = 0;
		int iCo, iContra;
		OvType sP, sC;
		if( (pParent->iFlags & PH7_CLASS_ATTR_HOOK_VIRTUAL)
		 && (pParent->iFlags & (PH7_CLASS_ATTR_HOOK_GET|PH7_CLASS_ATTR_HOOK_SET)) ){
			if( (pParent->iFlags & PH7_CLASS_ATTR_HOOK_SET) == 0 ){
				iVariance = 1;
			}else if( (pParent->iFlags & PH7_CLASS_ATTR_HOOK_GET) == 0 ){
				iVariance = 2;
			}
		}
		OvFromDecl(pVm,pPScope,&sP,pParent->nType,&pParent->sClass,&pParent->aUnionAlts,
			(pParent->iFlags & PH7_CLASS_ATTR_NULLABLE) != 0);
		if( pChild->iFlags & PH7_CLASS_ATTR_TYPED ){
			OvFromDecl(pVm,pChildOwner,&sC,pChild->nType,&pChild->sClass,&pChild->aUnionAlts,
				(pChild->iFlags & PH7_CLASS_ATTR_NULLABLE) != 0);
		}else{
			OvInit(&sC);
			sC.bAbsent = 1;
		}
		iCo = iVariance == 2 ? OV_OK : OvCheck(&sP,&sC,1,pPScope,pChildOwner);
		iContra = iVariance == 1 ? OV_OK : sC.bAbsent ? OV_BAD : OvCheck(&sP,&sC,0,pPScope,pChildOwner);
		if( iCo != OV_BAD && iContra != OV_BAD
		 && (iCo == OV_UNRES || iContra == OV_UNRES) && !pGen->bObligeRun ){
			/* A variant pair a later class may still answer: php's obligation,
			 * settled where the declaration runs (and refused there, in this same
			 * sentence, if the class is still missing). */
			if( iVariance == 1 ){
				OvNoteUnres(&(*pGen),&sC,&sP);
			}else{
				OvNoteUnres(&(*pGen),&sP,&sC);
			}
			OvRecordOblige(&(*pGen),pBase,pSub,(void *)pParent,(void *)pChild,1,0);
			return SXRET_OK;
		}
		if( iCo == OV_BAD || iContra == OV_BAD || iCo == OV_UNRES || iContra == OV_UNRES ){
			char zType[192];
			const char *zTypeText = VmHintTextResolved(pVm,&pParent->sTypeName,pPScope,
				zType,sizeof(zType));
			return PH7_GenCompileError(&(*pGen),E_ERROR,pSub->nLine,
				"Type of %z::$%z must be %s%s (as in class %z)",&pChildOwner->sDisp,pName,
				iVariance == 1 ? "subtype of " : iVariance == 2 ? "supertype of " : "",
				zTypeText,&pOwner->sDisp);
		}
	}else if( pChild->iFlags & PH7_CLASS_ATTR_TYPED ){
		return PH7_GenCompileError(&(*pGen),E_ERROR,pSub->nLine,
			"Type of %z::$%z must be omitted to match the parent definition in class %z",
			&pSub->sDisp,pName,&pOwner->sDisp);
	}
	return SXRET_OK;
}
/*
 * php's load_delayed_classes: a loader that throws while a declaration autoloads
 * the names its variance pairs left open is not an exception anybody may catch --
 * the class is half-linked by then -- but zend_exception_uncaught_error's E_ERROR,
 * `During inheritance of C, while autoloading X: Uncaught <the exception as a
 * string>` (its __toString(), so a `$previous` chain and a user override both
 * show), reported at the declaration, and the script ends. Takes the reference
 * pExc carries.
 */
static void OoObligeLoaderFatal(ph7_vm *pVm,VmClassObligeSet *pSet,const SyString *pName,
	ph7_class_instance *pExc)
{
	VmClassOblige *pRec = (VmClassOblige *)SySetBasePtr(&pSet->aOblige);
	ph7_value sStr;
	sxu32 nDisp = 0;
	PH7_MemObjInit(&(*pVm),&sStr);
	sStr.x.pOther = pExc; /* the value takes the fence's reference */
	MemObjSetType(&sStr,MEMOBJ_OBJ);
	if( PH7_MemObjToString(&sStr) != SXRET_OK || (sStr.iFlags & MEMOBJ_STRING) == 0 ){
		PH7_MemObjRelease(&sStr);
		PH7_MemObjInit(&(*pVm),&sStr);
		MemObjSetType(&sStr,MEMOBJ_STRING);
	}
	/* php prints the name with %s: an anonymous class's stops at its NUL. */
	while( nDisp < pRec->pSub->sDisp.nByte && pRec->pSub->sDisp.zString[nDisp] != 0 ){
		nDisp++;
	}
	PH7_VmFatalError(&(*pVm),"During inheritance of %.*s, while autoloading %z: Uncaught %.*s",
		(int)nDisp,pRec->pSub->sDisp.zString,pName,
		(int)SyBlobLength(&sStr.sBlob),(const char *)SyBlobData(&sStr.sBlob));
	PH7_MemObjRelease(&sStr);
	PH7_VmFatalHalt(pVm);
}
/*
 * PH7_OP_CLASS_OBLIGE: where a class with unresolved variance pairs is DECLARED,
 * php autoloads every name its checks could not find, in the order they were
 * asked for, and checks each pair again -- now with nothing left to hope for, so
 * a class still missing refuses the pair in the same compile fatal (methods say
 * which class they could not check against). The generator is the VM's own; a
 * refusal halts the script as the compile fatal it is.
 */
static sxi32 OoCheckObligePairs(ph7_vm *pVm,VmClassObligeSet *pSet,int bFinal);
static sxi32 OoSettleObligeNames(ph7_vm *pVm,VmClassObligeSet *pSet,int *pbExited);
static sxi32 OoSettleObligations(ph7_vm *pVm,VmClassObligeSet *pSet)
{
	int bExited = 0;
	if( pSet->bDone ){
		return SXRET_OK;
	}
	pSet->bDone = 1;
	if( OoSettleObligeNames(&(*pVm),pSet,&bExited) == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	if( bExited ){
		return SXRET_OK;
	}
	return OoCheckObligePairs(&(*pVm),pSet,1);
}
/* Autoload the names a set's pairs left open, in php's order. */
static sxi32 OoSettleObligeNames(ph7_vm *pVm,VmClassObligeSet *pSet,int *pbExited)
{
	SyString *aName;
	sxu32 n;
	aName = (SyString *)SySetBasePtr(&pSet->aName);
	for( n = 0 ; n < SySetUsed(&pSet->aName) ; ++n ){
		sxi32 nBrc = pVm->nBoundaryRc;
		const void *pResume = (const void *)pVm->pResumeFrame;
		sxu32 nFenceIn = pVm->nThrowFence;
		ph7_class_instance *pExcIn = pVm->pFencedExc;
		ph7_class_instance *pExc;
		/* Behind a throw fence: php never lets a try around the declaration
		 * catch what a loader throws here, and runs none of its finally blocks
		 * either -- the throw becomes an uncaught-error fatal (below). Tries
		 * INSIDE the loader still catch normally. */
		pVm->pFencedExc = 0;
		pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
		PH7_VmExtractClass(&(*pVm),aName[n].zString,aName[n].nByte,FALSE,0);
		pVm->nThrowFence = nFenceIn;
		pExc = pVm->pFencedExc;
		pVm->pFencedExc = pExcIn;
		if( pExc && pVm->nBoundaryRc == PH7_ABORT && nBrc != PH7_ABORT ){
			PH7_ClassInstanceUnref(pExc);
			pExc = 0;
		}
		if( pExc ){
			pVm->nBoundaryRc = nBrc; /* nothing was caught in place: nothing to route */
			OoObligeLoaderFatal(&(*pVm),pSet,&aName[n],pExc);
			return SXERR_ABORT;
		}
		if( PH7_VmClassLookupRaised(&(*pVm),nBrc,pResume) ){
			/* The loader exited: no later name is asked for. */
			*pbExited = 1;
			return SXRET_OK;
		}
	}
	return SXRET_OK;
}
/*
 * Check a set's pairs. bFinal: nothing is left to hope for, so a pair naming a class
 * still missing is refused; otherwise such a pair is passed for now and only one
 * that can be decided already may refuse.
 */
static sxi32 OoCheckObligePairs(ph7_vm *pVm,VmClassObligeSet *pSet,int bFinal)
{
	ph7_gen_state *pGen = &pVm->sCodeGen;
	VmClassOblige *aRec;
	sxu32 n, nErr;
	struct VmClassObligeSet *pSavedOblige;
	ProcConsumer xSavedErr;
	void *pSavedErrData;
	int bSavedRun;
	sxi32 rc = SXRET_OK;
	pSavedOblige = pGen->pOblige;
	bSavedRun = pGen->bObligeRun;
	nErr = pGen->nErr;
	xSavedErr = pGen->xErr;
	pSavedErrData = pGen->pErrData;
	pGen->pOblige = 0;
	pGen->bObligeRun = bFinal ? 1 : 0;
	pGen->nErr = 0; /* a refusal is this statement's own, never a stale unit's next */
	/* An eval() leaves the generator with no consumer; this refusal still prints,
	 * and from the declaration's activation, which is on php's trace. */
	pGen->xErr = pVm->pEngine->xConf.xErr;
	pGen->pErrData = pVm->pEngine->xConf.pErrData;
	pGen->iFatalTrace = PH7_FATAL_TRACE_RUNTIME;
	aRec = (VmClassOblige *)SySetBasePtr(&pSet->aOblige);
	for( n = 0 ; n < SySetUsed(&pSet->aOblige) && pGen->nErr == 0 ; ++n ){
		if( aRec[n].bProp == 2 ){
			/* a set hook's parameter, asked again now its names are loaded */
			ph7_class_attr *pAttr = (ph7_class_attr *)aRec[n].pParent;
			ph7_class_method *pMeth = (ph7_class_method *)aRec[n].pChild;
			ph7_vm_func_arg *pV = (ph7_vm_func_arg *)SySetBasePtr(&pMeth->sFunc.aArgs);
			rc = SXRET_OK;
			if( !PH7_ClassHookParamCheck(&(*pGen),aRec[n].pSub,pAttr,pMeth) ){
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,aRec[n].pSub->nLine,
					"Type of parameter $%z of hook %z::$%z::set must be compatible with property type",
					&pV->sName,&aRec[n].pSub->sDisp,&pAttr->sName);
			}
		}else if( aRec[n].bProp == 3 ){
			/* a typed class constant's pair */
			rc = PH7_ClassConstTypeCheck(&(*pGen),aRec[n].pSub,aRec[n].pBase,
				(ph7_class_attr *)aRec[n].pParent,(ph7_class_attr *)aRec[n].pChild);
		}else if( aRec[n].bProp ){
			rc = OoCheckPropRedeclare(&(*pGen),aRec[n].pSub,aRec[n].pBase,
				(ph7_class_attr *)aRec[n].pParent,(ph7_class_attr *)aRec[n].pChild);
		}else{
			rc = PH7_ClassCheckOverrideCompat(&(*pGen),aRec[n].pBase,aRec[n].pSub,
				(ph7_class_method *)aRec[n].pParent,(ph7_class_method *)aRec[n].pChild,
				aRec[n].bCtorExempt);
		}
		if( rc == SXERR_ABORT ){
			break;
		}
	}
	if( pGen->nErr > 0 ){
		rc = SXERR_ABORT;
	}
	pGen->nErr = nErr;
	pGen->pOblige = pSavedOblige;
	pGen->bObligeRun = bSavedRun;
	pGen->xErr = xSavedErr;
	pGen->pErrData = pSavedErrData;
	pGen->iFatalTrace = PH7_FATAL_TRACE_COMPILE;
	if( rc == SXERR_ABORT ){
		PH7_VmFatalHalt(pVm);
		return SXERR_ABORT;
	}
	return SXRET_OK;
}
/*
 * The NEARLY LINKED class of that name (see below), or 0. php's link finds one as a
 * PARENT or an INTERFACE (ZEND_FETCH_CLASS_ALLOW_NEARLY_LINKED), so the loader its
 * own pairs triggered may declare a subclass of it -- `class C extends B` while B
 * waits for C -- and nothing else sees it.
 */
PH7_PRIVATE ph7_class * PH7_VmNearlyLinkedClass(ph7_vm *pVm,const char *zName,sxu32 nByte)
{
	VmClassObligeSet *pSet;
	if( nByte > 0 && zName[0] == '\\' ){
		zName++;
		nByte--;
	}
	for( pSet = pVm->pSettling ; pSet ; pSet = pSet->pOuter ){
		ph7_class *pNear = pSet->pClass;
		if( pNear && SyStringLength(&pNear->sName) == nByte
		 && SyStrnicmp(SyStringData(&pNear->sName),zName,nByte) == 0 ){
			return pNear;
		}
	}
	return 0;
}
/*
 * While its pairs settle, the class is php's NEARLY LINKED one: filed where a
 * variance check reached through the autoloads it triggers can find it, so two
 * classes whose signatures name each other -- an adapter's getEnum() returning
 * the adapter whose getCase() returned it -- link however the autoloader orders
 * them. Nothing else sees it until its declaration runs.
 */
PH7_PRIVATE sxi32 PH7_ClassSettleObligations(ph7_vm *pVm,VmClassObligeSet *pSet)
{
	sxi32 rc;
	if( pSet->bDone ){
		return SXRET_OK;
	}
	pSet->pOuter = pVm->pSettling;
	pVm->pSettling = pSet;
	rc = OoSettleObligations(&(*pVm),pSet);
	pVm->pSettling = pSet->pOuter;
	return rc;
}
/*
 * A class just LINKED with a NEARLY LINKED one as its parent or an interface: php
 * settles the nearly linked class's pairs right there, with nothing left to hope
 * for, inside whatever loader declared the new class -- so a refusal names that
 * loader's frame, a class still missing is "Could not check compatibility", and
 * nothing after the declaration runs. A later settlement of the set is a no-op.
 */
PH7_PRIVATE sxi32 PH7_ClassObligeNearUsed(ph7_vm *pVm,ph7_class *pNear)
{
	VmClassObligeSet *pSet;
	for( pSet = pVm->pSettling ; pSet ; pSet = pSet->pOuter ){
		if( pSet->pClass == pNear ){
			/* php's load_delayed_classes and the checks, all of them, now */
			int bExited = 0;
			if( OoSettleObligeNames(&(*pVm),pSet,&bExited) == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			if( bExited ){
				return SXRET_OK;
			}
			return OoCheckObligePairs(&(*pVm),pSet,1);
		}
	}
	return SXRET_OK;
}
/*
 * php's do_interface_implementation runs the same screen for every property an
 * interface declares, against whatever the class holds under that name by then:
 * its own, one composed from a trait, or one inherited from its parent (which is
 * then named as the declaring class). An interface's properties are never copied
 * into the class, so the screen walks the interface and the interfaces it extends.
 *
 * A property the parent already holds, under an interface the parent already
 * implements, was answered when the parent was linked, and a redeclaration of it
 * was answered against the parent's by PH7_ClassInherit.
 */
#define OO_IFACE_WALK_MAX_DEPTH 64 /* as the instanceof walk's bound */
static sxi32 OoCheckIfacePropsOf(ph7_gen_state *pGen,ph7_class *pSub,ph7_class *pIface,int iDepth)
{
	while( pIface && iDepth <= OO_IFACE_WALK_MAX_DEPTH ){
		ph7_class **apParent = (ph7_class **)SySetBasePtr(&pIface->aInterface);
		SyHashEntry *pEntry;
		sxu32 n;
		SyHashResetLoopCursor(&pIface->hAttr);
		while((pEntry = SyHashGetNextEntry(&pIface->hAttr)) != 0 ){
			ph7_class_attr *pAttr = (ph7_class_attr *)pEntry->pUserData;
			ph7_class_attr *pChild;
			SyHashEntry *pOwn;
			if( pAttr->iFlags & (PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_HIDDEN) ){
				continue;
			}
			pOwn = SyHashGet(&pSub->hAttr,(const void *)SyStringData(&pAttr->sName),
				SyStringLength(&pAttr->sName));
			if( pOwn == 0 ){
				continue;
			}
			pChild = (ph7_class_attr *)pOwn->pUserData;
			if( pChild == pAttr || (pChild->iFlags & PH7_CLASS_ATTR_CONSTANT) ){
				continue;
			}
			if( pSub->pBase && (pSub->iFlags & PH7_CLASS_INTERFACE) == 0
			 && PH7_VmInstanceOf(pSub->pBase,pIface) ){
				SyHashEntry *pUp = SyHashGet(&pSub->pBase->hAttr,
					(const void *)SyStringData(&pAttr->sName),SyStringLength(&pAttr->sName));
				if( pUp && (((ph7_class_attr *)pUp->pUserData)->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0
				 && ((ph7_class_attr *)pUp->pUserData)->iProtection != PH7_CLASS_PROT_PRIVATE ){
					continue;
				}
			}
			if( OoCheckPropRedeclare(&(*pGen),pSub,pIface,pAttr,pChild) == SXERR_ABORT ){
				return SXERR_ABORT;
			}
		}
		for( n = 0 ; n < SySetUsed(&pIface->aInterface) ; n++ ){
			if( OoCheckIfacePropsOf(&(*pGen),pSub,apParent[n],iDepth+1) == SXERR_ABORT ){
				return SXERR_ABORT;
			}
		}
		pIface = pIface->pBase;
		iDepth++;
	}
	return SXRET_OK;
}
PH7_PRIVATE sxi32 PH7_ClassCheckInterfaceProps(ph7_gen_state *pGen,ph7_class *pSub)
{
	ph7_class *pClass;
	/* The class's own interfaces, then every one its ancestors implement: a
	 * property the parent lacks still answers an interface the parent took. */
	for( pClass = pSub ; pClass ; pClass = pClass->pBase ){
		ph7_class **apIface = (ph7_class **)SySetBasePtr(&pClass->aInterface);
		sxu32 n;
		for( n = 0 ; n < SySetUsed(&pClass->aInterface) ; n++ ){
			if( OoCheckIfacePropsOf(&(*pGen),pSub,apIface[n],0) == SXERR_ABORT ){
				return SXERR_ABORT;
			}
		}
	}
	return SXRET_OK;
}
/*
 * pTop's method-table entries in php's FUNCTION-TABLE order, the order php judges a
 * child's overrides in: each class's own declarations, then its traits, then what it
 * inherited, then its interfaces -- recursively, as the class was linked. php names
 * the FIRST incompatible override and hears the tentative-return deprecations in that
 * order; the hash's own walk is LIFO for a class's own methods and re-reversed for an
 * inherited copy, so it reads neither. Anything the walk does not reach (an alias, a
 * line-less entry) goes out last, in the hash's order.
 */
static void OoMethodTableOrderPut(SySet *pOut,SyHashEntry *pEntry)
{
	SyHashEntry **apSeen = (SyHashEntry **)SySetBasePtr(pOut);
	sxu32 n;
	for( n = 0 ; n < SySetUsed(pOut) ; ++n ){
		if( apSeen[n] == pEntry ){
			return;
		}
	}
	SySetPut(pOut,(const void *)&pEntry);
}
static void OoMethodTableOrderFrom(ph7_class *pTop,ph7_class *pSrc,SySet *pOut,int iDepth)
{
	SyHashEntry *pEntry;
	ph7_class **apSrc;
	sxu32 n;
	if( pSrc == 0 || iDepth > 32 ){
		return;
	}
	/* Cursorless: the caller may itself be walking a table's cursor. */
	for( pEntry = SyHashTailEntry(&pSrc->hMethod) ; pEntry ; pEntry = SyHashEntryPrev(pEntry) ){
		ph7_class_method *pMeth = (ph7_class_method *)pEntry->pUserData;
		SyHashEntry *pHeld;
		ph7_class *pDecl = (ph7_class *)pMeth->sFunc.pUserData;
		if( pDecl != 0 && pDecl != pSrc ){
			continue;   /* inherited into pSrc; its declarer's turn lists it */
		}
		if( pSrc->iFlags & PH7_CLASS_TRAIT ){
			/* An adaptation alias made from a trait method goes ahead of it. */
			for( pHeld = SyHashTailEntry(&pTop->hMethod) ; pHeld ; pHeld = SyHashEntryPrev(pHeld) ){
				if( ((ph7_class_method *)pHeld->pUserData)->pAliasOf == pMeth ){
					OoMethodTableOrderPut(pOut,pHeld);
				}
			}
		}
		if( (pHeld = SyHashGet(&pTop->hMethod,pEntry->pKey,pEntry->nKeyLen)) != 0 ){
			OoMethodTableOrderPut(pOut,pHeld);
		}
	}
	apSrc = (ph7_class **)SySetBasePtr(&pSrc->aTrait);
	for( n = 0 ; n < SySetUsed(&pSrc->aTrait) ; ++n ){
		OoMethodTableOrderFrom(pTop,apSrc[n],pOut,iDepth + 1);
	}
	OoMethodTableOrderFrom(pTop,pSrc->pBase,pOut,iDepth + 1);
	apSrc = (ph7_class **)SySetBasePtr(&pSrc->aInterface);
	for( n = 0 ; n < SySetUsed(&pSrc->aInterface) ; ++n ){
		OoMethodTableOrderFrom(pTop,apSrc[n],pOut,iDepth + 1);
	}
}
static void OoMethodTableOrder(ph7_class *pTop,SySet *pOut)
{
	SyHashEntry *pEntry;
	OoMethodTableOrderFrom(pTop,pTop,pOut,0);
	for( pEntry = SyHashFirstEntry(&pTop->hMethod) ; pEntry ; pEntry = SyHashEntryNext(pEntry) ){
		OoMethodTableOrderPut(pOut,pEntry);
	}
}
PH7_PRIVATE sxi32 PH7_ClassInherit(ph7_gen_state *pGen,ph7_class *pSub,ph7_class *pBase)
{
	ph7_class_method *pMeth;
	ph7_class_attr *pAttr;
	SyHashEntry *pEntry;
	SyString *pName;
	SySet aInherited; /* base attributes to prepend (see the copy loop below) */
	sxi32 rc;
	SySetInit(&aInherited,&pGen->pVm->sAllocator,sizeof(ph7_class_attr *));
	/* Install in the derived hashtable */
	rc = SyHashInsert(&pBase->hDerived,(const void *)SyStringData(&pSub->sName),SyStringLength(&pSub->sName),pSub);
	if( rc != SXRET_OK ){
		SySetRelease(&aInherited);
		return rc;
	}
	/* readonly class inheritance (PHP 8.2): a readonly class may only extend a
	 * readonly class, and a non-readonly class may not extend a readonly one.
	 * A FINAL base is not one of these cases at all -- it cannot be extended by
	 * anything, and php reports only that. Both diagnostics used to fire for a
	 * `final readonly` base and the readonly one was reported, which is the wrong
	 * reason; BcMath\Number is the engine's first such class. */
	if( (pBase->iFlags & PH7_CLASS_FINAL) == 0
	 && (pBase->iFlags & PH7_CLASS_READONLY) != (pSub->iFlags & PH7_CLASS_READONLY) ){
		if( pBase->iFlags & PH7_CLASS_READONLY ){
			rc = PH7_GenCompileError(&(*pGen),E_ERROR,pSub->nLine,
				"Non-readonly class %z cannot extend readonly class %z",
				&pSub->sDisp,&pBase->sDisp);
		}else{
			rc = PH7_GenCompileError(&(*pGen),E_ERROR,pSub->nLine,
				"Readonly class %z cannot extend non-readonly class %z",
				&pSub->sDisp,&pBase->sDisp);
		}
		if( rc == SXERR_ABORT ){
			SySetRelease(&aInherited);
			return SXERR_ABORT;
		}
	}
	/* Mark as subclass BEFORE the members are copied. php's mangled storage name
	 * for a TRAIT-composed private names the class that composed it, found by
	 * walking the subclass's ANCESTRY (PH7_VmMemberOwnerClass) -- with pBase still
	 * unset the walk stopped at the trait, cached that answer on the attribute,
	 * and every later lookup then asked for a key the object's table did not hold. */
	pSub->pBase = pBase;
	/* A native class whose php-visible properties are LAZY passes that on: the
	 * attributes copied below keep their flags, so a subclass of DateInterval has
	 * the same ten to install, and the O(1) gate in front of the materialization
	 * walk has to see it on the SUBCLASS or the constructor's writes land nowhere. */
	if( pBase->iFlags & PH7_CLASS_LAZY_ATTR ){
		pSub->iFlags |= PH7_CLASS_LAZY_ATTR;
	}
	/* Copy public/protected attributes from the base class */
	SyHashResetLoopCursor(&pBase->hAttr);
	while((pEntry = SyHashGetNextEntry(&pBase->hAttr)) != 0 ){
		/* Make sure the private attributes are not redeclared in the subclass */
		pAttr = (ph7_class_attr *)pEntry->pUserData;
		pName = &pAttr->sName;
		if( pAttr->iProtection == PH7_CLASS_PROT_PRIVATE
		 && (pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT)) == 0 ){
			/* A base's private INSTANCE property is a slot of its own on every
			 * object below it, filed under php's mangled storage name -- so it can
			 * never collide with a subclass member of the same name, and the
			 * redeclaration rules below have nothing to say about it. The subclass
			 * keeps its own declaration exactly where it wrote it. */
			rc = SySetPut(&aInherited,(const void *)&pAttr);
			if( rc != SXRET_OK ){
				SySetRelease(&aInherited);
				return rc;
			}
			continue;
		}
		if( (pEntry = SyHashGet(&pSub->hAttr,(const void *)pName->zString,pName->nByte)) != 0 ){
			if( (pAttr->iFlags & (PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_FINAL))
				== (PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_FINAL) ){
				/* Cannot override a final class constant (PHP 8.1). Report the
				 * class that originally declared it (pDeclClass) rather than the
				 * immediate base, so a multi-level chain matches PHP -- and a
				 * TRAIT-declared one belongs to the class that composed it.
				 * php reports it on the SUBCLASS's declaration line, not on the
				 * line the offending member sits on: the refusal is inheritance
				 * talking, and inheritance happens where `extends` is written.
				 * (Its final-METHOD twin below is the other rule -- php reports
				 * THAT one at the method.) */
				ph7_class *pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pBase);
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,pSub->nLine,
					"%z::%z cannot override final constant %z::%z",
					&pSub->sDisp,pName,&pOwner->sDisp,pName);
				if( rc == SXERR_ABORT ){
					SySetRelease(&aInherited);
					return SXERR_ABORT;
				}
			}else if( (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0
				&& (pAttr->iFlags & (PH7_CLASS_ATTR_FINAL|PH7_CLASS_ATTR_PRIVATE_SET)) ){
				/* PHP 8.4's final PROPERTY: no subclass may redeclare it, however the
				 * redeclaration is spelled -- a plain or static property of its own, a
				 * PROMOTED constructor parameter, or a trait it composes -- because all
				 * three land in the subclass's attribute table before inheritance runs.
				 * A private(set) one is final without saying so: php sets the flag.
				 * Same class-line rule and same declaring-class naming as the constant
				 * above. */
				ph7_class *pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pBase);
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,pSub->nLine,
					"Cannot override final property %z::$%z",&pOwner->sDisp,pName);
				if( rc == SXERR_ABORT ){
					SySetRelease(&aInherited);
					return SXERR_ABORT;
				}
			}else if( (pAttr->iFlags & (PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_HIDDEN)) == 0
			 && pAttr->iProtection != PH7_CLASS_PROT_PRIVATE
			 && (((ph7_class_attr *)pEntry->pUserData)->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0 ){
				/* A redeclaration of a base property php can see. A native class's
				 * HIDDEN engine slot is not one: php declares no such property. */
				rc = OoCheckPropRedeclare(&(*pGen),pSub,pBase,pAttr,(ph7_class_attr *)pEntry->pUserData);
				if( rc == SXERR_ABORT ){
					SySetRelease(&aInherited);
					return SXERR_ABORT;
				}
			}
			/* A child MAY redeclare a base's private property: php treats the two
			 * as independent members (each private to its declaring class), with no
			 * diagnostic. PH7 warned here, which is wrong — the child's entry simply
			 * shadows the base's in the by-name attribute table.
			 *
			 * Ordering: php keeps an overridden INSTANCE property at the position
			 * the BASE declared it (`class G{$g1;$g2;} class H extends G{$h;$g1;}`
			 * iterates g1,g2,h — not g2,h,g1). Re-collect the CHILD's definition,
			 * whose default value wins, and drop its current entry so the prepend
			 * below re-inserts it in base order. Statics/constants are not part of
			 * instance iteration, so they keep their existing slot. */
			if( (pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT)) == 0 ){
				ph7_class_attr *pOwn = (ph7_class_attr *)pEntry->pUserData;
				OoInheritPropertyHooks(pBase,pAttr,pOwn);
				if( (pOwn->iFlags & (PH7_CLASS_ATTR_HOOK_VIRTUAL|PH7_CLASS_ATTR_HOOK_GET|PH7_CLASS_ATTR_HOOK_SET))
				     == (PH7_CLASS_ATTR_HOOK_GET|PH7_CLASS_ATTR_HOOK_SET) ){
					/* backed now, over the parent's slot: a by-reference get hook would
					 * let every write through the reference bypass the set hook, and php
					 * refuses the pair when it verifies the linked property */
					char zGetName[128];
					sxu32 nGetName = SyBufferFormat(zGetName,sizeof(zGetName),"__phl_hook_get_%z",pName);
					ph7_class_method *pGetHook = PH7_ClassExtractMethod(pSub,zGetName,nGetName);
					if( pGetHook == 0 ){
						pGetHook = PH7_ClassExtractMethod(pBase,zGetName,nGetName);
					}
					if( pGetHook && (pGetHook->sFunc.iFlags & VM_FUNC_REF_RETURN) ){
						rc = PH7_GenCompileError(&(*pGen),E_ERROR,pSub->nLine,
							"Get hook of backed property %z::%z with set hook may not return by reference",
							&pSub->sDisp,pName);
						if( rc == SXERR_ABORT ){
							SySetRelease(&aInherited);
							return SXERR_ABORT;
						}
					}
				}
				SyHashDeleteEntry(&pSub->hAttr,(const void *)pName->zString,pName->nByte,0);
				rc = SySetPut(&aInherited,(const void *)&pOwn);
				if( rc != SXRET_OK ){
					SySetRelease(&aInherited);
					return rc;
				}
			}
			continue;
		}
		/* Collect the attribute. A private STATIC comes down too: php keeps one
		 * in the child's property table -- `B::$s` on `class A { private static
		 * $s; }` is "Cannot access private property B::$s", the visibility
		 * refusal, and not the undeclared-static one -- and nothing else could
		 * find it, so `static::$s` from a base method with the subclass as its
		 * late-static-binding target reported its own static as undeclared. Its
		 * storage is the DECLARING class's slot either way (nIdx is shared), so
		 * this is a second name for one static, exactly as php has it.
		 *
		 * These are gathered rather than installed here because php orders an
		 * instance's properties BASE-DECLARED FIRST, then the subclass's own,
		 * then trait members — while inheritance runs AFTER the subclass body
		 * has already filled hAttr. They are prepended below. */
		rc = SySetPut(&aInherited,(const void *)&pAttr);
		if( rc != SXRET_OK ){
			SySetRelease(&aInherited);
			return rc;
		}
	}
	/* Prepend the collected base attributes so hAttr reads base-first. The
	 * table's iteration list is what every object-iteration consumer walks
	 * (var_dump/print_r, get_object_vars, foreach, (array) casts, json_encode),
	 * so this ordering is user-visible — json_encode emits its keys in exactly
	 * this order. SyHashInsert is a HEAD insert, so walking the collected set
	 * backwards leaves the base's own declaration order at the front. */
	if( SySetUsed(&aInherited) > 0 ){
		ph7_class_attr **apInherited = (ph7_class_attr **)SySetBasePtr(&aInherited);
		sxu32 n = SySetUsed(&aInherited);
		while( n > 0 ){
			ph7_class_attr *pIn = apInherited[--n];
			/* Under php's STORAGE name, which is the plain one for everything but
			 * an inherited private instance property. */
			const SyString *pKey = PH7_ClassAttrStorageName(pGen->pVm,pSub,pIn);
			if( pKey != &pIn->sName ){
				pSub->iFlags |= PH7_CLASS_SHADOW_PROP;
				/* ...and WHICH plain name it is hidden under, so the per-access
				 * screen in OoScopePrivateAttr can answer without a lookup. */
				pSub->nShadowName |= OoShadowNameBit(SyHashKey(&pSub->hAttr,
					(const void *)SyStringData(&pIn->sName),SyStringLength(&pIn->sName)));
			}
			rc = SyHashInsert(&pSub->hAttr,(const void *)pKey->zString,pKey->nByte,pIn);
			if( rc != SXRET_OK ){
				SySetRelease(&aInherited);
				return rc;
			}
		}
	}
	/* Inherit the base's CONSTANTS (separate namespace: hConst). Constants are not
	 * part of instance iteration, so no base-first ordering dance is needed — a plain
	 * copy of every constant the subclass did not itself redeclare. A subclass that
	 * redeclares a base FINAL constant is a fatal (PHP 8.1). */
	SyHashResetLoopCursor(&pBase->hConst);
	while((pEntry = SyHashGetNextEntry(&pBase->hConst)) != 0 ){
		SyHashEntry *pOwn;
		pAttr = (ph7_class_attr *)pEntry->pUserData;
		pName = &pAttr->sName;
		if( pAttr->iProtection == PH7_CLASS_PROT_PRIVATE ){
			/* A private CONSTANT is not inherited at all: php answers `B::K` with
			 * "Undefined constant B::K", never with the visibility refusal it words
			 * for `A::K`. Copying it down said "Cannot access private constant
			 * B::K" -- and let `static::K` from a base method find one php does
			 * not. A base method's own `self::K` resolves against A directly. */
			continue;
		}
		if( (pOwn = SyHashGet(&pSub->hConst,(const void *)pName->zString,pName->nByte)) != 0 ){
			if( (pAttr->iFlags & PH7_CLASS_ATTR_FINAL) ){
				/* Cannot override a final class constant. Report the class that
				 * originally declared it (pDeclClass) for a multi-level chain -- and a
				 * TRAIT-declared one belongs to the class that composed it. */
				ph7_class *pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pBase);
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,pSub->nLine,
					"%z::%z cannot override final constant %z::%z",
					&pSub->sDisp,pName,&pOwner->sDisp,pName);
				if( rc == SXERR_ABORT ){
					SySetRelease(&aInherited);
					return SXERR_ABORT;
				}
			}else if( ((ph7_class_attr *)pOwn->pUserData)->iProtection > pAttr->iProtection ){
				/* A constant may not narrow what it overrides (`public` to `protected`),
				 * named for the class or interface that declared it */
				static const char *azProt[] = { "", "public", "protected", "private" };
				ph7_class *pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pBase);
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,pSub->nLine,
					"Access level to %z::%z must be %s (as in %s %z)%s",
					&pSub->sDisp,pName,azProt[pAttr->iProtection & 3],
					(pOwner->iFlags & PH7_CLASS_INTERFACE) ? "interface" : "class",&pOwner->sDisp,
					pAttr->iProtection == PH7_CLASS_PROT_PUBLIC ? "" : " or weaker");
				if( rc == SXERR_ABORT ){
					SySetRelease(&aInherited);
					return SXERR_ABORT;
				}
			}else{
				ph7_class *pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pBase);
				rc = PH7_ClassConstTypeCheck(&(*pGen),pSub,pOwner,pAttr,(ph7_class_attr *)pOwn->pUserData);
				if( rc == SXERR_ABORT ){
					SySetRelease(&aInherited);
					return SXERR_ABORT;
				}
			}
			continue;
		}
		rc = SyHashInsertTail(&pSub->hConst,(const void *)pName->zString,pName->nByte,pAttr);
		if( rc != SXRET_OK ){
			SySetRelease(&aInherited);
			return rc;
		}
	}
	SySetRelease(&aInherited);
	/* The subclass's OVERRIDES are judged first, in the base's function-table order
	 * (OoMethodTableOrder): php names the first incompatible one and hears the
	 * deprecations in that order. The install below keeps the hash's own walk, which
	 * the copies' order in pSub->hMethod is built on. */
	{
		SySet aOrd;
		SyHashEntry **apOrd;
		sxu32 nOrd;
		SySetInit(&aOrd,&pGen->pVm->sAllocator,sizeof(SyHashEntry *));
		OoMethodTableOrder(pBase,&aOrd);
		apOrd = (SyHashEntry **)SySetBasePtr(&aOrd);
		for( nOrd = 0 ; nOrd < SySetUsed(&aOrd) ; ++nOrd ){
			SyHashEntry *pOwn;
			SyString sKey;
			pEntry = apOrd[nOrd];
			/* Make sure the private/final methods are not redeclared in the subclass.
			 * The identity inherited is the base's HASH KEY, not sFunc.sName — the same
			 * rule PH7_ClassUseTrait copies a trait by. A trait adaptation leaves the
			 * composed class holding entries whose key is the name the class ANSWERS to
			 * over a struct named otherwise: `A::m insteadof B` is the key `m` over A's
			 * struct, and an abstract requirement's key can hold whatever answers it. */
			pMeth = (ph7_class_method *)pEntry->pUserData;
			SyStringInitFromBuf(&sKey,(const char *)pEntry->pKey,pEntry->nKeyLen);
			pName = &sKey;
			if( (pOwn = SyHashGet(&pSub->hMethod,(const void *)pName->zString,pName->nByte)) != 0 ){
				ph7_class_method *pOwnMeth = (ph7_class_method *)pOwn->pUserData;
				ph7_class *pOwnDecl = (ph7_class *)pOwnMeth->sFunc.pUserData;
				if( (pOwnMeth->iFlags & PH7_CLASS_ATTR_ABSTRACT) != 0
				 && pOwnDecl && (pOwnDecl->iFlags & PH7_CLASS_TRAIT) != 0 ){
					/* A trait's `abstract` is a REQUIREMENT, not a member, and php lets an
					 * INHERITED method satisfy it: `trait T { abstract function need(); }
					 * class P { function need(){} } class C extends P { use T; }` composes
					 * there and was "Class C contains 1 abstract method" here, because the
					 * trait is applied before the base is inherited and the requirement then
					 * shadowed the very method that answers it. The satisfying declaration
					 * still has to be COMPATIBLE with the requirement -- and php words that
					 * one the other way round, naming the class that PROVIDES the method and
					 * the trait that asked for it. An inherited ABSTRACT method is judged the
					 * same way and stands in the requirement's place, as php keeps it. */
					rc = PH7_ClassCheckOverrideCompat(&(*pGen),pSub,pBase,pOwnMeth,pMeth,
						1|PH7_OVERRIDE_ANY_LEVEL);
					if( rc == SXERR_ABORT ){
						SySetRelease(&aOrd);
						return SXERR_ABORT;
					}
					pOwn->pUserData = (void *)pMeth;
					continue;
				}
				if( pMeth->iProtection == PH7_CLASS_PROT_PRIVATE && (pMeth->iFlags & PH7_CLASS_ATTR_FINAL)
				 && pName->nByte == sizeof("__construct")-1
				 && SyStrnicmp(pName->zString,"__construct",sizeof("__construct")-1) == 0 ){
					/* ...except a CONSTRUCTOR, the one private method php still holds
					 * to its `final` (do_inheritance_check_on_method's ZEND_ACC_CTOR):
					 * a `private final function __construct()` is how a class forbids
					 * its subclasses their own */
					rc = PH7_GenCompileError(&(*pGen),E_ERROR,((ph7_class_method *)pOwn->pUserData)->nLine,
						"Cannot override final method %z::%z()",&pBase->sDisp,&pOwnMeth->sFunc.sName);
					if( rc == SXERR_ABORT ){
						SySetRelease(&aOrd);
						return SXERR_ABORT;
					}
				}else if( pMeth->iProtection == PH7_CLASS_PROT_PRIVATE ){
					/* php: a base's PRIVATE method is never overridden — the child's
					 * declaration is an independent member of the same name, so neither
					 * the final rule nor the signature-compatibility rule applies to it
					 * (zend's do_inherit_method skips both for a private parent). PHL
					 * ran both: `class A { private function m($a){} } class B extends A
					 * { private function m($a,$b,$c){} }` was a fatal php compiles, and
					 * `final private` in the base fataled every child that reused the
					 * name — php only WARNS at the final-private DECLARATION and lets
					 * the child have the name. */
				}else if( PH7_ClassMethodIsHook(pName->zString,pName->nByte) ){
					/* A property HOOK's override -- its final rule and its signature --
					 * was judged with its property, in OoCheckPropRedeclare, ahead of
					 * the property's type as php judges it; and over a PRIVATE parent
					 * property php judges neither. */
				}else if( pMeth->iFlags & PH7_CLASS_ATTR_FINAL ){
					/* php: "Cannot override final method A::test()" */
					rc = PH7_GenCompileError(&(*pGen),E_ERROR,((ph7_class_method *)pOwn->pUserData)->nLine,
						"Cannot override final method %z::%z()",
						&pBase->sDisp,&pOwnMeth->sFunc.sName);   /* (the child's spelling) */
					(void)pSub;
					if( rc == SXERR_ABORT ){
						SySetRelease(&aOrd);
						return SXERR_ABORT;
					}
				}else{
					/* Check the override's signature is compatible with the parent's. */
					rc = PH7_ClassCheckOverrideCompat(&(*pGen),pBase,pSub,pMeth,
						(ph7_class_method *)pOwn->pUserData,1);
					if( rc == SXERR_ABORT ){
						SySetRelease(&aOrd);
						return SXERR_ABORT;
					}
				}
			}
		}
		SySetRelease(&aOrd);
	}
	SyHashResetLoopCursor(&pBase->hMethod);
	while((pEntry = SyHashGetNextEntry(&pBase->hMethod)) != 0 ){
		SyString sKey;
		pMeth = (ph7_class_method *)pEntry->pUserData;
		SyStringInitFromBuf(&sKey,(const char *)pEntry->pKey,pEntry->nKeyLen);
		pName = &sKey;
		if( SyHashGet(&pSub->hMethod,(const void *)pName->zString,pName->nByte) != 0 ){
			continue;   /* an override, judged above */
		}
		/* Install the method. php: a base class's private method is in the child's
		 * table too — an inherited public method calling $this->priv() must find it,
		 * and the LOOKUP has to find it for php's answer to `B::p()` to be
		 * "Call to private method A::p() from global scope" rather than
		 * "Call to undefined method B::p()". The call-site visibility check binds by
		 * DECLARING class (sFunc.pUserData), so child code and outsiders still cannot
		 * reach it; a private ctor copied down blocks `new Child` from outside like
		 * php's; and the surfaces that must NOT show an inherited private say so
		 * themselves (method_exists, get_class_methods, ReflectionClass::getMethods).
		 *
		 * STATIC privates used to be skipped here, on the reasoning that base methods
		 * reach them through self:: against the declaring class anyway. They do — but
		 * nothing else could: every spelling of `B::p()` (the call, `['B','p']()`,
		 * call_user_func, a first-class callable) reported the name as UNDEFINED, and
		 * `static::p()` from the base with a subclass as the late-static-binding
		 * target could not find its own method. */
		rc = SyHashInsert(&pSub->hMethod,(const void *)pName->zString,pName->nByte,pMeth);
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	/* All done */
	return SXRET_OK;
}
/*
 * Do these two compiled property defaults say the same thing? A raw memcmp of the
 * two instruction buffers is not that question: an instruction carries the LINE it
 * was compiled from and a literal travels as an INDEX into the VM's constant table,
 * so `public $p = 1` written in a trait and the same `public $p = 1` written in the
 * composing class compare as different bytes and made php's incompatible-property
 * fatal fire on a class php composes without a word. Compare what the instructions
 * MEAN instead: the opcode, its operands, and for a constant load the VALUE behind
 * the index.
 */
static int VmTraitLiteralSame(ph7_vm *pVm,sxu32 nLeft,sxu32 nRight)
{
	ph7_value *pLeft,*pRight;
	if( nLeft == nRight ){
		return 1;
	}
	pLeft  = (ph7_value *)SySetAt(&pVm->aLitObj,nLeft);
	pRight = (ph7_value *)SySetAt(&pVm->aLitObj,nRight);
	if( pLeft == 0 || pRight == 0 ){
		return 0;
	}
	if( (pLeft->iFlags & ~MEMOBJ_AUX) != (pRight->iFlags & ~MEMOBJ_AUX) ){
		return 0;
	}
	if( SyBlobLength(&pLeft->sBlob) != SyBlobLength(&pRight->sBlob)
	 || (SyBlobLength(&pLeft->sBlob) > 0
	     && SyMemcmp(SyBlobData(&pLeft->sBlob),SyBlobData(&pRight->sBlob),
	                 SyBlobLength(&pLeft->sBlob)) != 0) ){
		return 0;
	}
	if( (pLeft->iFlags & MEMOBJ_INT) && pLeft->x.iVal != pRight->x.iVal ){
		return 0;
	}
	if( (pLeft->iFlags & MEMOBJ_REAL) && pLeft->rVal != pRight->rVal ){
		return 0;
	}
	return 1;
}
static int VmTraitByteCodeSame(ph7_vm *pVm,SySet *pLeft,SySet *pRight)
{
	VmInstr *aLeft,*aRight;
	sxu32 n,nUsed;
	nUsed = SySetUsed(pLeft);
	if( nUsed != SySetUsed(pRight) ){
		return 0;
	}
	if( nUsed < 1 ){
		return 1;
	}
	aLeft  = (VmInstr *)SySetBasePtr(pLeft);
	aRight = (VmInstr *)SySetBasePtr(pRight);
	for( n = 0 ; n < nUsed ; ++n ){
		if( aLeft[n].iOp != aRight[n].iOp || aLeft[n].iP1 != aRight[n].iP1 ){
			return 0;
		}
		if( aLeft[n].iOp == PH7_OP_LOADC ){
			if( !VmTraitLiteralSame(pVm,aLeft[n].iP2,aRight[n].iP2) ){
				return 0;
			}
			continue;
		}
		if( aLeft[n].iP2 != aRight[n].iP2 || aLeft[n].p3 != aRight[n].p3 ){
			return 0;
		}
	}
	return 1;
}
/*
 * php converts a typed CONSTANT's int to float when the declaration is checked, as it
 * does a property's, so `const float K = 1` holds float(1) from the start. Here that
 * conversion waits for the first read, and the folded default is still the int: widen
 * it the same way before comparing. Only a type naming float and not int widens --
 * `int|float` keeps the int an int.
 */
static void VmTraitConstWiden(const ph7_class_attr *pTyped,ph7_value *pVal)
{
	sxu32 nTypes = 0;
	if( pTyped == 0 || (pTyped->iFlags & PH7_CLASS_ATTR_TYPED) == 0
		|| (pVal->iFlags & (MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_BOOL)) != MEMOBJ_INT ){
		return;
	}
	if( pTyped->iFlags & PH7_CLASS_ATTR_UNION ){
		ph7_type_alt *aAlt = (ph7_type_alt *)SySetBasePtr(&pTyped->aUnionAlts);
		sxu32 n;
		for( n = 0 ; n < SySetUsed(&pTyped->aUnionAlts) ; ++n ){
			if( aAlt[n].nType != SXU32_HIGH ){
				nTypes |= aAlt[n].nType;
			}
		}
	}else if( pTyped->nType != SXU32_HIGH ){
		nTypes = pTyped->nType;
	}
	if( (nTypes & MEMOBJ_REAL) && (nTypes & MEMOBJ_INT) == 0 ){
		PH7_MemObjToReal(pVal);
	}
}
/*
 * The value one declaration's default folds to. A declaration with NO default holds null
 * when it is an untyped property -- php stores null in its slot, the same null `= null`
 * stores, so `public $p;` against `public $p = null;` composes -- and holds nothing at all
 * when it is typed: `?int $p;` is uninitialized, which no default equals.
 */
static int VmTraitFoldDefault(ph7_vm *pVm,const ph7_class_attr *pAttr,ph7_value *pOut)
{
	if( SySetUsed(&pAttr->aByteCode) < 1 ){
		return (pAttr->iFlags & (PH7_CLASS_ATTR_TYPED|PH7_CLASS_ATTR_CONSTANT)) == 0;
	}
	return PH7_ClassFoldDefault(pVm,(SySet *)&pAttr->aByteCode,pOut);
}
/*
 * Two defaults that are spelled differently can still be the same VALUE, and the value
 * is what php compares: it holds each default as its compiler FOLDED it and asks `===`.
 * `= 1+1` against `= 2` composes, and so does a trait's `float $t = 1` against the
 * class's `float $t = 1.0` -- the int was converted to the declared float when the
 * default was checked, so both hold float(1). Where the program text matches, nothing
 * needs running; where it does not, fold both and compare what they fold to. A default
 * naming a constant is compared as the value php's linking resolves it to.
 */
static int VmTraitDefaultsMatch(ph7_vm *pVm,ph7_class_attr *pLeft,ph7_class_attr *pRight,int bConst)
{
	ph7_value sLeft,sRight;
	int bSame = 0;
	if( VmTraitByteCodeSame(pVm,&pLeft->aByteCode,&pRight->aByteCode) ){
		return 1;
	}
	PH7_MemObjInit(pVm,&sLeft);
	PH7_MemObjInit(pVm,&sRight);
	{
		/* Each side as php holds it when the class LINKS: folded, or -- for a
		 * default naming a constant -- resolved. A name nothing has defined
		 * yet is php's to resolve at link time, so it is not judged here. */
		int rcL = VmTraitFoldDefault(pVm,pLeft,&sLeft) ? 1
			: OoResolveDefault(pVm,&pLeft->aByteCode,&sLeft);
		int rcR = VmTraitFoldDefault(pVm,pRight,&sRight) ? 1
			: OoResolveDefault(pVm,&pRight->aByteCode,&sRight);
		if( rcL == 1 && rcR == 1 ){
			if( bConst ){
				VmTraitConstWiden(pLeft,&sLeft);
				VmTraitConstWiden(pLeft,&sRight);
			}
			bSame = PH7_MemObjCmp(&sLeft,&sRight,TRUE,0) == 0;
		}else if( (rcL == 0 && rcR >= 0) || (rcR == 0 && rcL >= 0) ){
			bSame = 1;
		}
	}
	PH7_MemObjRelease(&sLeft);
	PH7_MemObjRelease(&sRight);
	return bSame;
}
/*
 * Two constant declarations php considers the SAME declaration. Composing a trait over a
 * name that is already taken is only a conflict when the definition differs, and php's
 * notion of "differs" covers the whole declaration, not just the value: `final const K='x'`
 * against `const K='x'` conflicts, and so does `public const K` against `private const K`
 * and `const int K=1` against `const K=1`.
 */
static int VmTraitConstDefsMatch(ph7_vm *pVm,ph7_class_attr *pLeft,ph7_class_attr *pRight)
{
	sxi32 iMask = PH7_CLASS_ATTR_FINAL|PH7_CLASS_ATTR_TYPED|PH7_CLASS_ATTR_ABSTRACT;
	if( pLeft->iProtection != pRight->iProtection ){
		return 0;
	}
	if( (pLeft->iFlags & iMask) != (pRight->iFlags & iMask) ){
		return 0;
	}
	if( SyStringCmp(&pLeft->sTypeName,&pRight->sTypeName,SyMemcmp) != 0 ){
		return 0;
	}
	return VmTraitDefaultsMatch(pVm,pLeft,pRight,1);
}
/*
 * The same test for a PROPERTY. php compares the default only once the declaration
 * agrees -- visibility, `static`, `readonly` and an invariant type -- so `public $p;`
 * against `protected $p = null;`, `public static $p = null;` or `public ?int $p = null;`
 * conflicts although both hold null. The declared type is held in its canonical text,
 * which folds `int|null` and `?int` to one spelling; a class name compares without case.
 */
static int VmTraitPropDefsMatch(ph7_vm *pVm,ph7_class_attr *pLeft,ph7_class_attr *pRight)
{
	sxi32 iMask = PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_READONLY|PH7_CLASS_ATTR_TYPED;
	if( pLeft->iProtection != pRight->iProtection ){
		return 0;
	}
	if( (pLeft->iFlags & iMask) != (pRight->iFlags & iMask) ){
		return 0;
	}
	if( SyStringCmp(&pLeft->sTypeName,&pRight->sTypeName,SyStrnicmp) != 0 ){
		return 0;
	}
	return VmTraitDefaultsMatch(pVm,pLeft,pRight,0);
}
/*
 * A private copy of a trait member's record for one composing class. php composes a trait
 * into each using class SEPARATELY, so a trait's STATIC property is one slot per class --
 * `trait T { public static $c = 0; } class A { use T; } class B { use T; }` gives A and B a
 * counter each -- and a trait CONSTANT is evaluated per class, so `const K = self::J` reads
 * the J of whichever class composed it. Copying the record by POINTER gave every using class
 * the same storage slot and the same memoized value.
 *
 * The copy shares its source's compiled byte-code and attribute sets, which are read-only
 * once compilation is past; what it does NOT share is nIdx, the storage slot, and the
 * per-evaluation flags. pDeclClass stays the TRAIT, so every scope and naming rule still
 * finds the composing class through it.
 */
static ph7_class_attr * VmCloneTraitAttr(ph7_vm *pVm,ph7_class_attr *pSrc)
{
	ph7_class_attr *pNew = (ph7_class_attr *)SyMemBackendPoolAlloc(&pVm->sAllocator,
		sizeof(ph7_class_attr));
	if( pNew == 0 ){
		return 0;
	}
	SyMemcpy((const void *)pSrc,(void *)pNew,sizeof(ph7_class_attr));
	pNew->nIdx = SXU32_HIGH; /* its own storage slot, reserved at this class's mount */
	SyZero(&pNew->sStoreName,sizeof(SyString)); /* ...and its own mangled name, which
	                          * names the class that COMPOSED it and not the source's */
	pNew->iFlags &= ~(PH7_CLASS_ATTR_EVALING|PH7_CLASS_ATTR_STATIC_DEFER);
	return pNew;
}
/*
 * Apply a trait to a class: copy all methods and attributes from the trait
 * into the target class. Unlike inheritance, traits copy ALL members including
 * private ones. Members already defined in the class take precedence.
 */
PH7_PRIVATE sxi32 PH7_ClassUseTrait(ph7_gen_state *pGen,ph7_class *pClass,ph7_class *pTrait)
{
	ph7_class_method *pMeth;
	ph7_class_attr *pAttr;
	SyHashEntry *pEntry;
	SyString *pName;
	sxi32 rc;
	/* Detect cyclic trait composition (e.g. trait A { use B; } trait B { use A; }) */
	if( pTrait->iFlags & PH7_CLASS_TRAIT_VISITING ){
		rc = PH7_GenCompileError(pGen,E_ERROR,pTrait->nLine,
			"Trait circular reference detected: %z is already being applied",&pTrait->sDisp);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		return SXRET_OK;
	}
	pTrait->iFlags |= PH7_CLASS_TRAIT_VISITING;
	rc = SXRET_OK;
	if( PH7_GenTraitDeprecation(&(*pGen),pClass,pTrait) == SXERR_ABORT ){
		pTrait->iFlags &= ~PH7_CLASS_TRAIT_VISITING;
		return SXERR_ABORT;
	}
	/* Copy attributes from the trait */
	SyHashResetLoopCursor(&pTrait->hAttr);
	while((pEntry = SyHashGetNextEntry(&pTrait->hAttr)) != 0 ){
		SyHashEntry *pExisting;
		pAttr = (ph7_class_attr *)pEntry->pUserData;
		pName = &pAttr->sName;
		if( (pClass->iFlags & PH7_CLASS_READONLY)
		 && (pAttr->iFlags & (PH7_CLASS_ATTR_READONLY|PH7_CLASS_ATTR_CONSTANT)) == 0 ){
			/* a readonly class's properties are all readonly: a trait's plain (or
			 * static) one is php's refusal, on the class's line */
			rc = PH7_GenCompileError(pGen,E_ERROR,pClass->nLine,
				"Readonly class %z cannot use trait with a non-readonly property %z::$%z",
				&pClass->sDisp,&pTrait->sDisp,pName);
			pTrait->iFlags &= ~PH7_CLASS_TRAIT_VISITING;
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
		pExisting = SyHashGet(&pClass->hAttr,(const void *)pName->zString,pName->nByte);
		if( pExisting != 0 ){
			/* The name is taken. What decides is the definition ALREADY standing --
			 * the class's own body just as much as an earlier trait's -- and whether
			 * its default is the same one. Looking the name up in the traits applied
			 * so far and comparing only THEN let a class-body property through:
			 * `class M { use TA, TB; public $p = 3; }` said nothing when TA arrived
			 * (no trait held the name yet) and then blamed the wrong pair when TB did. */
			ph7_class_attr *pClassAttr = (ph7_class_attr *)pExisting->pUserData;
			int bHooked = ((pAttr->iFlags | pClassAttr->iFlags)
				& (PH7_CLASS_ATTR_HOOK_GET|PH7_CLASS_ATTR_HOOK_SET)) != 0;
			if( bHooked || !VmTraitPropDefsMatch(pGen->pVm,pAttr,pClassAttr) ){
				/* php names the FIRST definition rather than the standing one: when the
				 * holder is the composing class itself, it walks the traits applied so
				 * far and names the first that declares the property, so the same class
				 * body reads "M and TA" with one trait behind it and "TA and TB" with
				 * two. The sentence ends with a clause of its own and lets the fatal's
				 * " in %s on line %u" finish it -- the line is the composing class's. */
				ph7_class *pHolder = pClassAttr->pDeclClass;
				if( pHolder == 0 || pHolder == pClass ){
					ph7_class **apUsedTraits = (ph7_class **)SySetBasePtr(&pClass->aTrait);
					sxu32 nUsed = SySetUsed(&pClass->aTrait);
					sxu32 k;
					pHolder = pClass;
					for(k = 0; k < nUsed; k++){
						if( PH7_ClassExtractAttribute(apUsedTraits[k],pName->zString,pName->nByte) ){
							pHolder = apUsedTraits[k];
							break;
						}
					}
				}
				rc = bHooked
					/* php refuses ANY pair once a hook is on either side, the same
					 * definition included: there is no resolution for hooks yet */
					? PH7_GenCompileError(pGen,E_ERROR,pClass->nLine,
					"%z and %z define the same hooked property ($%z) in the composition of %z. "
					"Conflict resolution between hooked properties is currently not supported. "
					"Class was composed",
					&pHolder->sDisp,&pTrait->sDisp,pName,&pClass->sDisp)
					: PH7_GenCompileError(pGen,E_ERROR,pClass->nLine,
					"%z and %z define the same property ($%z) in the composition of %z. "
					"However, the definition differs and is considered incompatible. "
					"Class was composed",
					&pHolder->sDisp,&pTrait->sDisp,pName,&pClass->sDisp);
				if( rc == SXERR_ABORT ){
					goto cleanup;
				}
			}
			continue;
		}
		if( pAttr->iFlags & PH7_CLASS_ATTR_STATIC ){
			/* One slot per composing class (see VmCloneTraitAttr). */
			ph7_class_attr *pOwnCopy = VmCloneTraitAttr(pGen->pVm,pAttr);
			if( pOwnCopy == 0 ){
				rc = SXERR_MEM;
				goto cleanup;
			}
			pAttr = pOwnCopy;
		}
		rc = SyHashInsertTail(&pClass->hAttr,(const void *)pName->zString,pName->nByte,pAttr);
		if( rc != SXRET_OK ){
			goto cleanup;
		}
		/* A trait's private is the COMPOSING class's own (php composes it in), so
		 * the mask has to name it here too. */
		PH7_ClassNotePrivateName(pClass,pAttr);
	}
	/* Copy constants from the trait (PHP 8.2 trait constants; separate hConst
	 * namespace). The name being taken is only a conflict when the DEFINITION differs,
	 * exactly as for a property above -- php compares the value, the visibility, the
	 * `final` flag and the declared type, and lets two identical declarations through
	 * (`trait A { const K='x'; } trait B { const K='x'; }` composes fine). A definition
	 * inherited from a BASE class is not part of the comparison: a trait constant
	 * overrides one, silently, the way a class-body constant does. */
	SyHashResetLoopCursor(&pTrait->hConst);
	while((pEntry = SyHashGetNextEntry(&pTrait->hConst)) != 0 ){
		SyHashEntry *pExisting;
		pAttr = (ph7_class_attr *)pEntry->pUserData;
		pName = &pAttr->sName;
		pExisting = SyHashGet(&pClass->hConst,(const void *)pName->zString,pName->nByte);
		if( pExisting != 0 ){
			ph7_class_attr *pHave = (ph7_class_attr *)pExisting->pUserData;
			ph7_class *pHolder = pHave->pDeclClass;
			if( pHolder && pHolder != pClass
			 && (pHolder->iFlags & PH7_CLASS_TRAIT) == 0
			 && PH7_VmInstanceOf(pClass,pHolder) ){
				/* Inherited from a base class: the trait's definition replaces it. */
				ph7_class_attr *pOwnCopy = VmCloneTraitAttr(pGen->pVm,pAttr);
				if( pOwnCopy == 0 ){
					rc = SXERR_MEM;
					goto cleanup;
				}
				SyHashDeleteEntry2(pExisting);
				rc = SyHashInsertTail(&pClass->hConst,(const void *)pName->zString,pName->nByte,pOwnCopy);
				if( rc != SXRET_OK ){
					goto cleanup;
				}
				continue;
			}
			if( pHave->iFlags & PH7_CLASS_ATTR_ENUMCASE ){
				/* An enum CASE is no constant a trait may define alongside, equal
				 * or not: php refuses the trait by name. */
				rc = PH7_GenCompileError(pGen,E_ERROR,pClass->nLine,
					"Cannot use trait %z, because %z::%z conflicts with enum case %z::%z",
					&pTrait->sDisp,&pTrait->sDisp,pName,&pClass->sDisp,pName);
				if( rc == SXERR_ABORT ){
					goto cleanup;
				}
				continue;
			}
			if( !VmTraitConstDefsMatch(pGen->pVm,pAttr,pHave) ){
				/* php names the FIRST definition, as the property path does. */
				if( pHolder == 0 || pHolder == pClass ){
					ph7_class **apUsedTraits = (ph7_class **)SySetBasePtr(&pClass->aTrait);
					sxu32 nUsed = SySetUsed(&pClass->aTrait);
					sxu32 k;
					pHolder = pClass;
					for(k = 0; k < nUsed; k++){
						if( PH7_ClassExtractConstant(apUsedTraits[k],pName->zString,pName->nByte) ){
							pHolder = apUsedTraits[k];
							break;
						}
					}
				}
				rc = PH7_GenCompileError(pGen,E_ERROR,pClass->nLine,
					"%z and %z define the same constant (%z) in the composition of %z. "
					"However, the definition differs and is considered incompatible. "
					"Class was composed",
					&pHolder->sDisp,&pTrait->sDisp,pName,&pClass->sDisp);
				if( rc == SXERR_ABORT ){
					goto cleanup;
				}
			}
			continue;
		}
		{
			/* Evaluated per composing class (`const K = self::J`), so one record each. */
			ph7_class_attr *pOwnCopy = VmCloneTraitAttr(pGen->pVm,pAttr);
			if( pOwnCopy == 0 ){
				rc = SXERR_MEM;
				goto cleanup;
			}
			rc = SyHashInsertTail(&pClass->hConst,(const void *)pName->zString,pName->nByte,pOwnCopy);
		}
		if( rc != SXRET_OK ){
			goto cleanup;
		}
	}
	/* Copy methods from the trait. The identity copied is the trait's HASH KEY,
	 * not sFunc.sName: the key is the name the trait answers to, which an
	 * adaptation rule can have made over another trait's struct. */
	SyHashResetLoopCursor(&pTrait->hMethod);
	while((pEntry = SyHashGetNextEntry(&pTrait->hMethod)) != 0 ){
		SyHashEntry *pClassMethEntry;
		SyString sKey;
		pMeth = (ph7_class_method *)pEntry->pUserData;
		SyStringInitFromBuf(&sKey,(const char *)pEntry->pKey,pEntry->nKeyLen);
		pName = &sKey;
		pClassMethEntry = SyHashGet(&pClass->hMethod,(const void *)pName->zString,pName->nByte);
		if( pClassMethEntry != 0 ){
			/* Method already exists in the class. An ABSTRACT trait method is a
			 * REQUIREMENT, not an implementation: php satisfies it with any concrete
			 * method of the same name (from the class body or another trait) — no
			 * collision. Only two CONCRETE trait methods actually conflict. */
			ph7_class_method *pExistingMeth = (ph7_class_method *)pClassMethEntry->pUserData;
			int bIncomingAbstract = (pMeth->iFlags & PH7_CLASS_ATTR_ABSTRACT) != 0;
			int bExistingAbstract = (pExistingMeth->iFlags & PH7_CLASS_ATTR_ABSTRACT) != 0;
			ph7_class **apUsedTraits;
			sxu32 nUsed,k;
			if( bIncomingAbstract ){
				/* Incoming abstract requirement: the existing (concrete or abstract)
				 * method already covers this name — keep it. */
				continue;
			}
			/* A method the class declares ITSELF wins over every trait, however many
			 * of them offer the name: php reports no collision at all for
			 * `class M { use TA, TB; public function m(){} }`. An ABSTRACT one wins
			 * too: php keeps the class's `abstract function f()` over a trait's
			 * concrete `f`, so the class stays abstract and a subclass is judged
			 * against the class's signature, not the trait's. */
			if( (ph7_class *)pExistingMeth->sFunc.pUserData == pClass ){
				continue;
			}
			if( bExistingAbstract ){
				/* Existing entry is only an abstract requirement (from an earlier
				 * trait): the incoming concrete method satisfies and replaces it. */
				pClassMethEntry->pUserData = (void *)pMeth;
				continue;
			}
			/* Two names are not two METHODS. A trait that `use`s another trait
			 * flattens it by sharing the very ph7_class_method the origin trait
			 * compiled, so a method reaching the class down two composition paths
			 * arrives as the SAME struct both times -- which is php's own test
			 * (zend compares the two functions' op_array.opcodes) and why
			 * `trait TB { use TA; } class M { use TB, TA; }` composes there and
			 * fatalled here. Only two genuinely different definitions collide. */
			if( pExistingMeth == pMeth ){
				continue;
			}
			/* Both concrete: a genuine collision only when the OTHER definition came
			 * from another trait (a concrete one). A class-body method wins silently. */
			apUsedTraits = (ph7_class **)SySetBasePtr(&pClass->aTrait);
			nUsed = SySetUsed(&pClass->aTrait);
			for(k = 0; k < nUsed; k++){
				ph7_class_method *pOtherMeth = PH7_ClassExtractMethod(apUsedTraits[k],pName->zString,pName->nByte);
				if( pOtherMeth != 0 && pOtherMeth != pMeth
				 && (pOtherMeth->iFlags & PH7_CLASS_ATTR_ABSTRACT) == 0 ){
					/* Two different traits define the same CONCRETE method with no
					 * resolution. php reports the line of the COMPOSING class, not
					 * the one the losing definition was written on. */
					rc = PH7_GenCompileError(pGen,E_ERROR,pClass->nLine,
						"Trait method %z::%z has not been applied as %z::%z, "
						"because of collision with %z::%z",
						&pTrait->sDisp,pName,
						&pClass->sDisp,pName,
						&apUsedTraits[k]->sDisp,pName);
					if( rc == SXERR_ABORT ){
						goto cleanup;
					}
					break;
				}
			}
			/* Class-defined method takes precedence */
			continue;
		}
		rc = SyHashInsert(&pClass->hMethod,(const void *)pName->zString,pName->nByte,pMeth);
		if( rc != SXRET_OK ){
			goto cleanup;
		}
	}
	/* Record trait in the class */
	SySetPut(&pClass->aTrait,(const void *)&pTrait);
cleanup:
	/* Always clear visiting flag, even on error paths */
	pTrait->iFlags &= ~PH7_CLASS_TRAIT_VISITING;
	SXUNUSED(pGen);
	return rc;
}
/*
 * Judge each ABSTRACT method pTrait brought to pClass against the method that
 * holds its name once every trait is applied: the class's own, a trait's
 * concrete one, or an earlier trait's requirement. php words it with the holder
 * as the child, and names an earlier requirement after ITS trait. The access
 * level is not checked, as in php (an `abstract protected` requirement long
 * stood for a private implementation). An INHERITED method is judged when the
 * base is, in PH7_ClassInherit.
 */
PH7_PRIVATE sxi32 PH7_ClassCheckTraitRequirements(ph7_gen_state *pGen,ph7_class *pClass,ph7_class *pTrait)
{
	SyHashEntry *pEntry;
	SyHashResetLoopCursor(&pTrait->hMethod);
	while((pEntry = SyHashGetNextEntry(&pTrait->hMethod)) != 0 ){
		ph7_class_method *pMeth = (ph7_class_method *)pEntry->pUserData;
		if( (pMeth->iFlags & PH7_CLASS_ATTR_ABSTRACT) == 0
		 || PH7_ClassMethodIsHook((const char *)pEntry->pKey,pEntry->nKeyLen) ){
			continue;
		}
		if( PH7_ClassBindTraitRequirement(&(*pGen),pClass,pMeth,
				(const char *)pEntry->pKey,pEntry->nKeyLen,0) == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	return SXRET_OK;
}
/*
 * Bind ONE trait requirement, pMeth, under zName: judge it against the method
 * holding that name, or -- when nothing does and pInstall is given -- install
 * pInstall there, which is what leaves the class abstract. A holder that is the
 * requirement itself, or the copy an adaptation (`f as protected`) made of it,
 * answers nothing.
 */
PH7_PRIVATE sxi32 PH7_ClassBindTraitRequirement(ph7_gen_state *pGen,ph7_class *pClass,
	ph7_class_method *pMeth,const char *zName,sxu32 nName,ph7_class_method *pInstall)
{
	ph7_class_method *pHave;
	ph7_class *pHaveDecl;
	SyHashEntry *pHeld;
	int iFlags = 1|PH7_OVERRIDE_ANY_LEVEL;
	pHeld = SyHashGet(&pClass->hMethod,(const void *)zName,nName);
	if( pHeld == 0 ){
		if( pInstall ){
			return SyHashInsert(&pClass->hMethod,(const void *)zName,nName,pInstall);
		}
		return SXRET_OK;
	}
	pHave = (ph7_class_method *)pHeld->pUserData;
	pHaveDecl = (ph7_class *)pHave->sFunc.pUserData;
	if( pHave == pMeth ){
		return SXRET_OK;
	}
	if( (pHave->iFlags & PH7_CLASS_ATTR_ABSTRACT) && pHaveDecl
	 && (pHaveDecl->iFlags & PH7_CLASS_TRAIT) ){
		if( pHaveDecl == (ph7_class *)pMeth->sFunc.pUserData
		 && SyStringCmp(&pHave->sFunc.sName,&pMeth->sFunc.sName,SyMemcmp) == 0 ){
			return SXRET_OK;
		}
		iFlags |= PH7_OVERRIDE_CHILD_DECL;
	}else if( pHeld->nKeyLen != pHave->sFunc.sName.nByte
	 || SyStrnmicmp((const char *)pHeld->pKey,pHave->sFunc.sName.zString,pHeld->nKeyLen) != 0 ){
		/* A name held over a struct named otherwise: php's sentences name what the
		 * class answers to (`C::g`). The check is judged on a copy under the held
		 * name -- kept, not stacked, since an unresolved pair is recorded for the run
		 * to settle. */
		ph7_class_method *pNamed = (ph7_class_method *)SyMemBackendPoolAlloc(
			&pGen->pVm->sAllocator,sizeof(ph7_class_method));
		if( pNamed ){
			SyMemcpy(pHave,pNamed,sizeof(ph7_class_method));
			SyStringInitFromBuf(&pNamed->sFunc.sName,pHeld->pKey,pHeld->nKeyLen);
			pHave = pNamed;
		}
	}
	if( PH7_ClassCheckOverrideCompat(&(*pGen),pClass,pClass,pMeth,pHave,iFlags) == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	return SXRET_OK;
}
/*
 * Inherit an object interface from another object interface.
 * According to the PHP language reference manual.
 *  Object interfaces allow you to create code which specifies which methods a class
 *  must implement, without having to define how these methods are handled.
 *  Interfaces are defined using the interface keyword, in the same way as a standard
 *  class, but without any of the methods having their contents defined.
 *  All methods declared in an interface must be public, this is the nature of an interface.
 *
 * This function return SXRET_OK if the interface inheritance operation was successfully performed.
 * Any other return value indicates failure and the upper layer must generate an appropriate
 * error message.
 */
PH7_PRIVATE sxi32 PH7_ClassInterfaceInherit(ph7_class *pSub,ph7_class *pBase)
{
	ph7_class_method *pMeth;
	ph7_class_attr *pAttr;
	SyHashEntry *pEntry;
	SyString *pName;
	sxi32 rc;
	/* Install in the derived hashtable */
	SyHashInsert(&pBase->hDerived,(const void *)SyStringData(&pSub->sName),SyStringLength(&pSub->sName),pSub);
	SyHashResetLoopCursor(&pBase->hConst);
	/* Copy constants (interfaces carry only constants + method signatures) */
	while((pEntry = SyHashGetNextEntry(&pBase->hConst)) != 0 ){
		/* Make sure the constants are not redeclared in the subclass */
		pAttr = (ph7_class_attr *)pEntry->pUserData;
		pName = &pAttr->sName;
		if( SyHashGet(&pSub->hConst,(const void *)pName->zString,pName->nByte) == 0 ){
			/* Install the constant in the subclass */
			rc = SyHashInsertTail(&pSub->hConst,(const void *)pName->zString,pName->nByte,pAttr);
			if( rc != SXRET_OK ){
				return rc;
			}
		}
	}
	SyHashResetLoopCursor(&pBase->hMethod);
	/* Copy methods signature */
	while((pEntry = SyHashGetNextEntry(&pBase->hMethod)) != 0 ){
		/* Make sure the method are not redeclared in the subclass */
		pMeth = (ph7_class_method *)pEntry->pUserData;
		pName = &pMeth->sFunc.sName;
		if( SyHashGet(&pSub->hMethod,(const void *)pName->zString,pName->nByte) == 0 ){
			/* Install the method */
			rc = SyHashInsert(&pSub->hMethod,(const void *)pName->zString,pName->nByte,pMeth);
			if( rc != SXRET_OK ){
				return rc;
			}
		}
	}
	/* Mark as subclass */
	pSub->pBase = pBase;
	/* All done */
	return SXRET_OK;
}
/*
 * Implements an object interface in the given main class.
 * According to the PHP language reference manual.
 *  Object interfaces allow you to create code which specifies which methods a class
 *  must implement, without having to define how these methods are handled.
 *  Interfaces are defined using the interface keyword, in the same way as a standard
 *  class, but without any of the methods having their contents defined.
 *  All methods declared in an interface must be public, this is the nature of an interface.
 *
 * This function return SXRET_OK if the interface was successfully implemented.
 * Any other return value indicates failure and the upper layer must generate an appropriate
 * error message.
 */
PH7_PRIVATE sxi32 PH7_ClassImplement(ph7_class *pMain,ph7_class *pInterface)
{
	ph7_class_attr *pAttr;
	SyHashEntry *pEntry;
	SyString *pName;
	sxi32 rc;
	/* First off,copy all constants declared inside the interface (hConst namespace) */
	SyHashResetLoopCursor(&pInterface->hConst);
	while((pEntry = SyHashGetNextEntry(&pInterface->hConst)) != 0 ){
		/* Point to the constant declaration */
		pAttr = (ph7_class_attr *)pEntry->pUserData;
		pName = &pAttr->sName;
		/* Make sure the constant is not redeclared in the main class */
		if( SyHashGet(&pMain->hConst,pName->zString,pName->nByte) == 0 ){
			/* Install the constant */
			rc = SyHashInsertTail(&pMain->hConst,pName->zString,pName->nByte,pAttr);
			if( rc != SXRET_OK ){
				return rc;
			}
		}
	}
	/* Install in the interface container */
	SySetPut(&pMain->aInterface,(const void *)&pInterface);
	/* Install interface method stubs into the implementing class.
	 * Methods already defined in the class take precedence (they satisfy
	 * the interface contract). Stubs retain PH7_CLASS_ATTR_ABSTRACT so
	 * the unified check in GenStateCheckAbstractMethods catches missing ones.
	 */
	{
		ph7_class_method *pMeth;
		SyHashEntry *pMEntry;
		SyString *pMName;
		SyHashResetLoopCursor(&pInterface->hMethod);
		while((pMEntry = SyHashGetNextEntry(&pInterface->hMethod)) != 0 ){
			pMeth = (ph7_class_method *)pMEntry->pUserData;
			pMName = &pMeth->sFunc.sName;
			if( SyHashGet(&pMain->hMethod,(const void *)pMName->zString,pMName->nByte) == 0 ){
				rc = SyHashInsert(&pMain->hMethod,(const void *)pMName->zString,pMName->nByte,pMeth);
				if( rc != SXRET_OK ){
					return rc;
				}
			}
		}
	}
	return SXRET_OK;
}
/*
 * Create a class instance [i.e: Object in the PHP jargon] at run-time.
 * The following function is called when an object is created at run-time
 * typically when the PH7_OP_NEW/PH7_OP_CLONE instructions are executed.
 * Notes on object creation.
 *
 * According to PHP language reference manual.
 * To create an instance of a class, the new keyword must be used. An object will always
 * be created unless the object has a constructor defined that throws an exception on error.
 * Classes should be defined before instantiation (and in some cases this is a requirement).
 * If a string containing the name of a class is used with new, a new instance of that class
 * will be created. If the class is in a namespace, its fully qualified name must be used when
 * doing this.
 * Example #3 Creating an instance
 * <?php
 *  $instance = new SimpleClass();
 *   // This can also be done with a variable:
 * $className = 'Foo';
 * $instance = new $className(); // Foo()
 * ?>
 * In the class context, it is possible to create a new object by new self and new parent.
 * When assigning an already created instance of a class to a new variable, the new variable
 * will access the same instance as the object that was assigned. This behaviour is the same
 * when passing instances to a function. A copy of an already created object can be made by
 * cloning it.
 * Example #4 Object Assignment
 * <?php
 *  class SimpleClass(){
 *    public $var;
 *  };
 *  $instance = new SimpleClass();
 *  $assigned   =  $instance;
 *  $reference  =& $instance;
 *  $instance->var = '$assigned will have this value';
 *  $instance = null; // $instance and $reference become null
 *  var_dump($instance);
 *  var_dump($reference);
 *  var_dump($assigned);
 * ?>
 * The above example will output:
 * NULL
 * NULL
 * object(SimpleClass)#1 (1) {
 *  ["var"]=>
 *    string(30) "$assigned will have this value"
 * }
 * Example #5 Creating new objects
 * <?php
 * class Test
 * {
 *   static public function getNew()
 *   {
 *       return new static;
 *   }
 * }
 * class Child extends Test
 * {}
 * $obj1 = new Test();
 * $obj2 = new $obj1;
 * var_dump($obj1 !== $obj2);
 * $obj3 = Test::getNew();
 * var_dump($obj3 instanceof Test);
 * $obj4 = Child::getNew();
 * var_dump($obj4 instanceof Child);
 * ?>
 * The above example will output:
 * bool(true)
 * bool(true)
 * bool(true)
 * Note that Symisc Systems have introduced powerfull extension to
 * OO subsystem. For example a class attribute may have any complex
 * expression associated with it when declaring the attribute unlike
 * the standard PHP engine which would allow a single value.
 * Example:
 *  class myClass{
 *    public $var = 25<<1+foo()/bar();
 *  };
 * Refer to the official documentation for more information.
 */
/*
 * Hand out an object handle: the one freed LAST, as php's object store does
 * (`var_dump(new A); var_dump(new A);` both print #1), else a new one.
 */
PH7_PRIVATE sxu32 PH7_VmTakeObjHandle(ph7_vm *pVm)
{
	if( pVm->nTakenObjId ){
		/* the one a `new` took before its arguments ran (VmExecOpNew) */
		sxu32 nId = pVm->nTakenObjId;
		pVm->nTakenObjId = 0;
		return nId;
	}
	if( SySetUsed(&pVm->aFreeObjId) > 0 ){
		sxu32 nId = *(sxu32 *)SySetPeek(&pVm->aFreeObjId);
		(void)SySetPop(&pVm->aFreeObjId);
		return nId;
	}
	return pVm->nNextObjId++;
}
/*
 * A catch is resuming on pStack with its operands drained down to iDepth: every `new`
 * parked above that slot, and every one parked by an activation the throw
 * left (they were parked later, so they sit on top), was abandoned. php freed each of
 * those objects while unwinding, after the arguments it had already sent, so their
 * handles go back to the free list now -- after the drain released the arguments.
 */
PH7_PRIVATE void PH7_VmNewObjIdUnwind(ph7_vm *pVm,const ph7_value *pStack,sxi32 iDepth)
{
	while( SySetUsed(&pVm->aNewObjId) > 0 ){
		VmNewObjId *pTop = (VmNewObjId *)SySetPeek(&pVm->aNewObjId);
		if( pTop->pStack == pStack && (sxi32)pTop->nSlot <= iDepth ){
			break;
		}
		SySetPut(&pVm->aFreeObjId,(const void *)&pTop->nObjId);
		(void)SySetPop(&pVm->aNewObjId);
	}
}
static ph7_class_instance * NewClassInstance(ph7_vm *pVm,ph7_class *pClass,int bHandle)
{
	ph7_class_instance *pThis;
	/* Allocate a new instance */
	pThis = (ph7_class_instance *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(ph7_class_instance));
	if( pThis == 0 ){
		return 0;
	}
	/* Zero the structure */
	SyZero(pThis,sizeof(ph7_class_instance));
	/* Initialize fields */
	pThis->iRef = 1;
	pThis->pVm = pVm;
	pThis->pClass = pClass;
	if( bHandle ){
		pThis->nObjId = PH7_VmTakeObjHandle(pVm);
	}
	/* Size the property table to the class, not to the VM's default of sixteen
	 * buckets. An object holds the attributes its class declares -- the frame
	 * builder files one record per entry of pClass->hAttr and nothing else -- so
	 * the count is known here exactly, before a single property is installed.
	 * The census put the average object at 4.6 properties in a table built for
	 * forty-eight, which was 4.40 MB of mostly-zero bucket arrays.
	 *
	 * Asked for one bucket PER ENTRY, not for the fill factor's three. Dividing by
	 * SXHASH_FILL_FACTOR is what the table's own growth rule considers full, and it
	 * would have put the average object at 2.3 properties per bucket where the
	 * sixteen-bucket default had 0.29 -- trading memory this box can measure for
	 * property-lookup time it cannot. One bucket per entry keeps the walk at about
	 * one node, still costs a quarter of the default, and the two sizings differ by
	 * 0.52 MB of peak (136.16 MB against 136.68) -- which is the right 0.52 MB to
	 * leave on the table. SyHashInitSized rounds up to a power of two and floors it
	 * at 2, and a class that outgrows the estimate doubles exactly as before. */
	SyHashInitSized(&pThis->hAttr,&pVm->sAllocator,0,0,pClass->hAttr.nEntry);
	return pThis;
}
/*
 * Wrapper around the NewClassInstance() function defined above.
 * See the block comment above for more information.
 */
PH7_PRIVATE ph7_class_instance * PH7_NewClassInstance(ph7_vm *pVm,ph7_class *pClass)
{
	ph7_class_instance *pNew;
	sxi32 rc;
	/* php resolves the class's default property values BEFORE it allocates the
	 * object (object_init_ex), so whatever that runs -- an autoloader a constant
	 * expression reaches, and the objects IT makes -- holds its handles first. The
	 * handle a `new` parked for this object waits out the frame build. */
	sxu32 nTaken = pVm->nTakenObjId;
	pVm->nTakenObjId = 0;
	pNew = NewClassInstance(&(*pVm),&(*pClass),0);
	if( pNew == 0 ){
		return 0;
	}
	/* Associate a private VM frame with this class instance */
	rc = PH7_VmCreateClassInstanceFrame(&(*pVm),pNew);
	if( rc != SXRET_OK ){
		SyMemBackendPoolFree(&pVm->sAllocator,pNew);
		return 0;
	}
	pVm->nTakenObjId = nTaken;
	pNew->nObjId = PH7_VmTakeObjHandle(pVm);
	/* php stamps a Throwable's file/line at CREATION, not in its constructor, so a
	 * subclass that overrides __construct without calling parent::__construct still
	 * reports the right site. Every instantiation path lands here. */
	PH7_VmStampThrowableSite(&(*pVm),pNew);
	/* php's create_object handler, resolved through the ANCESTORS the way the
	 * teardown one is: a subclass of a native class whose slots are SEEDED at
	 * `new` (ZipArchive's six) must start with the same six. */
	{
		ph7_class *pOwner = pClass;
		while( pOwner && pOwner->xNew == 0 ){
			pOwner = pOwner->pBase;
		}
		if( pOwner && pOwner->xNew ){
			pOwner->xNew(&(*pVm),pNew);
		}
	}
	return pNew;
}
/*
 * php 8.4's lazy GHOSTS (ReflectionClass::newLazyGhost).
 *
 * A ghost is an ordinary instance made without its constructor, whose declared
 * slots all wait for an initializer: each carries VM_CLASS_ATTR_LAZY and is
 * presented as php presents an unset slot (a typed one is UNINIT, an untyped one
 * UNSEEN). Its record keeps the initializer and, per slot, the state and DEFAULT
 * the slot had -- initializing gives those back before the initializer runs
 * (php applies the defaults first), and a throwing initializer puts every slot
 * back the way it was, the object lazy again.
 */
typedef struct VmLazySlot VmLazySlot;
struct VmLazySlot {
	VmClassAttr *pSlot;  /* the slot (entries are stable: a lazy slot is never unset) */
	sxi32 iState;        /* its state before it was made lazy */
	ph7_value sVal;      /* its default */
	int bWaiting;        /* still lazy when the running initialization began */
};
typedef struct VmLazyRec VmLazyRec;
struct VmLazyRec {
	ph7_class_instance *pObj; /* the hash key's storage */
	ph7_value sInit;          /* the initializer */
	sxi32 iOptions;           /* ReflectionClass::SKIP_* */
	SySet aSlots;             /* VmLazySlot */
	ph7_value sInst;          /* an initialized PROXY's real instance (a value, so the
	                           * cycle collector can see and cut the edge) */
};
/* The real instance an initialized proxy's record holds, or 0. */
static ph7_class_instance * LazyRecInstance(VmLazyRec *pRec)
{
	return (pRec->sInst.iFlags & MEMOBJ_OBJ) ? (ph7_class_instance *)pRec->sInst.x.pOther : 0;
}
static VmLazyRec * LazyRecOf(ph7_vm *pVm,ph7_class_instance *pThis)
{
	SyHashEntry *pEntry;
	if( SyHashTotalEntry(&pVm->hLazy) == 0 ){
		return 0;
	}
	pEntry = SyHashGet(&pVm->hLazy,(const void *)&pThis,sizeof(void *));
	return pEntry ? (VmLazyRec *)pEntry->pUserData : 0;
}
static void LazyRecFree(ph7_vm *pVm,VmLazyRec *pRec)
{
	VmLazySlot *aSlot = (VmLazySlot *)SySetBasePtr(&pRec->aSlots);
	sxu32 n;
	for( n = 0 ; n < SySetUsed(&pRec->aSlots) ; ++n ){
		PH7_MemObjRelease(&aSlot[n].sVal);
	}
	SySetRelease(&pRec->aSlots);
	PH7_MemObjRelease(&pRec->sInit);
	PH7_MemObjRelease(&pRec->sInst);
	SyMemBackendFree(&pVm->sAllocator,pRec);
}
/* Drop the record: the object is initialized, or going away. */
PH7_PRIVATE void PH7_ClassInstanceLazyForget(ph7_vm *pVm,ph7_class_instance *pThis)
{
	void *pData = 0;
	pThis->iFlags &= ~(VM_INSTANCE_LAZY_GHOST|VM_INSTANCE_LAZY_PROXY);
	if( SyHashTotalEntry(&pVm->hLazy) == 0 ){
		return;
	}
	if( SyHashDeleteEntry(&pVm->hLazy,(const void *)&pThis,sizeof(void *),&pData) == SXRET_OK && pData ){
		LazyRecFree(pVm,(VmLazyRec *)pData);
	}
}
/* The state a lazy slot is shown in: php's unset slot. */
static void LazyMarkSlot(VmClassAttr *pSlot)
{
	pSlot->iState |= VM_CLASS_ATTR_LAZY;
	if( pSlot->pAttr->nType != 0 || (pSlot->pAttr->iFlags & PH7_CLASS_ATTR_UNION) ){
		pSlot->iState |= VM_CLASS_ATTR_UNINIT;
	}else{
		pSlot->iState |= VM_CLASS_ATTR_UNSEEN;
	}
}
/*
 * Whether resetAsLazy*() through pScope reaches pSlot. php empties the REFLECTED
 * class's property table only (zend_object_make_lazy walks reflection_ce's), so a
 * property a subclass declares keeps its value and never waits -- unless it
 * redeclares one the reflected class has, which is the same slot. And an
 * initialized readonly property is left as it is when the object's class or the
 * property is final. pScope 0 reaches every slot (a fresh lazy object).
 */
static int LazyResetReaches(ph7_class_instance *pThis,ph7_class *pScope,VmClassAttr *pSlot)
{
	ph7_class_attr *pAttr = pSlot->pAttr;
	if( pScope == 0 || pAttr == 0 ){
		return 1;
	}
	if( pAttr->pDeclClass && !PH7_VmInstanceOf(pScope,pAttr->pDeclClass) ){
		ph7_class_attr *pUp = PH7_ClassExtractAttribute(pScope,pAttr->sName.zString,pAttr->sName.nByte);
		if( pUp == 0 || pUp->iProtection == PH7_CLASS_PROT_PRIVATE
		 || pAttr->iProtection == PH7_CLASS_PROT_PRIVATE ){
			return 0;
		}
	}
	if( (pAttr->iFlags & PH7_CLASS_ATTR_READONLY) && (pSlot->iState & VM_CLASS_ATTR_UNINIT) == 0
	 && ((pThis->pClass->iFlags & PH7_CLASS_FINAL) || (pAttr->iFlags & PH7_CLASS_ATTR_FINAL)) ){
		return 0;
	}
	return 1;
}
PH7_PRIVATE sxi32 PH7_ClassInstanceMakeLazyGhost(ph7_vm *pVm,ph7_class_instance *pThis,ph7_value *pInit,sxi32 iOptions,
	ph7_class *pScope)
{
	VmLazyRec *pRec;
	SyHashEntry *pEntry;
	pRec = (VmLazyRec *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(VmLazyRec));
	if( pRec == 0 ){
		return SXERR_MEM;
	}
	SyZero(pRec,sizeof(VmLazyRec));
	pRec->pObj = pThis;
	pRec->iOptions = iOptions;
	PH7_MemObjInit(pVm,&pRec->sInit);
	PH7_MemObjInit(pVm,&pRec->sInst);
	PH7_MemObjStore(pInit,&pRec->sInit);
	SySetInit(&pRec->aSlots,&pVm->sAllocator,sizeof(VmLazySlot));
	SyHashResetLoopCursor(&pThis->hAttr);
	while( (pEntry = SyHashGetNextEntry(&pThis->hAttr)) != 0 ){
		VmClassAttr *pSlot = (VmClassAttr *)pEntry->pUserData;
		VmLazySlot sLz;
		ph7_value *pVal;
		if( PH7_ATTR_UNPRESENTED(pSlot) ){
			continue;   /* an engine slot, or the class's own: not the object's to wait */
		}
		if( !LazyResetReaches(pThis,pScope,pSlot) ){
			continue;   /* keeps its value, and nothing waits on it */
		}
		sLz.pSlot = pSlot;
		sLz.iState = pSlot->iState;
		sLz.bWaiting = 1;
		PH7_MemObjInit(pVm,&sLz.sVal);
		pVal = PH7_MemObjAt(&pVm->aMemObj,pSlot->nIdx);
		if( pVal ){
			PH7_MemObjStore(pVal,&sLz.sVal);
		}
		if( SySetPut(&pRec->aSlots,(const void *)&sLz) != SXRET_OK ){
			PH7_MemObjRelease(&sLz.sVal);
			continue;
		}
		LazyMarkSlot(pSlot);
	}
	if( SySetUsed(&pRec->aSlots) < 1 ){
		/* php: an object with no property to wait is initialized from the start
		 * (zend_object_make_lazy's lazy_properties_count of zero) */
		LazyRecFree(pVm,pRec);
		return SXRET_OK;
	}
	if( SyHashInsert(&pVm->hLazy,(const void *)&pRec->pObj,sizeof(void *),pRec) != SXRET_OK ){
		LazyRecFree(pVm,pRec);
		return SXERR_MEM;
	}
	pThis->iFlags |= VM_INSTANCE_LAZY_GHOST;
	return SXRET_OK;
}
/* A lazy PROXY waits exactly as a ghost does; its initializer is a factory. */
PH7_PRIVATE sxi32 PH7_ClassInstanceMakeLazyProxy(ph7_vm *pVm,ph7_class_instance *pThis,ph7_value *pInit,sxi32 iOptions,
	ph7_class *pScope)
{
	sxi32 rc = PH7_ClassInstanceMakeLazyGhost(pVm,pThis,pInit,iOptions,pScope);
	if( rc == SXRET_OK && (pThis->iFlags & VM_INSTANCE_LAZY_GHOST) ){
		pThis->iFlags |= VM_INSTANCE_LAZY_PROXY;
	}
	return rc;
}
/*
 * The object a property access on pThis really reaches: an initialized proxy's
 * real instance (followed down a chain of proxies), anything else itself.
 */
PH7_PRIVATE ph7_class_instance * PH7_ClassInstanceLazyTarget(ph7_vm *pVm,ph7_class_instance *pThis)
{
	int nGuard = 0;
	while( pThis && (pThis->iFlags & (VM_INSTANCE_LAZY_PROXY|VM_INSTANCE_LAZY_GHOST)) == VM_INSTANCE_LAZY_PROXY
	 && nGuard++ < 64 ){
		VmLazyRec *pRec = LazyRecOf(pVm,pThis);
		if( pRec == 0 || LazyRecInstance(pRec) == 0 ){
			break;
		}
		pThis = LazyRecInstance(pRec);
	}
	return pThis;
}
/*
 * clone of an initialized PROXY: php clones both -- a new proxy, waiting as the
 * first one does, and a clone of the real instance (its __clone runs there), which
 * the new proxy forwards to. The proxy itself is made first, as php makes it.
 */
PH7_PRIVATE ph7_class_instance * PH7_ClassInstanceLazyCloneProxy(ph7_vm *pVm,ph7_class_instance *pSrc)
{
	VmLazyRec *pRec = LazyRecOf(pVm,pSrc);
	ph7_class_instance *pNew,*pRealClone;
	ph7_value sNoInit;
	if( pRec == 0 || LazyRecInstance(pRec) == 0 ){
		return 0;
	}
	pNew = PH7_NewClassInstance(pVm,pSrc->pClass);
	if( pNew == 0 ){
		return 0;
	}
	PH7_MemObjInit(pVm,&sNoInit);
	if( PH7_ClassInstanceMakeLazyProxy(pVm,pNew,&sNoInit,pRec->iOptions,0) != SXRET_OK ){
		PH7_ClassInstanceUnref(pNew);
		return 0;
	}
	pRealClone = PH7_CloneClassInstance(LazyRecInstance(pRec));
	pRec = LazyRecOf(pVm,pNew);
	if( pRealClone == 0 || pRec == 0 ){
		if( pRealClone ){
			PH7_ClassInstanceUnref(pRealClone);
		}
		PH7_ClassInstanceUnref(pNew);
		return 0;
	}
	pRec->sInst.x.pOther = pRealClone;   /* the clone's one reference */
	MemObjSetType(&pRec->sInst,MEMOBJ_OBJ);
	pNew->iFlags &= ~VM_INSTANCE_LAZY_GHOST;
	return pNew;
}
/*
 * The values a lazy object's record holds -- its initializer, and an initialized
 * proxy's real instance -- for the cycle collector: a closure that captures the
 * object it initializes is a cycle through the record (php's zend_lazy_object_get_gc).
 * Fills apOut (two rows) and answers how many.
 */
PH7_PRIVATE int PH7_ClassInstanceLazyEdges(ph7_vm *pVm,ph7_class_instance *pThis,ph7_value **apOut)
{
	VmLazyRec *pRec;
	int n = 0;
	if( (pThis->iFlags & (VM_INSTANCE_LAZY_GHOST|VM_INSTANCE_LAZY_PROXY)) == 0 ){
		return 0;
	}
	pRec = LazyRecOf(pVm,pThis);
	if( pRec == 0 ){
		return 0;
	}
	apOut[n++] = &pRec->sInit;
	apOut[n++] = &pRec->sInst;
	return n;
}
/* Park the Error an initialization refused with, for the caller to raise. */
static void LazySetErr(ph7_vm *pVm,const char *zClass,const char *zFmt,...)
{
	va_list ap;
	SyBlob sMsg;
	sxu32 nLen;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	va_start(ap,zFmt);
	SyBlobFormatAp(&sMsg,zFmt,ap);
	va_end(ap);
	nLen = SyBlobLength(&sMsg);
	if( nLen >= sizeof(pVm->zLazyErr) ){
		nLen = sizeof(pVm->zLazyErr) - 1;
	}
	SyMemcpy(SyBlobData(&sMsg),pVm->zLazyErr,nLen);
	pVm->zLazyErr[nLen] = 0;
	SyBlobRelease(&sMsg);
	pVm->zLazyErrClass = zClass;
}
/*
 * Raise what PH7_ClassInstanceLazyInit refused with (SXERR_INVALID): through the
 * builtin's context when there is one, else from where the VM stands.
 */
PH7_PRIVATE sxi32 PH7_ClassInstanceLazyThrow(ph7_vm *pVm,ph7_context *pCtx)
{
	const char *zClass = pVm->zLazyErrClass ? pVm->zLazyErrClass : "TypeError";
	sxi32 rc;
	if( pCtx ){
		return PH7_VmThrowException(pCtx,zClass,"%s",pVm->zLazyErr);
	}
	rc = VmThrowFromVm(pVm,zClass,pVm->zLazyErr,(sxu32)SyStrlen(pVm->zLazyErr));
	return rc == SXERR_ABORT ? PH7_ABORT : PH7_EXCEPTION;
}
/* Give one lazy slot its pre-lazy state and default back. */
static void LazyRestoreSlot(ph7_vm *pVm,VmLazySlot *pLz)
{
	ph7_value *pVal = PH7_MemObjAt(&pVm->aMemObj,pLz->pSlot->nIdx);
	if( pVal ){
		PH7_MemObjStore(&pLz->sVal,pVal);
	}
	pLz->pSlot->iState = pLz->iState;
}
/* php's zend_lazy_object_compatible: the same class, or a parent the proxy's class
 * adds no property to and keeps the destructor and __clone of. */
static int LazyProxyCompatible(ph7_class *pReal,ph7_class *pProxy)
{
	if( pReal == pProxy ){
		return 1;
	}
	if( !PH7_VmInstanceOf(pProxy,pReal) ){
		return 0;
	}
	if( SyHashTotalEntry(&pProxy->hAttr) != SyHashTotalEntry(&pReal->hAttr) ){
		return 0;
	}
	return PH7_ClassExtractMethod(pProxy,"__destruct",sizeof("__destruct")-1)
	        == PH7_ClassExtractMethod(pReal,"__destruct",sizeof("__destruct")-1)
	    && PH7_ClassExtractMethod(pProxy,"__clone",sizeof("__clone")-1)
	        == PH7_ClassExtractMethod(pReal,"__clone",sizeof("__clone")-1);
}
/*
 * Initialize a PROXY: the factory is called with it and answers the real instance,
 * which the proxy holds from then on. The proxy's own slots stay waiting for good --
 * every access to one is forwarded (PH7_ClassInstanceLazyTarget). A factory that
 * throws, or answers something unusable, leaves the proxy lazy as it was.
 */
static sxi32 LazyInitProxy(ph7_vm *pVm,ph7_class_instance *pThis,VmLazyRec *pRec)
{
	ph7_value sThis,sRet,sInit,*apArg[1];
	ph7_class_instance *pReal;
	char zGiven[96];
	sxi32 rc;
	pThis->iFlags &= ~VM_INSTANCE_LAZY_GHOST;   /* no re-entrant initialization */
	PH7_MemObjInit(pVm,&sThis);
	sThis.x.pOther = pThis;
	MemObjSetType(&sThis,MEMOBJ_OBJ);
	pThis->iRef++;
	PH7_MemObjInit(pVm,&sRet);
	PH7_MemObjInit(pVm,&sInit);
	PH7_MemObjStore(&pRec->sInit,&sInit);   /* the record may go while it runs */
	apArg[0] = &sThis;
	{
		VmNativeCall *pNat = pVm->pNativeCall;
		while( pNat && pNat->bElided ){
			pNat = pNat->pPrev;
		}
		if( pNat && pNat->pFrame == (void *)pVm->pFrame && pNat->nIncDepth == SySetUsed(&pVm->aIncFrame) ){
			rc = PH7_VmCallUserFunction(pVm,&sInit,1,apArg,&sRet);
		}else{
			rc = PH7_VmCallUserFunctionWithMap(pVm,&sInit,1,apArg,&sRet,0);
		}
	}
	PH7_MemObjRelease(&sInit);
	pRec = LazyRecOf(pVm,pThis);
	if( rc == PH7_EXCEPTION || rc == PH7_ABORT || pRec == 0 ){
		if( pRec ){
			pThis->iFlags |= VM_INSTANCE_LAZY_GHOST;
		}
		PH7_MemObjRelease(&sRet);
		PH7_MemObjRelease(&sThis);
		return rc == PH7_ABORT ? PH7_ABORT : PH7_EXCEPTION;
	}
	pReal = (sRet.iFlags & MEMOBJ_OBJ) ? (ph7_class_instance *)sRet.x.pOther : 0;
	rc = SXERR_INVALID;
	if( pReal == 0 ){
		LazySetErr(pVm,"TypeError","Lazy proxy factory must return an instance of a class compatible with %z, %s returned",
			&pThis->pClass->sDisp,VmValueGivenName(&sRet,zGiven,sizeof(zGiven)));
	}else if( !LazyProxyCompatible(pReal->pClass,pThis->pClass) ){
		LazySetErr(pVm,"TypeError","The real instance class %z is not compatible with the proxy class %z. "
			"The proxy must be a instance of the same class as the real instance, or a sub-class with no "
			"additional properties, and no overrides of the __destructor or __clone methods.",
			&pReal->pClass->sDisp,&pThis->pClass->sDisp);
	}else if( pReal == pThis || (pReal->iFlags & (VM_INSTANCE_LAZY_GHOST|VM_INSTANCE_LAZY_PROXY)) ){
		LazySetErr(pVm,"Error","Lazy proxy factory must return a non-lazy object");
	}else{
		rc = SXRET_OK;
	}
	if( rc != SXRET_OK ){
		pThis->iFlags |= VM_INSTANCE_LAZY_GHOST;
		PH7_MemObjRelease(&sRet);
		PH7_MemObjRelease(&sThis);
		return rc;
	}
	PH7_MemObjStore(&sRet,&pRec->sInst);   /* the record's own reference */
	PH7_MemObjRelease(&pRec->sInit);
	{
		/* php unsets every slot of the proxy now (a write the factory made to it
		 * included): from here on each one forwards */
		VmLazySlot *aSlot = (VmLazySlot *)SySetBasePtr(&pRec->aSlots);
		sxu32 n;
		for( n = 0 ; n < SySetUsed(&pRec->aSlots) ; ++n ){
			if( (aSlot[n].pSlot->iState & VM_CLASS_ATTR_LAZY) == 0 ){
				ph7_value *pVal = PH7_MemObjAt(&pVm->aMemObj,aSlot[n].pSlot->nIdx);
				if( pVal ){
					PH7_MemObjRelease(pVal);
				}
				aSlot[n].pSlot->iState = aSlot[n].iState;
				LazyMarkSlot(aSlot[n].pSlot);
			}
		}
	}
	PH7_MemObjRelease(&sRet);
	PH7_MemObjRelease(&sThis);
	return SXRET_OK;
}
/*
 * Stop an initialized PROXY being one (resetAsLazy*() on it): its slots, waiting for
 * good since the factory ran, get their pre-lazy state and default back, and the
 * record goes -- the real instance with it.
 */
PH7_PRIVATE void PH7_ClassInstanceLazyDrop(ph7_vm *pVm,ph7_class_instance *pThis)
{
	VmLazyRec *pRec = LazyRecOf(pVm,pThis);
	ph7_value sInst;
	PH7_MemObjInit(pVm,&sInst);
	if( pRec ){
		/* php's order: the object stops being lazy and lets the instance go FIRST
		 * -- a destructor that looks at the proxy then finds its slots still
		 * empty -- and only then are the slots put back */
		PH7_MemObjStore(&pRec->sInst,&sInst);
		PH7_MemObjRelease(&pRec->sInst);
		pThis->iFlags &= ~(VM_INSTANCE_LAZY_GHOST|VM_INSTANCE_LAZY_PROXY);
		PH7_MemObjRelease(&sInst);
		pRec = LazyRecOf(pVm,pThis);
	}
	if( pRec ){
		VmLazySlot *aSlot = (VmLazySlot *)SySetBasePtr(&pRec->aSlots);
		sxu32 n;
		for( n = 0 ; n < SySetUsed(&pRec->aSlots) ; ++n ){
			if( aSlot[n].pSlot->iState & VM_CLASS_ATTR_LAZY ){
				LazyRestoreSlot(pVm,&aSlot[n]);
			}
		}
	}
	PH7_ClassInstanceLazyForget(pVm,pThis);
}
/*
 * php snapshots the WHOLE object before a ghost's initializer runs and puts all of
 * it back when the initializer fails (zend_lazy_object_revert_init): the slots
 * that were not waiting too -- one set through setRawValueWithoutLazyInitialization()
 * keeps that value, not what the initializer wrote -- and a dynamic property the
 * initializer added goes.
 */
typedef struct VmLazySnap VmLazySnap;
struct VmLazySnap {
	VmClassAttr *pSlot;
	ph7_value sVal;
	sxi32 iState;
};
static void LazySnapTake(ph7_vm *pVm,ph7_class_instance *pThis,SySet *pSnap)
{
	SyHashEntry *pEntry;
	SySetInit(pSnap,&pVm->sAllocator,sizeof(VmLazySnap));
	SyHashResetLoopCursor(&pThis->hAttr);
	while( (pEntry = SyHashGetNextEntry(&pThis->hAttr)) != 0 ){
		VmClassAttr *pSlot = (VmClassAttr *)pEntry->pUserData;
		VmLazySnap sSnap;
		ph7_value *pVal;
		if( pSlot == 0 || PH7_VmAttrInst(pSlot) != pThis ){
			continue;   /* a class-level member: not the object's */
		}
		sSnap.pSlot = pSlot;
		sSnap.iState = pSlot->iState;
		PH7_MemObjInit(pVm,&sSnap.sVal);
		pVal = PH7_MemObjAt(&pVm->aMemObj,pSlot->nIdx);
		if( pVal ){
			PH7_MemObjStore(pVal,&sSnap.sVal);
		}
		if( SySetPut(pSnap,(const void *)&sSnap) != SXRET_OK ){
			PH7_MemObjRelease(&sSnap.sVal);
		}
	}
}
static void LazySnapRestore(ph7_vm *pVm,ph7_class_instance *pThis,SySet *pSnap)
{
	VmLazySnap *aSnap = (VmLazySnap *)SySetBasePtr(pSnap);
	SyHashEntry *pEntry;
	SySet aDrop;
	sxu32 n,i;
	SySetInit(&aDrop,&pVm->sAllocator,sizeof(SyHashEntry *));
	SyHashResetLoopCursor(&pThis->hAttr);
	while( (pEntry = SyHashGetNextEntry(&pThis->hAttr)) != 0 ){
		VmClassAttr *pSlot = (VmClassAttr *)pEntry->pUserData;
		int bKnown = 0;
		if( pSlot == 0 || PH7_VmAttrInst(pSlot) != pThis ){
			continue;
		}
		for( i = 0 ; i < SySetUsed(pSnap) ; ++i ){
			if( aSnap[i].pSlot == pSlot ){
				bKnown = 1;
				break;
			}
		}
		if( !bKnown && pSlot->pAttr && (pSlot->pAttr->iFlags & PH7_CLASS_ATTR_DYNAMIC) ){
			SySetPut(&aDrop,(const void *)&pEntry);
		}
	}
	for( n = 0 ; n < SySetUsed(&aDrop) ; ++n ){
		SyHashEntry *pDrop = ((SyHashEntry **)SySetBasePtr(&aDrop))[n];
		PH7_VmReleaseInstanceAttr(pVm,(VmClassAttr *)pDrop->pUserData);
		PH7_ClassInstanceDeleteAttrEntry(pThis,pDrop);
	}
	SySetRelease(&aDrop);
	for( i = 0 ; i < SySetUsed(pSnap) ; ++i ){
		ph7_value *pVal;
		if( aSnap[i].pSlot->iState & VM_CLASS_ATTR_LAZY ){
			continue;   /* (none is, yet: the waiting slots are put back by the caller) */
		}
		pVal = PH7_MemObjAt(&pVm->aMemObj,aSnap[i].pSlot->nIdx);
		if( pVal ){
			PH7_MemObjStore(&aSnap[i].sVal,pVal);
		}
		aSnap[i].pSlot->iState = aSnap[i].iState;
	}
}
static void LazySnapRelease(SySet *pSnap)
{
	VmLazySnap *aSnap = (VmLazySnap *)SySetBasePtr(pSnap);
	sxu32 i;
	for( i = 0 ; i < SySetUsed(pSnap) ; ++i ){
		PH7_MemObjRelease(&aSnap[i].sVal);
	}
	SySetRelease(pSnap);
}
/*
 * Initialize a ghost: every slot still waiting gets its default back, the object
 * stops being lazy, and -- unless markLazyObjectAsInitialized() asked -- the
 * initializer runs with it. php's revert on a throw: every slot that was lazy
 * goes back to its default and to waiting, whatever the initializer wrote.
 */
PH7_PRIVATE sxi32 PH7_ClassInstanceLazyInit(ph7_vm *pVm,ph7_class_instance *pThis,int bCallInit)
{
	VmLazyRec *pRec;
	VmLazySlot *aSlot;
	ph7_value sThis,sRet,*apArg[1];
	SySet aSnap;
	sxu32 n;
	sxi32 rc;
	if( (pThis->iFlags & VM_INSTANCE_LAZY_GHOST) == 0 ){
		return SXRET_OK;
	}
	pRec = LazyRecOf(pVm,pThis);
	if( pRec == 0 ){
		pThis->iFlags &= ~(VM_INSTANCE_LAZY_GHOST|VM_INSTANCE_LAZY_PROXY);
		return SXRET_OK;
	}
	if( bCallInit && (pThis->iFlags & VM_INSTANCE_LAZY_PROXY) ){
		return LazyInitProxy(pVm,pThis,pRec);
	}
	aSlot = (VmLazySlot *)SySetBasePtr(&pRec->aSlots);
	for( n = 0 ; n < SySetUsed(&pRec->aSlots) ; ++n ){
		/* a slot skipped earlier is not this initialization's to revert */
		aSlot[n].bWaiting = (aSlot[n].pSlot->iState & VM_CLASS_ATTR_LAZY) != 0;
		if( aSlot[n].bWaiting ){
			LazyRestoreSlot(pVm,&aSlot[n]);
		}
	}
	pThis->iFlags &= ~VM_INSTANCE_LAZY_GHOST;
	if( !bCallInit ){
		PH7_ClassInstanceLazyForget(pVm,pThis);
		return SXRET_OK;
	}
	LazySnapTake(pVm,pThis,&aSnap);
	PH7_MemObjInit(pVm,&sThis);
	sThis.x.pOther = pThis;
	MemObjSetType(&sThis,MEMOBJ_OBJ);
	pThis->iRef++;
	PH7_MemObjInit(pVm,&sRet);
	apArg[0] = &sThis;
	{
		/* A builtin that reached for the object (json_encode(), initializeLazyObject())
		 * calls the initializer back as any internal function does: php's trace puts
		 * the closure in an `[internal function]` frame under it. An access the VM
		 * itself made -- a property, a foreach, a clone -- has no internal frame
		 * between: the initializer is called from that line, in its file's mode. */
		VmNativeCall *pNat = pVm->pNativeCall;
		while( pNat && pNat->bElided ){
			pNat = pNat->pPrev;
		}
		if( pNat && pNat->pFrame == (void *)pVm->pFrame && pNat->nIncDepth == SySetUsed(&pVm->aIncFrame) ){
			rc = PH7_VmCallUserFunction(pVm,&pRec->sInit,1,apArg,&sRet);
		}else{
			rc = PH7_VmCallUserFunctionWithMap(pVm,&pRec->sInit,1,apArg,&sRet,0);
		}
	}
	if( rc != PH7_EXCEPTION && rc != PH7_ABORT && !ph7_value_is_null(&sRet) ){
		LazySetErr(pVm,"TypeError","Lazy object initializer must return NULL or no value");
		/* php: a ghost's initializer answers nothing. The object goes back to
		 * waiting, and the CALLER raises `Lazy object initializer must return
		 * NULL or no value` -- it is the one that knows how to throw from where
		 * it stands. */
		rc = SXERR_INVALID;
	}
	PH7_MemObjRelease(&sRet);
	if( rc == PH7_EXCEPTION || rc == PH7_ABORT || rc == SXERR_INVALID ){
		/* the record is still the one this object had: nothing ran that could drop it */
		pRec = LazyRecOf(pVm,pThis);
		if( pRec ){
			/* everything else the initializer touched goes back too: the slots
			 * that were not waiting, and the dynamic properties it added */
			LazySnapRestore(pVm,pThis,&aSnap);
			aSlot = (VmLazySlot *)SySetBasePtr(&pRec->aSlots);
			for( n = 0 ; n < SySetUsed(&pRec->aSlots) ; ++n ){
				if( aSlot[n].bWaiting ){
					LazyRestoreSlot(pVm,&aSlot[n]);
					LazyMarkSlot(aSlot[n].pSlot);
				}
			}
			pThis->iFlags |= VM_INSTANCE_LAZY_GHOST;
		}
		LazySnapRelease(&aSnap);
		PH7_MemObjRelease(&sThis);
		return rc;
	}
	LazySnapRelease(&aSnap);
	PH7_ClassInstanceLazyForget(pVm,pThis);
	PH7_MemObjRelease(&sThis);
	return SXRET_OK;
}
/*
 * ReflectionProperty::skipLazyInitialization() (bKeepValue 0: the default goes
 * back) and setRawValueWithoutLazyInitialization() (bKeepValue 1: the caller is
 * about to write it): the slot stops waiting. When none is left waiting the
 * object is initialized -- without its initializer, as php does.
 */
PH7_PRIVATE void PH7_ClassInstanceLazySkip(ph7_vm *pVm,ph7_class_instance *pThis,VmClassAttr *pSlot,int bKeepValue)
{
	VmLazyRec *pRec = LazyRecOf(pVm,pThis);
	VmLazySlot *aSlot;
	sxu32 n;
	int bLeft = 0;
	if( pRec == 0 || (pSlot->iState & VM_CLASS_ATTR_LAZY) == 0 ){
		return;
	}
	aSlot = (VmLazySlot *)SySetBasePtr(&pRec->aSlots);
	for( n = 0 ; n < SySetUsed(&pRec->aSlots) ; ++n ){
		if( aSlot[n].pSlot == pSlot ){
			if( bKeepValue ){
				pSlot->iState = aSlot[n].iState;
			}else{
				LazyRestoreSlot(pVm,&aSlot[n]);
			}
		}else if( aSlot[n].pSlot->iState & VM_CLASS_ATTR_LAZY ){
			bLeft = 1;
		}
	}
	if( !bLeft && bKeepValue != 2 ){
		PH7_ClassInstanceLazyForget(pVm,pThis);
	}
}
/*
 * The end of a raw write that PH7_ClassInstanceLazySkip(..., 2) opened: a write
 * that threw left the slot as unset as it was, so it waits again (php marks it
 * lazy once more); otherwise the object is realized when nothing else waits.
 */
PH7_PRIVATE void PH7_ClassInstanceLazySkipDone(ph7_vm *pVm,ph7_class_instance *pThis,VmClassAttr *pSlot,int bFailed)
{
	VmLazyRec *pRec = LazyRecOf(pVm,pThis);
	VmLazySlot *aSlot;
	sxu32 n;
	if( pRec == 0 || (pThis->iFlags & VM_INSTANCE_LAZY_GHOST) == 0 ){
		return;
	}
	aSlot = (VmLazySlot *)SySetBasePtr(&pRec->aSlots);
	for( n = 0 ; n < SySetUsed(&pRec->aSlots) ; ++n ){
		if( aSlot[n].pSlot == pSlot && bFailed ){
			LazyMarkSlot(pSlot);
		}
		if( aSlot[n].pSlot->iState & VM_CLASS_ATTR_LAZY ){
			return;
		}
	}
	PH7_ClassInstanceLazyForget(pVm,pThis);
}
/*
 * The doors that touch a ghost without naming a property -- foreach, clone,
 * serialize, get_object_vars(), json_encode(), var_export(), `==` -- initialize
 * it first, as php's do. The initializer's own throw comes back as it is; a value
 * it returned is php's TypeError, raised through pCtx when there is one.
 */
PH7_PRIVATE sxi32 PH7_ClassInstanceLazyTouch(ph7_vm *pVm,ph7_context *pCtx,ph7_class_instance *pThis)
{
	sxi32 rc;
	if( pThis == 0 || (pThis->iFlags & VM_INSTANCE_LAZY_GHOST) == 0 ){
		return SXRET_OK;
	}
	pThis->iRef++;   /* the initializer may drop every other holder */
	rc = PH7_ClassInstanceLazyInit(pVm,pThis,1);
	PH7_ClassInstanceUnref(pThis);
	if( rc == SXERR_INVALID ){
		return PH7_ClassInstanceLazyThrow(pVm,pCtx);
	}
	return rc;
}
/*
 * resetAsLazyGhost()'s first half: the object goes back to what `new` without a
 * constructor makes -- every declared slot its class default (a typed one with
 * none uninitialized again), every dynamic property gone. The defaults are read
 * off a throwaway instance of the same class, which is the one place they are
 * evaluated; it is marked destructed so letting it go runs no user code.
 */
PH7_PRIVATE sxi32 PH7_ClassInstanceResetToDefaults(ph7_vm *pVm,ph7_class_instance *pThis,ph7_class *pScope)
{
	ph7_class_instance *pFresh = PH7_NewClassInstance(pVm,pThis->pClass);
	SyHashEntry *pEntry;
	SySet aDrop;
	sxu32 n;
	if( pFresh == 0 ){
		return SXERR_MEM;
	}
	pFresh->iFlags |= CLASS_INSTANCE_DTOR_CALLED;
	SySetInit(&aDrop,&pVm->sAllocator,sizeof(SyHashEntry *));
	SyHashResetLoopCursor(&pThis->hAttr);
	while( (pEntry = SyHashGetNextEntry(&pThis->hAttr)) != 0 ){
		VmClassAttr *pSlot = (VmClassAttr *)pEntry->pUserData;
		SyHashEntry *pDef;
		if( PH7_ATTR_UNPRESENTED(pSlot) ){
			continue;
		}
		pDef = SyHashGet(&pFresh->hAttr,pEntry->pKey,pEntry->nKeyLen);
		if( pDef == 0 ){
			SySetPut(&aDrop,(const void *)&pEntry);   /* a dynamic property */
		}else if( !LazyResetReaches(pThis,pScope,pSlot) ){
			/* out of the reflected class's reach: kept as it is */
		}else{
			VmClassAttr *pDefSlot = (VmClassAttr *)pDef->pUserData;
			ph7_value *pTo = PH7_MemObjAt(&pVm->aMemObj,pSlot->nIdx);
			ph7_value *pFrom = PH7_MemObjAt(&pVm->aMemObj,pDefSlot->nIdx);
			if( pFrom && (pSlot->iState & (VM_CLASS_ATTR_REFBOUND|VM_CLASS_ATTR_REFSRCPIN)) ){
				/* php unsets the property: a reference to it keeps its value, and
				 * neither the property's type nor its default reaches it */
				PH7_VmUnbindAttrRef(pVm,pSlot,pFrom);
			}else if( pTo && pFrom ){
				PH7_MemObjStore(pFrom,pTo);
			}
			pSlot->iState = pDefSlot->iState;
		}
	}
	for( n = 0 ; n < SySetUsed(&aDrop) ; ++n ){
		SyHashEntry *pDrop = ((SyHashEntry **)SySetBasePtr(&aDrop))[n];
		PH7_VmReleaseInstanceAttr(pVm,(VmClassAttr *)pDrop->pUserData);
		PH7_ClassInstanceDeleteAttrEntry(pThis,pDrop);
	}
	SySetRelease(&aDrop);
	PH7_ClassInstanceUnref(pFresh);
	return SXRET_OK;
}
/*
 * TRUE while pThis's initializer (a ghost's) or factory (a proxy's) runs: the
 * waiting mark is down, the record is still there, and a proxy holds no real
 * instance yet.
 */
PH7_PRIVATE int PH7_ClassInstanceLazyIniting(ph7_vm *pVm,ph7_class_instance *pThis)
{
	VmLazyRec *pRec;
	if( pThis->iFlags & VM_INSTANCE_LAZY_GHOST ){
		return 0;
	}
	pRec = LazyRecOf(pVm,pThis);
	if( pRec == 0 ){
		return 0;
	}
	return (pThis->iFlags & VM_INSTANCE_LAZY_PROXY) == 0 || (pRec->sInst.iFlags & MEMOBJ_OBJ) == 0;
}
PH7_PRIVATE ph7_value * PH7_ClassInstanceLazyInitializer(ph7_vm *pVm,ph7_class_instance *pThis)
{
	VmLazyRec *pRec = (pThis->iFlags & VM_INSTANCE_LAZY_GHOST) ? LazyRecOf(pVm,pThis) : 0;
	return pRec ? &pRec->sInit : 0;
}
PH7_PRIVATE sxi32 PH7_ClassInstanceLazyOptions(ph7_vm *pVm,ph7_class_instance *pThis)
{
	VmLazyRec *pRec = (pThis->iFlags & VM_INSTANCE_LAZY_GHOST) ? LazyRecOf(pVm,pThis) : 0;
	return pRec ? pRec->iOptions : 0;
}
/*
 * Open a private walk of this object's property table.
 *
 * Every consumer that hands PHP code the control flow between two attributes --
 * `foreach ($o as $k => $v)`, `array_walk($o, $fn)` -- must own its position
 * rather than share the SyHash's embedded cursor: php iterates each walk
 * independently (nested loops over one object do not rewind each other), and the
 * body it runs in between can add or remove a property. The instance keeps the
 * list of open walks so those two mutations can fix the cursors up; the walker
 * MUST close it on every exit path, or the next mutation walks a recycled slot.
 */
PH7_PRIVATE void PH7_ClassInstanceIterOpen(ph7_class_instance *pThis,PH7_AttrIter *pIter)
{
	pIter->pCursor = SyHashFirstEntry(&pThis->hAttr);
	pIter->pNextIter = pThis->pActiveIters;
	pThis->pActiveIters = pIter;
}
/*
 * The next attribute entry, or 0 when the walk is exhausted. The cursor is
 * advanced BEFORE the entry is handed out, exactly like SyHashGetNextEntry:
 * php's own iteration standing on an entry is free to unset() it.
 */
PH7_PRIVATE SyHashEntry * PH7_ClassInstanceIterNext(PH7_AttrIter *pIter)
{
	SyHashEntry *pEntry = pIter->pCursor;
	if( pEntry ){
		pIter->pCursor = SyHashEntryNext(pEntry);
	}
	return pEntry;
}
PH7_PRIVATE void PH7_ClassInstanceIterClose(ph7_class_instance *pThis,PH7_AttrIter *pIter)
{
	PH7_AttrIter **ppLink = &pThis->pActiveIters;
	while( *ppLink ){
		if( *ppLink == pIter ){
			*ppLink = pIter->pNextIter;
			pIter->pNextIter = 0;
			pIter->pCursor = 0;
			return;
		}
		ppLink = &(*ppLink)->pNextIter;
	}
}
/*
 * Remove one attribute entry from the instance, advancing any open walk parked
 * on it first. The ONLY door for an `unset($o->p)`-shaped removal: the entry is
 * freed here, so a walker still holding it would read a recycled pool slot on
 * its next step (php visits the properties AFTER the deleted one, and so does
 * this).
 */
PH7_PRIVATE void PH7_ClassInstanceDeleteAttrEntry(ph7_class_instance *pThis,SyHashEntry *pEntry)
{
	PH7_AttrIter *pIter;
	for( pIter = pThis->pActiveIters ; pIter ; pIter = pIter->pNextIter ){
		if( pIter->pCursor == pEntry ){
			pIter->pCursor = SyHashEntryNext(pEntry);
		}
	}
	SyHashDeleteEntry2(pEntry);
}
/*
 * The mirror: an attribute APPENDED to the table (a dynamic property created by
 * the loop body, a declared one re-created after unset()) re-arms any walk that
 * has run off the end -- php walks the LIVE table, so `foreach ($o as ...)` over
 * a stdClass whose body keeps adding properties keeps visiting them. A walker
 * with a NULL cursor is always mid-walk: it unregisters as soon as it stops.
 */
PH7_PRIVATE void PH7_ClassInstanceAttrAppended(ph7_class_instance *pThis,SyHashEntry *pEntry)
{
	PH7_AttrIter *pIter;
	if( pEntry == 0 ){
		return;
	}
	for( pIter = pThis->pActiveIters ; pIter ; pIter = pIter->pNextIter ){
		if( pIter->pCursor == 0 ){
			pIter->pCursor = pEntry;
		}
	}
}
/*
 * Spell ONE attribute the way php names it wherever an object's property table is
 * handed out as keys: a private property is "\0DeclaringClass\0name", a protected
 * one "\0*\0name", a public one its bare name. The NULs are real bytes (these
 * appends are length-based), which is what keeps two same-named members from
 * different visibility levels distinct. `pKey` must already be a STRING value; its
 * buffer is reset first, so one carrier serves a whole walk.
 */
PH7_PRIVATE void PH7_ClassInstanceAttrKey(ph7_class_instance *pThis,VmClassAttr *pAttr,ph7_value *pKey)
{
	SyString *pAttrName = &pAttr->pAttr->sName;
	SyBlobReset(&pKey->sBlob);
	if( pAttr->pAttr->iProtection == PH7_CLASS_PROT_PRIVATE ){
		/* php mangles a private key with the class that OWNS the property, and a
		 * trait's members are owned by the class that composed them -- so the key,
		 * and every wire format built on it (serialize, the (array) cast), names
		 * the class and never the trait. */
		ph7_class *pDecl = PH7_VmMemberOwnerClass(pAttr->pAttr->pDeclClass,pThis->pClass);
		PH7_MemObjStringAppend(pKey,"\0",1);
		PH7_MemObjStringAppend(pKey,SyStringData(&pDecl->sName),SyStringLength(&pDecl->sName));
		PH7_MemObjStringAppend(pKey,"\0",1);
	}else if( pAttr->pAttr->iProtection == PH7_CLASS_PROT_PROTECTED ){
		PH7_MemObjStringAppend(pKey,"\0*\0",3);
	}
	PH7_MemObjStringAppend(pKey,pAttrName->zString,pAttrName->nByte);
}
/*
 * Is this slot part of the RAW property table php hands a walker -- the (array)
 * cast's slot walk, get_mangled_object_vars(), array_walk() over an object? A
 * class-level member is not the object's, a typed property never written is not
 * there yet, and a php 8.4 VIRTUAL hooked property has no backing store at all.
 */
PH7_PRIVATE int PH7_ClassInstanceAttrPresented(VmClassAttr *pAttr)
{
	return !PH7_ATTR_UNPRESENTED(pAttr)
		&& !PH7_ClassAttrUninitialized(pAttr)
		&& (pAttr->pAttr->iFlags & PH7_CLASS_ATTR_HOOK_VIRTUAL) == 0;
}
/*
 * Extract the value of a class instance [i.e: Object in the PHP jargon] attribute.
 * This function never fail.
 */
static ph7_value * ExtractClassAttrValue(ph7_vm *pVm,VmClassAttr *pAttr)
{
	/* Extract the value */
	ph7_value *pValue;
	pValue = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pAttr->nIdx);
	return pValue;
}
/*
 * Perform a clone operation on a class instance [i.e: Object in the PHP jargon].
 * The following function is called when an object is cloned at run-time
 * typically when the PH7_OP_CLONE instruction is executed.
 * Notes on object cloning.
 *
 * According to PHP language reference manual.
 * Creating a copy of an object with fully replicated properties is not always the wanted behavior.
 * A good example of the need for copy constructors. Another example is if your object holds a reference
 * to another object which it uses and when you replicate the parent object you want to create
 * a new instance of this other object so that the replica has its own separate copy.
 * An object copy is created by using the clone keyword (which calls the object's __clone() method if possible).
 * An object's __clone() method cannot be called directly.
 * $copy_of_object = clone $object;
 * When an object is cloned, PHP 5 will perform a shallow copy of all of the object's properties.
 * Any properties that are references to other variables, will remain references.
 * Once the cloning is complete, if a __clone() method is defined, then the newly created object's __clone() method
 * will be called, to allow any necessary properties that need to be changed.
 * Example #1 Cloning an object
 * <?php
 * class SubObject
 * {
 *   static $instances = 0;
 *   public $instance;
 *
 *   public function __construct() {
 *       $this->instance = ++self::$instances;
 *   }
 *
 *   public function __clone() {
 *       $this->instance = ++self::$instances;
 *   }
 * }
 *
 * class MyCloneable
 * {
 *   public $object1;
 *   public $object2;
 *
 *   function __clone()
 *   {
 *       // Force a copy of this->object, otherwise
 *       // it will point to same object.
 *       $this->object1 = clone $this->object1;
 *   }
 * }
 * $obj = new MyCloneable();
 * $obj->object1 = new SubObject();
 * $obj->object2 = new SubObject();
 * $obj2 = clone $obj;
 * print("Original Object:\n");
 * print_r($obj);
 * print("Cloned Object:\n");
 * print_r($obj2);
 * ?>
 * The above example will output:
 * Original Object:
 * MyCloneable Object
 * (
 *   [object1] => SubObject Object
 *       (
 *           [instance] => 1
 *       )
 *
 *   [object2] => SubObject Object
 *       (
 *           [instance] => 2
 *       )
 *
 * )
 * Cloned Object:
 * MyCloneable Object
 * (
 *   [object1] => SubObject Object
 *       (
 *           [instance] => 3
 *       )
 *
 *   [object2] => SubObject Object
 *       (
 *           [instance] => 2
 *       )
 * )
 */
/*
 * Is `clone` refused for this class? php's uncloneable internal classes refuse
 * for their USER SUBCLASSES too -- `class M extends IteratorIterator {}` makes
 * `clone $m` the same catchable Error, named after M -- because the refusal is
 * the inherited clone_obj handler, not the class's own row. So the flag is
 * consulted up the base chain, not on the instance's class alone. (A subclass
 * declaring its own __clone() changes nothing there either: php never reaches
 * it, and neither does this engine -- the refusal answers first.)
 */
PH7_PRIVATE int PH7_ClassIsUncloneable(ph7_class *pClass)
{
	ph7_class *pC;
	for( pC = pClass ; pC ; pC = pC->pBase ){
		if( pC->iFlags & PH7_CLASS_NOCLONE ){
			return 1;
		}
	}
	return 0;
}
/*
 * Does this INSTANCE refuse `clone`? The nearest ancestor's xCloneRefuse hook
 * answers (php's clone_obj handler is inherited); 0 when the copy may go ahead.
 */
PH7_PRIVATE const char * PH7_ClassCloneRefusal(ph7_class_instance *pSrc,const char **pzExc)
{
	ph7_class *pC;
	for( pC = pSrc->pClass ; pC ; pC = pC->pBase ){
		if( pC->xCloneRefuse ){
			return pC->xCloneRefuse(pSrc,pzExc);
		}
	}
	return 0;
}
PH7_PRIVATE ph7_class_instance * PH7_CloneClassInstance(ph7_class_instance *pSrc)
{
	ph7_class_instance *pClone;
	ph7_class_method *pMethod;
	SyHashEntry *pEntry2;
	SyHashEntry *pEntry;
	ph7_vm *pVm;
	sxi32 rc;
	/* Allocate a new instance */
	pVm = pSrc->pVm;
	pClone = NewClassInstance(pVm,pSrc->pClass,1);
	if( pClone == 0 ){
		return 0;
	}
	/* Associate a private VM frame with this class instance */
	rc = PH7_VmCreateClassInstanceFrame(pVm,pClone);
	if( rc != SXRET_OK ){
		SyMemBackendPoolFree(&pVm->sAllocator,pClone);
		return 0;
	}
	/* A clone of an object whose LAZY native properties are installed has them
	 * too: php clones the C struct the table is written from, so the copy shows
	 * what the original shows. The frame above skipped them (as it does at `new`),
	 * so install them before the value copy below looks for the same-named slots. */
	if( pSrc->iFlags & VM_INSTANCE_LAZY_DONE ){
		PH7_NativeMaterializeLazy(pVm,pClone);
	}
	/* Duplicate object values. Iterate the SOURCE attributes and copy each into
	 * the clone's same-named slot (looked up by name, so order/count differences
	 * from dynamic properties don't matter). A dynamic (runtime-added) property
	 * has no declared counterpart in the clone, so synthesize it first — without
	 * this, a clone of a stdClass would silently lose all its dynamic properties. */
	SyHashResetLoopCursor(&pSrc->hAttr);
	while((pEntry = SyHashGetNextEntry(&pSrc->hAttr)) != 0 ){
		VmClassAttr *pSrcAttr = (VmClassAttr *)pEntry->pUserData;
		VmClassAttr *pDestAttr = 0;
		ph7_value *pvSrc,*pvDest = 0;
		int bShare;
		/* Duplicate non-static attribute */
		if( pSrcAttr->pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT) ){
			continue;
		}
		/* A LAZILY-FILLED slot goes back to unfilled: php's clone handler builds the
		 * new object and its own read fills the name again, so a cloned element whose
		 * `children` had been read carries the name uninitialized -- absent from
		 * get_object_vars() until the clone is asked for it. */
		if( pSrcAttr->pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_LAZYSLOT ){
			continue;
		}
		/* By the source's own KEY: a private property of a BASE class is filed under
		 * php's mangled storage name, and matching on the attribute's plain name
		 * would copy it over the same-named slot of the object's own class. */
		pEntry2 = SyHashGet(&pClone->hAttr,pEntry->pKey,pEntry->nKeyLen);
		if( pEntry2 ){
			pDestAttr = (VmClassAttr *)pEntry2->pUserData;
			pvDest = ExtractClassAttrValue(pVm,pDestAttr);
		}else if( pSrcAttr->pAttr->iFlags & PH7_CLASS_ATTR_DYNAMIC ){
			/* Dynamic property: synthesize the matching slot on the clone. */
			pvDest = PH7_VmCreateDynamicAttr(pVm,pClone,
				SyStringData(&pSrcAttr->pAttr->sName),SyStringLength(&pSrcAttr->pAttr->sName),&pDestAttr);
		}else if( pSrcAttr->pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_ONDEMAND ){
			/* An ON-DEMAND property is installed by the write that names it, so
			 * the clone's frame has no slot for one -- and php's copy carries it
			 * (a cloned from-string DateInterval keeps its `date_string`). */
			VmRecreateDeclaredAttr(pVm,pClone,pSrcAttr->pAttr,&pDestAttr);
			if( pDestAttr ){
				pvDest = ExtractClassAttrValue(pVm,pDestAttr);
			}
		}
		/* Fetch the source value LAST: PH7_VmCreateDynamicAttr above may have
		 * reserved a slot, which used to reallocate pVm->aMemObj and dangle any
		 * ph7_value* obtained before it. Redundant since P1 (fixed segments);
		 * left for the harvest sweep. */
		pvSrc = ExtractClassAttrValue(pVm,pSrcAttr);
		/* A DECLARED property some variable is bound to (`$r = &$o->p`) is a reference
		 * just as one bound to a variable (`$o->p = &$x`, REFBOUND) is, and php's clone
		 * shares both: writing the copy's property writes the original's, for good.
		 * A DYNAMIC one is not shared here: php copies the dynamic table lazily, and its
		 * separation unwraps a reference nothing else holds any more, so the two
		 * objects part as soon as the variable is gone -- which one shared slot cannot
		 * follow, and an unshared copy is right for longer. */
		bShare = (pSrcAttr->iState & VM_CLASS_ATTR_REFBOUND)
			|| ((pSrcAttr->pAttr->iFlags & PH7_CLASS_ATTR_DYNAMIC) == 0 && PH7_ClassAttrIsRef(pSrc,pSrcAttr));
		if( bShare && pDestAttr ){
			/* php preserves references across clone: the clone shares the SAME slot
			 * as the source property (both alias the referenced variable), rather
			 * than getting an independent value copy. Drop the clone's fresh private
			 * slot and repoint at the (already-pinned) shared slot. The REFBOUND flag
			 * is carried over by the iState copy below, so the clone's release also
			 * leaves the shared slot alone. */
			if( pDestAttr->nIdx != pSrcAttr->nIdx ){
				PH7_VmStoreFilterDrop(pVm,pDestAttr->pAttr,pDestAttr->nIdx);
				PH7_VmUnsetMemObj(pVm,pDestAttr->nIdx,TRUE);
				pDestAttr->nIdx = pSrcAttr->nIdx;
				/* The clone is a holder of the shared slot in its own right — take a pin
				 * for it, since its own release will give one back. */
				VmPinMemObjSlotCounted(pVm,pDestAttr->nIdx);
			}
		}else if( pvSrc && pvDest ){
			PH7_MemObjStore(pvSrc,pvDest);
		}
		/* Carry over the per-instance state so the clone matches the source:
		 * VM_CLASS_ATTR_UNINIT marks a typed property as not-yet-initialized
		 * and doubles as the readonly write-once latch — without this a clone
		 * would reset to uninitialized (losing the value's readiness) and a
		 * readonly property would become writable again. */
		if( pDestAttr ){
			/* (the store filter on a bound slot stays the ORIGINAL's to drop) */
			pDestAttr->iState = pSrcAttr->iState & ~VM_CLASS_ATTR_REFTYPED;
			if( bShare ){
				/* The clone holds the shared slot through its pin, never owns it */
				pDestAttr->iState |= VM_CLASS_ATTR_REFBOUND;
			}
		}
	}
	/* A declared property unset() on the source is absent from the clone too (PHP). But the clone
	 * frame above materialized ALL declared attrs (with their defaults), so drop any clone attr whose
	 * name is not present on the source. Collect first, then delete — removing an entry mid-walk would
	 * free the node the SyHash loop cursor points at. */
	{
		SySet sDrop;
		SySetInit(&sDrop,&pVm->sAllocator,sizeof(SyHashEntry *));
		SyHashResetLoopCursor(&pClone->hAttr);
		while((pEntry = SyHashGetNextEntry(&pClone->hAttr)) != 0 ){
			VmClassAttr *pCloneAttr = (VmClassAttr *)pEntry->pUserData;
			if( pCloneAttr->pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT) ){
				continue;
			}
			if( SyHashGet(&pSrc->hAttr,pEntry->pKey,pEntry->nKeyLen) == 0 ){
				SySetPut(&sDrop,(const void *)&pEntry);
			}
		}
		if( SySetUsed(&sDrop) > 0 ){
			SyHashEntry **apDrop = (SyHashEntry **)SySetBasePtr(&sDrop);
			sxu32 i;
			for( i = 0 ; i < SySetUsed(&sDrop) ; ++i ){
				VmClassAttr *pVmAttr = (VmClassAttr *)apDrop[i]->pUserData;
				SyHashDeleteEntry(&pClone->hAttr,apDrop[i]->pKey,apDrop[i]->nKeyLen,0);
				PH7_VmReleaseInstanceAttr(pVm,pVmAttr);
			}
		}
		SySetRelease(&sDrop);
	}
	/* A copy of a Closure names the same function, so it is a new holder of it --
	 * `clone $f`, and Closure::bindTo()/bind(), which clone. Without this the
	 * ORIGINAL's death would free a per-instantiation body the copy still calls.
	 * A no-op for every other class (one pointer compare). One whose function
	 * has statics is handed a duplicate instead: php's copy copies them. */
	if( pVm->bCloneSharesStatics || PH7_VmClosureDupForClone(pVm,pClone) == 0 ){
		PH7_VmClosureInstanceRef(pVm,pClone,1);
	}
	/* The native clone hook (php's clone_obj handler): what the copy MEANS for a
	 * class whose instances stand for engine-side state -- a DOM wrapper's copy
	 * is a copy of the node. The nearest ancestor's hook serves a user subclass,
	 * which is php's handler inheritance. Runs before any __clone(), as php's
	 * handler does. */
	{
		ph7_class *pHook;
		for( pHook = pClone->pClass ; pHook ; pHook = pHook->pBase ){
			if( pHook->xClone ){
				pHook->xClone(pVm,pClone,pSrc);
				break;
			}
		}
	}
	/* call the __clone method on the cloned object if available */
	pMethod = PH7_ClassExtractMethod(pClone->pClass,"__clone",sizeof("__clone")-1);
	if( pMethod ){
		if( pMethod->iCloneDepth < 16 ){
			SyHashEntry *pRe;
			pMethod->iCloneDepth++;
			/* PHP 8.3: __clone() may re-initialize the clone's readonly
			 * properties, each once. Flag the instance so the readonly store
			 * guard allows it for the duration of the call. */
			pClone->iFlags |= VM_INSTANCE_CLONING;
			SyHashResetLoopCursor(&pClone->hAttr);
			while( (pRe = SyHashGetNextEntry(&pClone->hAttr)) != 0 ){
				VmClassAttr *pReSlot = (VmClassAttr *)pRe->pUserData;
				if( pReSlot->pAttr && (pReSlot->pAttr->iFlags & PH7_CLASS_ATTR_READONLY) ){
					pReSlot->iState |= VM_CLASS_ATTR_REINIT;
				}
			}
			PH7_VmCallClassMethod(pVm,pClone,pMethod,0,0,0);
			pClone->iFlags &= ~VM_INSTANCE_CLONING;
			SyHashResetLoopCursor(&pClone->hAttr);
			while( (pRe = SyHashGetNextEntry(&pClone->hAttr)) != 0 ){
				((VmClassAttr *)pRe->pUserData)->iState &= ~VM_CLASS_ATTR_REINIT;
			}
		}else{
			/* Nesting limit reached */
			PH7_VmThrowError(pVm,0,PH7_CTX_ERR,"Object clone limit reached,no more call to __clone()");
		}
		/* Reset the cursor */
		pMethod->iCloneDepth = 0;
	}
	/* Return the cloned object */
	return pClone;
}
/* CLASS_INSTANCE_DESTROYED moved to ph7int.h: the cycle collector has to know
 * an instance that is already mid-release when it walks one. */
/*
 * Free the per-instance allocations owned by ONE object attribute: its value slot (+ the typed-slot
 * enforcement entry), the synthesized ph7_class_attr for a dynamic (runtime-added) property, and the
 * VmClassAttr wrapper itself. Does NOT touch the hAttr entry node — the caller removes it
 * (`unset($o->p)` via SyHashDeleteEntry2; instance teardown via the wholesale SyHashRelease, so it must
 * not delete entries mid-walk). Shared by PH7_ClassInstanceRelease and the OP_MEMBER unset path.
 */
PH7_PRIVATE void PH7_VmReleaseInstanceAttr(ph7_vm *pVm, VmClassAttr *pVmAttr)
{
	if( pVmAttr->iState & (VM_CLASS_ATTR_REFBOUND|VM_CLASS_ATTR_REFSRCPIN) ){
		/* A property at either end of a reference (`$o->p =& $x` bound it, `$r =& $o->p`
		 * made it a source) holds its value slot with a COUNTED PIN and shares it, so it
		 * must not be released here — but the property WAS one of its holders, so give the
		 * pin back. The slot (and its value, which used to stay alive for the rest of the
		 * script) goes if the property was the last thing holding it. A SOURCE still owns
		 * its declaration, so its typed-slot enforcement entry goes with it. */
		if( (pVmAttr->iState & VM_CLASS_ATTR_REFBOUND) == 0
		 || (pVmAttr->iState & VM_CLASS_ATTR_REFTYPED) ){
			/* (a bound property drops only the filter it registered itself) */
			PH7_VmStoreFilterDrop(pVm,pVmAttr->pAttr,pVmAttr->nIdx);
			pVmAttr->iState &= ~VM_CLASS_ATTR_REFTYPED;
		}
		PH7_VmAttrDropSlotHold(pVm,pVmAttr->iState,pVmAttr->nIdx);
	}else if( (pVmAttr->pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT)) == 0 ){
		/* Drop any typed-property enforcement slot registered for this memobj, before the memobj
		 * is returned to the free list, so a future recycled slot does not inherit the stale entry. */
		PH7_VmStoreFilterDrop(pVm,pVmAttr->pAttr,pVmAttr->nIdx);
		if( !PH7_VmSlotDropOwnerHold(pVm,pVmAttr->nIdx) ){
			/* Nobody else names the slot. When somebody does -- `$r =& $o->p`,
			 * `$a[] =& $o->p` -- the value is theirs to keep and theirs to release,
			 * exactly as php's refcount makes it: unlinking it here took the array
			 * element with it and left the variable UNDEFINED. */
			PH7_VmUnsetMemObj(pVm,pVmAttr->nIdx,TRUE);
		}
	}
	/* A dynamic property owns its synthesized ph7_class_attr (struct + inline name in one block) —
	 * free it here (the only place a per-instance pAttr is freed; declared attrs are class-owned). */
	if( pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_DYNAMIC ){
		SyMemBackendFree(&pVm->sAllocator,pVmAttr->pAttr);
	}
	SyMemBackendPoolFree(&pVm->sAllocator,pVmAttr);
}
/*
 * Run this instance's __destruct exactly once, or raise the refusal that stands in for it.
 *
 * Called from two places: PH7_ClassInstanceRelease, where the object dies because nothing
 * refers to it any more, and the shutdown pass (VmCallShutdownDestructors), which reaches
 * every object a program left alive WITHOUT freeing it -- php's zend_objects_store_call_destructors
 * does exactly that, and the free that follows must not run the body a second time, which
 * is what CLASS_INSTANCE_DTOR_CALLED records.
 *
 * PH7_ClassInstanceCtorFailed below sets that same bit for php's other reason.
 */
PH7_PRIVATE sxi32 PH7_ClassInstanceCallDestructor(ph7_class_instance *pThis)
{
	ph7_class_method *pDestr;
	ph7_class *pClass;
	ph7_vm *pVm;
	sxi32 rc = SXRET_OK;
	if( pThis->iFlags & CLASS_INSTANCE_DTOR_CALLED ){
		return SXRET_OK;
	}
	/* Flagged whether or not there is a body to run, exactly as php flags its own
	 * (IS_OBJ_DESTRUCTOR_CALLED is set before the handler is even looked up). The
	 * shutdown pass sweeps the object pool until a round finds nothing unflagged, so
	 * an object with no __destruct at all has to come back flagged too. */
	pThis->iFlags |= CLASS_INSTANCE_DTOR_CALLED;
	pVm = pThis->pVm;
	if( pThis->iFlags & (VM_INSTANCE_LAZY_GHOST|VM_INSTANCE_LAZY_PROXY) ){
		/* A ghost never initialized never ran a constructor either: php skips its
		 * destructor (zend_objects_destroy_object) -- and a proxy's, initialized
		 * or not: the real instance has its own */
		return SXRET_OK;
	}
	if( pVm->bFatalBailout ){
		/* A fatal error ended the script while this object was alive: php marked it
		 * destructed before bailing out (see PH7_VmFatalHalt). */
		return SXRET_OK;
	}
	pClass = pThis->pClass;
	pDestr = PH7_ClassExtractMethod(pClass,"__destruct",sizeof("__destruct")-1);
	if( pDestr == 0 ){
		pDestr = pClass->pNativeDtor;   /* the handler php has no method for */
	}
	if( pDestr && !pVm->bInReset ){
		/* php checks a non-public destructor's visibility HERE, against the scope
		 * the destruction happened in, and refuses with a sentence of its own: the
		 * engine reached for the method, so the message names the OBJECT's class
		 * and drops the word "method" the ordinary call refusal carries
		 * (`Call to private B::__destruct() from global scope` for a `class B
		 * extends A` whose base declared it). Screening here rather than letting
		 * the dispatcher speak is what keeps that wording; the call is then made
		 * unchecked, since this IS the check. */
		ph7_class *pDestrDecl = pDestr->sFunc.pUserData
			? (ph7_class *)pDestr->sFunc.pUserData : pClass;
		if( pDestr->iProtection != PH7_CLASS_PROT_PUBLIC
		 && !PH7_VmClassMemberAccess(&(*pVm),pDestrDecl,&pDestr->sFunc.sName,
			pDestr->iProtection,FALSE) ){
			SyBlob sErrMsg;
			const char *zVis = pDestr->iProtection == PH7_CLASS_PROT_PRIVATE
				? "private" : "protected";
			ph7_class *pScope = PH7_VmCallerScope(&(*pVm));
			SyBlobInit(&sErrMsg,&pVm->sAllocator);
			if( pVm->bInShutdownDtor ){
				/* Reached from the shutdown pass, with no PHP frame under it. php tests
				 * exactly that (`EG(current_execute_data) == NULL`) and answers a
				 * different sentence at a different severity: an E_WARNING saying the
				 * call was ignored, after which the object is simply not destructed and
				 * the program is already over. The Error below is for a refusal a
				 * running program can still catch. */
				SyBlobFormat(&sErrMsg,
					"Call to %s %z::__destruct() from global scope during shutdown ignored",
					zVis,&pClass->sDisp);
				SyBlobAppend(&sErrMsg,"\0",sizeof(char));
				/* Raised between two destructor bodies, so there is no frame to name:
				 * php reports it `in Unknown on line 0`. */
				pVm->bNoFrameLoc = 1;
				PH7_VmThrowError(&(*pVm),0,PH7_CTX_WARNING,(const char *)SyBlobData(&sErrMsg));
				pVm->bNoFrameLoc = 0;
				SyBlobRelease(&sErrMsg);
				return SXRET_OK;
			}
			if( pScope ){
				SyBlobFormat(&sErrMsg,"Call to %s %z::__destruct() from scope %z",
					zVis,&pClass->sDisp,&pScope->sDisp);
			}else{
				SyBlobFormat(&sErrMsg,"Call to %s %z::__destruct() from global scope",
					zVis,&pClass->sDisp);
			}
			/* Parked, not returned: this release has no channel back to the
			 * executor (nothing "called" the destruct), and the dispatcher's own
			 * screen used to do the parking for us through
			 * VmCallClassMethodWithMap. Without it the uncaught Error is printed
			 * and the program carries on past a statement php never reaches. */
			VmBoundaryPark(&(*pVm),
				VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg));
			SyBlobRelease(&sErrMsg);
		}else{
			/* Invoke the destructor. Skipped during ph7_vm_reset() bulk teardown:
			 * running user PHP against a half-reset VM is unsafe (see bInReset).
			 *
			 * Pinned across the body rather than SET to a constant: reached from a
			 * release the count is 0 and any value keeps the nested unref off it, but
			 * the shutdown pass calls this on an object other names still hold, and
			 * flattening their count there would free it under them. php pins the same
			 * way (GC_ADDREF/GC_DELREF around dtor_obj), so a body that stores $this
			 * somewhere keeps the reference it gained. */
			sxu8 bPhase = pVm->bInShutdownDtor;
			VmResumeTarget sSaveResume;
			/* The body has a frame of its own, so php's "no execute_data" state ends
			 * here and resumes when it returns: an object the body itself drops --
			 * `$this->p = null` on the last holder of a private-destructor object --
			 * is refused with the catchable Error naming the running scope, not with
			 * the shutdown warning above. */
			pVm->bInShutdownDtor = 0;
			pThis->iRef += 2; /* Prevent garbage collection */
			/* A destructor runs in the MIDDLE of somebody else's control flow: the
			 * release that reaches it is usually a frame teardown on an unwind that
			 * is already carrying a throw. php hides the in-flight exception for the
			 * duration (zend_objects_store_del saves EG(exception), clears it, and
			 * puts it back afterwards) precisely so the body cannot observe or
			 * disturb it. PHL's in-place-catch resume record is that same in-flight
			 * state — it says "the throw now unwinding was already caught at frame F,
			 * pad P" — and a destructor body with a try/catch of its own writes a
			 * record when ITS catch finishes, overwriting the one the outer throw is
			 * still owed. monolog's `Handler::__destruct` is exactly that shape
			 * (`try { $this->close(); } catch (Throwable) {}`), and the outer throw
			 * then never landed: the script that was catching it simply ENDED.
			 * Save, clear, restore — and, like php, let a record the body LEAVES
			 * behind (a throw of its own still in flight) supersede the saved one. */
			VmSaveResumeTarget(pVm,&sSaveResume);
			VmClearResumeTarget(pVm);
			if( bPhase ){
				/* The shutdown pass is the engine's own call with no PHP frame under
				 * it: php's trace shows the body as `[internal function]`, the way it
				 * shows a shutdown function. */
				pVm->bCallbackWeak = 1;
			}
			{
				sxu8 bSavedNoFrame = pVm->bDtorNoFrame;
				/* A release an INTERNAL function made -- the value a by-reference
				 * answer replaced, an element its own cleanup dropped -- runs the body
				 * as that function's call: php's trace shows it `[internal function]`
				 * with the builtin as a frame of its own, as for a callback. */
				SyString *pSavedNative = bPhase ? pVm->pNativeFrameName
					: PH7_VmImplicitCallerArm(&(*pVm));
				pVm->bDtorNoFrame = bPhase;
				rc = PH7_VmCallMethodUnchecked(pVm,pThis,pDestr,0,0,0);
				pVm->bDtorNoFrame = bSavedNoFrame;
				pVm->pNativeFrameName = pSavedNative;
			}
			pVm->bCallbackWeak = 0; /* clear if the dispatch never reached an OP_CALL */
			if( pVm->pResumeFrame == 0 ){
				VmRestoreResumeTarget(pVm,&sSaveResume);
			}
			pThis->iRef -= 2;
			pVm->bInShutdownDtor = bPhase;
		}
	}
	/* SXERR_ABORT here means the body left an UNCAUGHT throwable (or exited). php runs
	 * its whole destructor phase under one zend_try, so the first one abandons every
	 * destructor still owed -- including the ones the symbol-table half would have
	 * reached, which is why the decision is recorded on the VM and not just returned. */
	if( rc == SXERR_ABORT && pVm->bInShutdownDtor ){
		pVm->bShutdownAborted = 1;
	}
	return rc;
}
/*
 * A constructor CALL raised, so this object never became one: php marks it
 * (zend_object_store_ctor_failed sets the very bit that records "the destructor
 * has been reached for") and its __destruct is therefore never run -- not when the
 * half-built object is dropped at the `new`, and not later either, because the mark
 * lives on the object and follows it wherever the constructor happened to store
 * `$this` before it threw. PHL ran the destructor on both, so monolog's
 * `Handler::__destruct` -- a `try { $this->close(); } catch {}` -- executed against
 * an instance whose typed properties were still uninitialised, in the middle of the
 * unwind that was already carrying the constructor's own exception.
 *
 * Called at every door that CALLS a constructor: `new` itself, and Reflection's
 * newInstance family (php flags at each of those and nowhere else).
 */
PH7_PRIVATE void PH7_ClassInstanceCtorFailed(ph7_class_instance *pThis)
{
	if( pThis ){
		pThis->iFlags |= CLASS_INSTANCE_DTOR_CALLED;
	}
}
/*
 * Release a class instance [i.e: Object in the PHP jargon] and invoke any defined destructor.
 * This routine is invoked as soon as there are no other references to a particular
 * class instance.
 */
static void PH7_ClassInstanceRelease(ph7_class_instance *pThis)
{
	SyHashEntry *pEntry;
	ph7_class *pClass;
	ph7_vm *pVm;
	if( pThis->iFlags & CLASS_INSTANCE_DESTROYED ){
		/*
		 * Already destroyed,return immediately.
		 * This could happend if someone perform unset($this) in the destructor body.
		 */
		return;
	}
	/* Mark as destroyed */
	pThis->iFlags |= CLASS_INSTANCE_DESTROYED;
	pVm = pThis->pVm;
	pClass = pThis->pClass;
	/* Invoke any defined destructor if available (a no-op once the shutdown pass
	 * has already run it) */
	PH7_ClassInstanceCallDestructor(pThis);
	/* php: a destructor may RESURRECT the object. Anything the body hands `$this` to
	 * that outlives the release -- a registry, a property of something still alive, a
	 * closure's `use ($this)` -- is a new reference taken while the refcount was
	 * already at zero, and zend_objects_store_del re-reads it after dtor_obj and frees
	 * ONLY when it is still zero. PHL freed unconditionally, so every holder the
	 * destructor had just handed the object to was left pointing at freed memory.
	 *
	 * Pest is exactly that shape: a TestCase's teardown registers closures that capture
	 * `$this`, and the next `new` of a test case read the dead object through one of
	 * them -- a segfault a fifth of the way into any suite it runs, with the refcount
	 * still reading 7.
	 *
	 * Clearing DESTROYED is what lets the object die properly LATER: when its new
	 * holders drop it to zero this runs again, and CLASS_INSTANCE_DTOR_CALLED (set by
	 * PH7_ClassInstanceCallDestructor, php's IS_OBJ_DESTRUCTOR_CALLED) keeps the
	 * destructor from running a second time -- php's rule for the same case. */
	if( pThis->iRef > 0 ){
		pThis->iFlags &= ~CLASS_INSTANCE_DESTROYED;
		return;
	}
	/* A native class's own teardown, while its slots are still readable. Not a
	 * __destruct: the classes that need this (WeakReference) declare none in php,
	 * and Reflection must not grow one.
	 *
	 * Resolved through the ANCESTORS, like php's own free_obj handler: a
	 * subclass inherits it unless it declares one of its own. Reading it off
	 * this class alone left every subclass of a handle-owning native class
	 * without teardown -- `Pdo\Sqlite` (which is how PDO::connect() answers) and
	 * any userland `extends PDO` alike, both of which then died holding engine
	 * state that believed it was still reachable. */
	{
		ph7_class *pOwner = pClass;
		while( pOwner && pOwner->xRelease == 0 ){
			pOwner = pOwner->pBase;
		}
		if( pOwner && pOwner->xRelease ){
			pOwner->xRelease(pVm,pThis);
		}
	}
	/* Weak-reference registry: kill the cell for this instance so every
	 * WeakReference/WeakMap handle observes the death (the cell outlives the
	 * instance until its own handles drop; removing the hash entry here keeps
	 * a pool-reused address from resurrecting a dead cell). */
	if( SyHashTotalEntry(&pVm->hWeakCell) > 0 ){
		void *pCellData = 0;
		if( SyHashDeleteEntry(&pVm->hWeakCell,(const void *)&pThis,sizeof(void *),&pCellData) == SXRET_OK
		 && pCellData ){
			((VmWeakCell *)pCellData)->pObj = 0;
			/* ...and a WeakMap entry keyed by it goes now, value and all */
			PH7_WeakMapForgetCell(pVm,(VmWeakCell *)pCellData,(sxi64)pThis->nObjId);
		}
	}
	if( SyHashTotalEntry(&pVm->hLazy) > 0 ){
		/* a ghost that never initialized: its initializer and defaults go now */
		PH7_ClassInstanceLazyForget(pVm,pThis);
	}
	/* Release non-static attributes (the wholesale SyHashRelease below frees the entry nodes,
	 * so the helper must not delete them mid-walk). */
	SyHashResetLoopCursor(&pThis->hAttr);
	while((pEntry = SyHashGetNextEntry(&pThis->hAttr)) != 0 ){
		PH7_VmReleaseInstanceAttr(pVm,(VmClassAttr *)pEntry->pUserData);
	}
	/* Release the whole structure */
	SyHashRelease(&pThis->hAttr);
	/* ...and stop the collector's root buffer naming memory that is going back
	 * to the pool. */
	PH7_GcForget(pVm,(void *)pThis,0);
	/* The handle goes back AFTER the properties: an object they held was freed
	 * first, so this one's handle is the next a `new` takes (php's order). */
	if( pThis->nObjId ){
		SySetPut(&pVm->aFreeObjId,(const void *)&pThis->nObjId);
	}
	SyMemBackendPoolFree(&pVm->sAllocator,pThis);
}
/*
 * Decrement the reference count of a class instance [i.e Object in the PHP jargon].
 * If the reference count reaches zero,release the whole instance.
 */
PH7_PRIVATE void PH7_ClassInstanceUnref(ph7_class_instance *pThis)
{
	pThis->iRef--;
	if( pThis->iRef < 1 ){
		/* No more reference to this instance */
		PH7_ClassInstanceRelease(&(*pThis));
	}else{
		/* Still held -- but by whom? A drop that does NOT reach zero is the only
		 * event that can strand a cycle, so it is what the collector buffers. */
		PH7_GcPossibleRoot(pThis->pVm,(void *)pThis,0);
	}
}
static sxi32 ClassInstanceCmpAttr(ph7_class_instance *pLeft,ph7_class_instance *pRight,int bStrict,int iNest);
/*
 * Compare two class instances [i.e: Objects in the PHP jargon]
 * Note on objects comparison:
 *  According to the PHP langauge reference manual
 *  When using the comparison operator (==), object variables are compared in a simple manner
 *  namely: Two object instances are equal if they have the same attributes and values, and are
 *  instances of the same class.
 *  On the other hand, when using the identity operator (===), object variables are identical
 *  if and only if they refer to the same instance of the same class.
 *  An example will clarify these rules.
 *  Example #1 Example of object comparison
 *  <?php
 *    function bool2str($bool)
 * {
 *   if ($bool === false) {
 *       return 'FALSE';
 *   } else {
 *       return 'TRUE';
 *   }
 * }
 * function compareObjects(&$o1, &$o2)
 * {
 *   echo 'o1 == o2 : ' . bool2str($o1 == $o2) . "\n";
 *   echo 'o1 != o2 : ' . bool2str($o1 != $o2) . "\n";
 *   echo 'o1 === o2 : ' . bool2str($o1 === $o2) . "\n";
 *   echo 'o1 !== o2 : ' . bool2str($o1 !== $o2) . "\n";
 * }
 * class Flag
 * {
 *   public $flag;
 *
 *   function Flag($flag = true) {
 *       $this->flag = $flag;
 *   }
 * }
 *
 * class OtherFlag
 * {
 *   public $flag;
 *
 *   function OtherFlag($flag = true) {
 *       $this->flag = $flag;
 *   }
 * }
 *
 * $o = new Flag();
 * $p = new Flag();
 * $q = $o;
 * $r = new OtherFlag();
 *
 * echo "Two instances of the same class\n";
 * compareObjects($o, $p);
 * echo "\nTwo references to the same instance\n";
 * compareObjects($o, $q);
 * echo "\nInstances of two different classes\n";
 * compareObjects($o, $r);
 * ?>
 * The above example will output:
 * Two instances of the same class
 * o1 == o2 : TRUE
 * o1 != o2 : FALSE
 * o1 === o2 : FALSE
 * o1 !== o2 : TRUE
 * Two references to the same instance
 * o1 == o2 : TRUE
 * o1 != o2 : FALSE
 * o1 === o2 : TRUE
 * o1 !== o2 : FALSE
 * Instances of two different classes
 * o1 == o2 : FALSE
 * o1 != o2 : TRUE
 * o1 === o2 : FALSE
 * o1 !== o2 : TRUE
 *
 * This function return 0 if the objects are equals according to the comprison rules defined above.
 * Any other return values indicates difference.
 */
PH7_PRIVATE sxi32 PH7_ClassInstanceCmp(ph7_class_instance *pLeft,ph7_class_instance *pRight,int bStrict,int iNest)
{
	if( !bStrict && pLeft != pRight ){
		/* php compares what lazy ghosts become: each is initialized first (a
		 * throw stays pending; a comparison has no door to raise it through) */
		if( pLeft->iFlags & VM_INSTANCE_LAZY_GHOST ){
			PH7_ClassInstanceLazyTouch(pLeft->pVm,0,pLeft);
		}
		if( pRight->iFlags & VM_INSTANCE_LAZY_GHOST ){
			PH7_ClassInstanceLazyTouch(pRight->pVm,0,pRight);
		}
		/* ...and a proxy's properties are its real instance's */
		pLeft = PH7_ClassInstanceLazyTarget(pLeft->pVm,pLeft);
		pRight = PH7_ClassInstanceLazyTarget(pRight->pVm,pRight);
	}
	sxi32 rc;
	/*
	 * php's identity shortcut, and it comes FIRST -- before the same-class screen
	 * and before any handler: `$i == $i` is 0 for a DateInterval, the one pair of
	 * intervals php will compare at all.
	 */
	if( pLeft == pRight ){
		/* Same instance,don't bother processing,object are equals */
		return 0;
	}
	if( bStrict ){
		/*
		 * According to the PHP language reference manual:
		 *  when using the identity operator (===), object variables
		 *  are identical if and only if they refer to the same instance
		 *  of the same class.
		 * Two DISTINCT instances, so this is never identical -- and no compare
		 * handler is asked, because php's `===` is pointer identity and never
		 * reaches one.
		 */
		return 1;
	}
	/*
	 * php's compare handler (ph7_class::xCmp), asked of the LEFT operand and
	 * ABOVE the same-class screen: a DateTime and a DateTimeImmutable of the same
	 * instant are equal there, which no property walk between two different
	 * classes could ever answer. A class with no handler falls through to the
	 * walk, which is php's zend_std_compare_objects.
	 */
	if( PH7_ClassNativeCmp(pLeft,pRight,&rc) ){
		return rc;
	}
	/* Comparison is performed only if the objects are instance of the same class */
	if( pLeft->pClass != pRight->pClass ){
		return 1;
	}
	/*
	 * Attribute comparison.
	 * According to the PHP reference manual:
	 *  When using the comparison operator (==), object variables are compared
	 *  in a simple manner, namely: Two object instances are equal if they have
	 *  the same attributes and values, and are instances of the same class.
	 */
	/* Closures compare by IDENTITY under == as well (not by attributes): two distinct
	 * Closure instances are never equal, even when they wrap the same underlying function
	 * (PHP semantics). pLeft != pRight here, so a Closure pair is unequal. Without this,
	 * two capture-less lambdas of the same `function(){}` share the template's `$__fn`
	 * name and would compare equal. */
	if( pLeft->pVm->pClosureClass && pLeft->pClass == pLeft->pVm->pClosureClass ){
		return 1;
	}
	/* Same class but a different number of attributes ⇒ different property sets
	 * (dynamic properties can give two same-class instances different counts). */
	if( pLeft->hAttr.nEntry != pRight->hAttr.nEntry ){
		return 1;
	}
	if( (pLeft->iFlags & VM_INSTANCE_COMPARING) || iNest > PH7_CMP_MAX_DEPTH ){
		/* This object is its own descendant -- php's Z_IS_RECURSIVE_P(o1) test, asked
		 * exactly here, below every screen that answers without walking and above the
		 * property walk that recurses -- or the finite-nesting backstop tripped. Either
		 * way php's catchable Error, recorded for whichever door onto the comparator
		 * can throw. The old depth counter was neither: it refused a merely-deep graph
		 * php compares fine, and reported a cycle only after walking 31 levels of it. */
		PH7_CmpRefusalNesting(pLeft->pVm);
		return 1;
	}
	pLeft->iFlags |= VM_INSTANCE_COMPARING;
	rc = ClassInstanceCmpAttr(&(*pLeft),&(*pRight),bStrict,iNest);
	pLeft->iFlags &= ~VM_INSTANCE_COMPARING;
	return rc;
}
/*
 * php's zend_std_compare_objects property walk: every non-static, non-constant, non-virtual
 * attribute of the left instance against the RIGHT attribute of the same name. Split out of
 * PH7_ClassInstanceCmp so the recursion mark that function sets is cleared on every exit.
 */
static sxi32 ClassInstanceCmpAttr(ph7_class_instance *pLeft,ph7_class_instance *pRight,int bStrict,int iNest)
{
	SyHashEntry *pEntry,*pEntry2;
	ph7_value sV1,sV2;
	sxi32 rc;
	ph7_class *pClass;
	int bStorage = 0;
	for( pClass = pLeft->pClass ; pClass ; pClass = pClass->pBase ){
		if( pClass->iFlags & PH7_CLASS_CMP_STORAGE ){
			bStorage = 1;
			break;
		}
	}
	PH7_MemObjInit(pLeft->pVm,&sV1);
	PH7_MemObjInit(pLeft->pVm,&sV2);
	sV1.nIdx = sV2.nIdx = SXU32_HIGH;
	/* Compare each left attribute against the RIGHT attribute of the SAME NAME
	 * (not in lockstep): dynamic properties may be stored in a different order
	 * on the two instances. Counts already match, so if every left attribute has
	 * an equal-valued same-named right attribute the property sets are equal. */
	SyHashResetLoopCursor(&pLeft->hAttr);
	while((pEntry = SyHashGetNextEntry(&pLeft->hAttr)) != 0 ){
		VmClassAttr *p1 = (VmClassAttr *)pEntry->pUserData;
		VmClassAttr *p2;
		ph7_value *pL,*pR;
		/* Compare only non-static attribute. A native class's VIRTUAL property is
		 * skipped too: php fabricates DatePeriod's seven on demand and its real
		 * property table is empty, so any two DatePeriods are equal there whatever
		 * they contain -- while a subclass's own property, which IS in the table,
		 * still decides. */
		if( p1->pAttr->iFlags & (PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_STATIC
		                        |PH7_CLASS_ATTR_NATIVE_VIRTUAL) ){
			continue;
		}
		/* An engine slot is php's own struct, which its std comparison never
		 * sees: two SplFileInfo, Phar or DOMDocument objects are equal whatever
		 * file or tree they hold. Only a class whose compare handler compares
		 * that storage (PH7_CLASS_CMP_STORAGE) walks them. */
		if( (p1->pAttr->iFlags & PH7_CLASS_ATTR_HIDDEN) && !bStorage ){
			continue;
		}
		pEntry2 = SyHashGet(&pRight->hAttr,SyStringData(&p1->pAttr->sName),SyStringLength(&p1->pAttr->sName));
		if( pEntry2 == 0 ){
			/* Left has a property the right lacks ⇒ not equal. */
			return 1;
		}
		p2 = (VmClassAttr *)pEntry2->pUserData;
		pL = ExtractClassAttrValue(pLeft->pVm,p1);
		pR = ExtractClassAttrValue(pRight->pVm,p2);
		if( pL && pR ){
			PH7_MemObjLoad(pL,&sV1);
			PH7_MemObjLoad(pR,&sV2);
			/* Compare the two values now */
			rc = PH7_MemObjCmp(&sV1,&sV2,bStrict,iNest+1);
			PH7_MemObjRelease(&sV1);
			PH7_MemObjRelease(&sV2);
			if( rc != 0 ){
				/* Not equals */
				return rc;
			}
		}
	}
	/* Object are equals */
	return 0;
}
/*
 * Dump a class instance and the store the dump in the BLOB given
 * as the first argument.
 * Note that only non-static/non-constants attribute are dumped.
 * This function is typically invoked when the user issue a call
 * to [var_dump(),var_export(),print_r(),...].
 * This function SXRET_OK on success. Any other return value including
 * SXERR_LIMIT(infinite recursion) indicates failure.
 */
/*
 * Return the `name` property value of an enum case instance (the case name),
 * or 0 when unavailable. Shared by the var_dump/var_export/json/serialize
 * renderers, which all print enum cases as Class::CaseName forms.
 */
PH7_PRIVATE ph7_value * PH7_EnumCaseNameValue(ph7_class_instance *pThis)
{
	SyHashEntry *pEntry;
	if( (pThis->pClass->iFlags & PH7_CLASS_ENUM) == 0 ){
		return 0;
	}
	pEntry = SyHashGet(&pThis->hAttr,(const void *)"name",sizeof("name")-1);
	if( pEntry == 0 ){
		return 0;
	}
	return PH7_ClassInstanceExtractAttrValue(pThis,(VmClassAttr *)pEntry->pUserData);
}
/*
 * Return the `value` property value (the backing value) of an enum case
 * instance, or 0 when unavailable (pure enums have none).
 */
PH7_PRIVATE ph7_value * PH7_EnumCaseBackingValueOf(ph7_class_instance *pThis)
{
	SyHashEntry *pEntry;
	if( (pThis->pClass->iFlags & PH7_CLASS_ENUM) == 0 ){
		return 0;
	}
	pEntry = SyHashGet(&pThis->hAttr,(const void *)"value",sizeof("value")-1);
	if( pEntry == 0 ){
		return 0;
	}
	return PH7_ClassInstanceExtractAttrValue(pThis,(VmClassAttr *)pEntry->pUserData);
}
/*
 * Emit a class-instance dump header plus its trailing newline. For var_dump
 * (ShowType) it completes the "object(" prefix the caller already emitted as
 *   ClassName)#<id> (<count>) {
 * for print_r it emits the legacy PHL  Object(ClassName) {  (count/id unused).
 * Enum cases print php's `ClassName Enum {` print_r header (var_dump never
 * reaches here for enums — PH7_MemObjDump prints `enum(S::A)` directly).
 */
static void DumpClassInstanceHeader(SyBlob *pOut,ph7_class_instance *pThis,int ShowType,sxu32 nCount)
{
	ph7_class *pClass = pThis->pClass;
	sxu32 nObjId = pThis->nObjId;
	if( ShowType ){
		/* var_dump: `object(C)#id (n) {` -- `lazy ghost object(...)` for a ghost
		 * still waiting, which php names before the type */
		if( pThis->iFlags & VM_INSTANCE_LAZY_PROXY ){
			SyBlobAppend(&(*pOut),"lazy proxy ",sizeof("lazy proxy ")-1);
		}else if( pThis->iFlags & VM_INSTANCE_LAZY_GHOST ){
			SyBlobAppend(&(*pOut),"lazy ghost ",sizeof("lazy ghost ")-1);
		}
		SyBlobFormat(&(*pOut),"object(%z)#%u (%u) {",&pClass->sDisp,nObjId,nCount);
		SyBlobAppend(&(*pOut),"\n",sizeof(char));
		return;
	}
	/* print_r: `C Object` / `E Enum[:backing]` — the '(' line is emitted by
	 * the body renderer at the container indent. */
	if( pClass->iFlags & PH7_CLASS_ENUM ){
		SyBlobFormat(&(*pOut),"%z Enum",&pClass->sDisp);
		if( pClass->nEnumBacking == MEMOBJ_INT ){
			SyBlobAppend(&(*pOut),":int",sizeof(":int")-1);
		}else if( pClass->nEnumBacking == MEMOBJ_STRING ){
			SyBlobAppend(&(*pOut),":string",sizeof(":string")-1);
		}
	}else{
		SyBlobFormat(&(*pOut),"%z Object",&pClass->sDisp);
	}
	SyBlobAppend(&(*pOut),"\n",sizeof(char));
}
/*
 * The class that DECLARED pAttr: inheritance shares attr pointers down the
 * chain, so the declaring class is the most ANCESTRAL class whose hAttr still
 * maps the name to this exact pointer. php's var_dump/print_r use it for the
 * `["p":"Decl":private]` annotation.
 */
static ph7_class * OoAttrDeclaringClass(ph7_class *pClass,ph7_class_attr *pAttr)
{
	/* Attrs record their declaring class at install time (inheritance/trait
	 * copies share the pointer, so the field survives the chain) -- and a TRAIT's
	 * members belong to the class that composed them, which is what php names. */
	return PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
}
/*
 * php's zend_unmangle_property_name_ex: a property key carries its own
 * visibility when it is MANGLED — "\0*\0name" is protected and "\0Class\0name"
 * is private to Class, which is how the (array) cast, __debugInfo() and every
 * get_debug_info handler say what a plain array key cannot. A key that does not
 * begin with a NUL is a public name and comes back unchanged.
 *
 * Answers 0 for a key that begins with a NUL and is NOT a well-formed mangled
 * name — php's "Illegal member variable name" (nothing after the NUL, or an
 * empty class part) and "Corrupt member variable name" (no second NUL, or
 * nothing after it). php renders those raw, notice aside, and so does the caller.
 */
PH7_PRIVATE int PH7_UnmangleAttrName(const char *zKey,sxu32 nKey,SyString *pClass,SyString *pName)
{
	sxu32 nCls,nSrc;
	SyStringInitFromBuf(pClass,0,0);
	SyStringInitFromBuf(pName,zKey,nKey);
	if( nKey < 1 || zKey[0] != 0 ){
		return 1;   /* a plain public name */
	}
	if( nKey < 3 || zKey[1] == 0 ){
		return 0;   /* php: "Illegal member variable name" */
	}
	nCls = 0;
	while( nCls < nKey - 2 && zKey[1+nCls] != 0 ){
		nCls++;
	}
	if( nCls >= nKey - 2 ){
		return 0;   /* php: "Corrupt member variable name" */
	}
	/* An ANONYMOUS class mangles its source location in as a SECOND NUL-separated
	 * part, so the property name is what follows the LAST NUL rather than the
	 * second one (php's anonclass_src_len step). The class STRING php shows is
	 * still only the first part — it prints that one as a C string. */
	nSrc = 0;
	while( nCls + 2 + nSrc < nKey && zKey[nCls+2+nSrc] != 0 ){
		nSrc++;
	}
	SyStringInitFromBuf(pClass,&zKey[1],nCls);
	if( nCls + nSrc + 2 != nKey ){
		nCls += nSrc + 1;
	}
	SyStringInitFromBuf(pName,&zKey[nCls+2],nKey - nCls - 2);
	return 1;
}
/*
 * Emit a property's dump key: var_dump `["x"]=>` / `["p":"C":private]=>` /
 * `["q":protected]=>`; print_r `[x] => ` / `[p:C:private] => ` /
 * `[q:protected] => ` (php's exact annotations).
 */
static void OoDumpPropKey(SyBlob *pOut,ph7_class_instance *pThis,ph7_class_attr *pAttr,int ShowType)
{
	const char *zQ = ShowType ? "\"" : "";
	if( SyStringLength(&pAttr->sName) > 0 && SyStringData(&pAttr->sName)[0] == 0 ){
		/* A MANGLED name stored raw — the __PHP_Incomplete_Class carrier's
		 * private/protected payload keys. php's dump unmangles them exactly as
		 * it does an (array) cast's: `["bp":"PB":private]` / `["pp":protected]`. */
		SyString sUnmCls, sUnmName;
		if( PH7_UnmangleAttrName(SyStringData(&pAttr->sName),SyStringLength(&pAttr->sName),
			&sUnmCls,&sUnmName) ){
			SyBlobFormat(&(*pOut),"[%s%z%s",zQ,&sUnmName,zQ);
			if( sUnmCls.nByte == 1 && sUnmCls.zString[0] == '*' ){
				SyBlobAppend(&(*pOut),":protected",sizeof(":protected")-1);
			}else{
				SyBlobFormat(&(*pOut),":%s%z%s:private",zQ,&sUnmCls,zQ);
			}
			SyBlobAppend(&(*pOut),ShowType ? "]=>" : "] => ",ShowType ? 3 : 5);
			return;
		}
	}
	SyBlobFormat(&(*pOut),"[%s%z%s",zQ,&pAttr->sName,zQ);
	if( pAttr->iProtection == PH7_CLASS_PROT_PRIVATE ){
		ph7_class *pDecl = OoAttrDeclaringClass(pThis->pClass,pAttr);
		SyBlobFormat(&(*pOut),":%s%z%s:private",zQ,&pDecl->sDisp,zQ);
	}else if( pAttr->iProtection == PH7_CLASS_PROT_PROTECTED ){
		SyBlobAppend(&(*pOut),":protected",sizeof(":protected")-1);
	}
	SyBlobAppend(&(*pOut),ShowType ? "]=>" : "] => ",ShowType ? 3 : 5);
}
/*
 * Is this property's value a REFERENCE? -- php's `Z_ISREF_P`, asked of a property.
 *
 * Two things turn on it. var_dump prints `&` for a property that IS one -- either end
 * of the bind, `$o->p =& $x` and `$r =& $o->p` alike -- exactly as the array renderer
 * marks an element something else holds (PH7_HashmapNodeIsRef). A property differs
 * only in the THRESHOLD: the property itself is not always one of the holders the
 * reference table names -- a DECLARED property holds nothing, a dynamic or re-created
 * one holds a permanent pin, and a bound one holds a counted pin -- so the threshold
 * is that one hold rather than the element renderer's flat two. print_r marks nothing,
 * in either container.
 *
 * The second is what an ARRAY built out of the property table carries:
 * `get_object_vars()`, the `(array)` cast, `get_mangled_object_vars()` and the SPL
 * storage built from an object hand out the property's own SLOT for a property that
 * is a reference, so a write through the element reaches the object. Everything else
 * stays the copy it has always been.
 */
PH7_PRIVATE int PH7_ClassAttrIsRef(ph7_class_instance *pThis,VmClassAttr *pVmAttr)
{
	sxu32 nSelf;
	if( pVmAttr == 0 || pVmAttr->nIdx == SXU32_HIGH ){
		return 0;
	}
	nSelf = PH7_VmSlotSelfPinned(pThis->pVm,pVmAttr->nIdx) ? 1 : 0;
	return PH7_VmSlotHolderCount(pThis->pVm,pVmAttr->nIdx) > nSelf;
}
PH7_PRIVATE sxi32 PH7_ClassInstanceDump(SyBlob *pOut,ph7_class_instance *pThis,int ShowType,int nTab,int nDepth)
{
	SyHashEntry *pEntry;
	ph7_value *pValue;
	sxi32 rc;
	int i;
	if( nDepth > PH7_DUMP_MAX_DEPTH ){
		static const char zInfinite[] = "Nesting limit reached: Infinite recursion?";
		/* Nesting limit reached..halt immediately*/
		SyBlobAppend(&(*pOut),zInfinite,sizeof(zInfinite)-1);
		return SXERR_LIMIT;
	}
	if( pThis->iFlags & VM_INSTANCE_DUMPING ){
		/* php's *RECURSION*: this instance is one the walk is already inside.
		 * print_r prints the header and then the marker in place of the body,
		 * and the entry line the caller is writing supplies the newline. Only
		 * print_r arrives here marked -- var_dump's marker replaces the header
		 * too, so PH7_MemObjDump (the only caller) never descends. */
		if( !ShowType ){
			DumpClassInstanceHeader(&(*pOut),pThis,FALSE,0);
			SyBlobAppend(&(*pOut)," *RECURSION*",sizeof(" *RECURSION*")-1);
		}
		return SXRET_OK;
	}
	pThis->iFlags |= VM_INSTANCE_DUMPING;
	rc = SXRET_OK;
	{
		/* A native class's PRESENTATION (php's get_debug_info): the shape it shows
		 * is not its storage — a DateTime shows date/timezone_type/timezone, a
		 * WeakReference shows ["object"] — and the slots underneath are hidden.
		 * Rendered exactly like a __debugInfo() array, which is what php does with
		 * it, and consulted first because php's handler wins over a userland
		 * method a native class cannot declare anyway -- but a SUBCLASS can: a
		 * user __debugInfo() is what php's dump asks for then (php's SPL classes
		 * present through a __debugInfo() METHOD a subclass overrides). */
		ph7_value sPresent;
		ph7_class_method *pUserDbg = PH7_ClassExtractMethod(pThis->pClass,"__debugInfo",
			sizeof("__debugInfo")-1);
		int bUserDbg = pUserDbg != 0 && (pUserDbg->sFunc.iFlags & VM_FUNC_NATIVE) == 0;
		PH7_MemObjInit(pThis->pVm,&sPresent);
		if( ph7_value_is_array(&sPresent) == 0 ){
			ph7_hashmap *pPresent = PH7_NewHashmap(pThis->pVm,0,0);
			if( pPresent ){
				sPresent.x.pOther = pPresent;
				MemObjSetType(&sPresent,MEMOBJ_HASHMAP);
			}
		}
		if( (sPresent.iFlags & MEMOBJ_HASHMAP)
		 && (pThis->iFlags & (VM_INSTANCE_LAZY_PROXY|VM_INSTANCE_LAZY_GHOST)) == VM_INSTANCE_LAZY_PROXY ){
			/* An initialized lazy PROXY shows the one thing it holds, php's
			 * zend_lazy_object_debug_info: ["instance"] => the real instance. */
			VmLazyRec *pRec = LazyRecOf(pThis->pVm,pThis);
			if( pRec && LazyRecInstance(pRec) ){
				ph7_array_add_strkey_elem(&sPresent,"instance",&pRec->sInst);
			}
		}
		if( (sPresent.iFlags & MEMOBJ_HASHMAP)
		 && (((pThis->iFlags & (VM_INSTANCE_LAZY_PROXY|VM_INSTANCE_LAZY_GHOST)) == VM_INSTANCE_LAZY_PROXY
		      && ((ph7_hashmap *)sPresent.x.pOther)->nEntry > 0)
		  || (!bUserDbg && PH7_ClassInstancePresent(pThis,&sPresent,1))) ){
			ph7_hashmap *pMap = (ph7_hashmap *)sPresent.x.pOther;
			DumpClassInstanceHeader(&(*pOut),pThis,ShowType,pMap->nEntry);
			if( !ShowType ){
				for( i = 0 ; i < nTab ; i++ ){
					SyBlobAppend(&(*pOut)," ",sizeof(char));
				}
				SyBlobAppend(&(*pOut),"(\n",sizeof("(\n")-1);
			}
			rc = PH7_HashmapDumpEntries(&(*pOut),pMap,ShowType,nTab,nDepth,1);
			for( i = 0 ; i < nTab ; i++ ){
				SyBlobAppend(&(*pOut)," ",sizeof(char));
			}
			if( ShowType ){
				SyBlobAppend(&(*pOut),"}",sizeof(char));
			}else{
				SyBlobAppend(&(*pOut),")\n",sizeof(")\n")-1);
			}
			PH7_MemObjRelease(&sPresent);
			pThis->iFlags &= ~VM_INSTANCE_DUMPING;
			return rc;
		}
		PH7_MemObjRelease(&sPresent);
	}
	{
		/* Both var_dump and print_r consult __debugInfo() (PHP behavior);
		 * var_export uses a separate renderer and never reaches here. When the
		 * method is present and returns an array, render that array's entries as
		 * the object body, with the header showing the debug array's count. The
		 * nDepth guard above protects against a __debugInfo returning the object
		 * itself. */
		ph7_class_method *pDbg = PH7_ClassExtractMethod(pThis->pClass,"__debugInfo",sizeof("__debugInfo")-1);
		if( pDbg ){
			ph7_value sResult;
			PH7_MemObjInit(pThis->pVm,&sResult);
			PH7_VmCallMagicMethod(pThis->pVm,pThis,pDbg,&sResult,0,0);
			if( (sResult.iFlags & (MEMOBJ_HASHMAP|MEMOBJ_NULL)) == 0 ){
				/* php: a debug table that is neither an array nor null is the
				 * engine's fatal (zend_std_get_debug_info), not a fallback */
				PH7_MemObjRelease(&sResult);
				pThis->iFlags &= ~VM_INSTANCE_DUMPING;
				PH7_VmFatalError(pThis->pVm,"__debuginfo() must return an array");
				return PH7_VmFatalHalt(pThis->pVm);
			}
			if( sResult.iFlags & MEMOBJ_NULL ){
				/* ...and null is an empty one, which php 8.5 deprecates */
				{
					SyBlob sDep;
					SyBlobInit(&sDep,&pThis->pVm->sAllocator);
					SyBlobFormat(&sDep,"Returning null from %z::__debugInfo() is deprecated, "
						"return an empty array instead",&pThis->pClass->sDisp);
					SyBlobNullAppend(&sDep);
					PH7_VmThrowError(pThis->pVm,0,E_DEPRECATED,(const char *)SyBlobData(&sDep));
					SyBlobRelease(&sDep);
				}
				DumpClassInstanceHeader(&(*pOut),pThis,ShowType,0);
				if( !ShowType ){
					for( i = 0 ; i < nTab ; i++ ){
						SyBlobAppend(&(*pOut)," ",sizeof(char));
					}
					SyBlobAppend(&(*pOut),"(\n",sizeof("(\n")-1);
				}
				for( i = 0 ; i < nTab ; i++ ){
					SyBlobAppend(&(*pOut)," ",sizeof(char));
				}
				if( ShowType ){
					SyBlobAppend(&(*pOut),"}",sizeof(char));
				}else{
					SyBlobAppend(&(*pOut),")\n",sizeof(")\n")-1);
				}
				pThis->iFlags &= ~VM_INSTANCE_DUMPING;
				return SXRET_OK;
			}
			if( sResult.iFlags & MEMOBJ_HASHMAP ){
				ph7_hashmap *pMap = (ph7_hashmap *)sResult.x.pOther;
				/* Header count is the debug array's entry count. */
				DumpClassInstanceHeader(&(*pOut),pThis,ShowType,pMap->nEntry);
				if( !ShowType ){
					for( i = 0 ; i < nTab ; i++ ){
						SyBlobAppend(&(*pOut)," ",sizeof(char));
					}
					SyBlobAppend(&(*pOut),"(\n",sizeof("(\n")-1);
				}
				rc = PH7_HashmapDumpEntries(&(*pOut),pMap,ShowType,nTab,nDepth,1);
				for( i = 0 ; i < nTab ; i++ ){
					SyBlobAppend(&(*pOut)," ",sizeof(char));
				}
				if( ShowType ){
					SyBlobAppend(&(*pOut),"}",sizeof(char));
				}else{
					SyBlobAppend(&(*pOut),")\n",sizeof(")\n")-1);
				}
				PH7_MemObjRelease(&sResult);
				pThis->iFlags &= ~VM_INSTANCE_DUMPING;
				return rc;
			}
			/* Non-array return: behave as if __debugInfo were absent. */
			PH7_MemObjRelease(&sResult);
		}
	}
	{
		/* var_dump's header needs the property count up front, so pre-count the
		 * non-static/non-constant attributes (matching the dump loop below).
		 * An UNINITIALIZED typed property is still LISTED by var_dump — with php's
		 * `uninitialized(T)` marker in place of a value — but it does not COUNT,
		 * which is how php's `object(C)#1 (0) { ["a"]=> uninitialized(int) }`
		 * reads. */
		sxu32 nProp = 0;
		if( ShowType ){
			SyHashResetLoopCursor(&pThis->hAttr);
			while((pEntry = SyHashGetNextEntry(&pThis->hAttr)) != 0){
				VmClassAttr *pVmAttr = (VmClassAttr *)pEntry->pUserData;
				if( !PH7_ATTR_UNPRESENTED(pVmAttr)
				 && (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_HOOK_VIRTUAL) == 0
				 && !PH7_ClassAttrUninitialized(pVmAttr) ){
					nProp++;
				}
			}
		}
		DumpClassInstanceHeader(&(*pOut),pThis,ShowType,nProp);
	}
	if( !ShowType ){
		/* print_r body opener: '(' at the container indent */
		for( i = 0 ; i < nTab ; i++ ){
			SyBlobAppend(&(*pOut)," ",sizeof(char));
		}
		SyBlobAppend(&(*pOut),"(\n",sizeof("(\n")-1);
	}
	/* Dump object attributes (php 8.4: VIRTUAL hooked properties have no
	 * backing store — excluded from var_dump/print_r) */
	SyHashResetLoopCursor(&pThis->hAttr);
	while((pEntry = SyHashGetNextEntry(&pThis->hAttr)) != 0){
		VmClassAttr *pVmAttr = (VmClassAttr *)pEntry->pUserData;
		if( !PH7_ATTR_UNPRESENTED(pVmAttr)
		 && (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_HOOK_VIRTUAL) == 0 ){
			if( PH7_ClassAttrUninitialized(pVmAttr) ){
				/* var_dump names the property and prints php's marker in place of
				 * the value it has not got; print_r has no such marker and leaves
				 * the property out entirely. */
				if( ShowType ){
					char zType[192];
					const char *zText = VmHintTextResolved(pThis->pVm,&pVmAttr->pAttr->sTypeName,
						VmHintScopeDeclared(pVmAttr->pAttr->pDeclClass),
						zType,sizeof(zType));
					for( i = 0 ; i < nTab + 2 ; i++ ){
						SyBlobAppend(&(*pOut)," ",sizeof(char));
					}
					OoDumpPropKey(&(*pOut),pThis,pVmAttr->pAttr,TRUE);
					SyBlobAppend(&(*pOut),"\n",sizeof(char));
					for( i = 0 ; i < nTab + 2 ; i++ ){
						SyBlobAppend(&(*pOut)," ",sizeof(char));
					}
					SyBlobFormat(&(*pOut),"uninitialized(%s)\n",zText);
				}
				continue;
			}
			/* Dump non-static/constant attribute only */
			pValue = ExtractClassAttrValue(pThis->pVm,pVmAttr);
			if( pValue == 0 ){
				continue;
			}
			if( ShowType ){
				/* var_dump prop: `["x"(:…)]=>` at nTab+2, the value on the next
				 * line at the same indent (php). */
				for( i = 0 ; i < nTab + 2 ; i++ ){
					SyBlobAppend(&(*pOut)," ",sizeof(char));
				}
				OoDumpPropKey(&(*pOut),pThis,pVmAttr->pAttr,TRUE);
				SyBlobAppend(&(*pOut),"\n",sizeof(char));
				rc = PH7_MemObjDump(&(*pOut),pValue,TRUE,nTab+2,nDepth,
					PH7_ClassAttrIsRef(pThis,pVmAttr));
				if( rc == SXERR_LIMIT ){
					break;
				}
			}else{
				/* print_r prop: `[x(:…)] => value` at nTab+4; container values
				 * render their block at nTab+8 followed by php's blank line. */
				for( i = 0 ; i < nTab + 4 ; i++ ){
					SyBlobAppend(&(*pOut)," ",sizeof(char));
				}
				OoDumpPropKey(&(*pOut),pThis,pVmAttr->pAttr,FALSE);
				if( (pValue->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ))
				 && (pValue->iFlags & MEMOBJ_NULL) == 0 ){
					rc = PH7_MemObjDump(&(*pOut),pValue,FALSE,nTab+8,nDepth,0);
					SyBlobAppend(&(*pOut),"\n",sizeof(char));
					if( rc == SXERR_LIMIT ){
						break;
					}
				}else{
					PH7_MemObjPrintRInline(&(*pOut),pValue);
					SyBlobAppend(&(*pOut),"\n",sizeof(char));
				}
			}
		}
	}
	for( i = 0 ; i < nTab ; i++ ){
		SyBlobAppend(&(*pOut)," ",sizeof(char));
	}
	if( ShowType ){
		SyBlobAppend(&(*pOut),"}",sizeof(char));
	}else{
		SyBlobAppend(&(*pOut),")\n",sizeof(")\n")-1);
	}
	pThis->iFlags &= ~VM_INSTANCE_DUMPING;
	return rc;
}
/*
 * Call a magic method [i.e: __toString(),__toBool(),__Invoke()...]
 * Return SXRET_OK on successfull call. Any other return value indicates failure.
 * Notes on magic methods.
 * According to the PHP language reference manual.
 *  The function names __construct(), __destruct(), __call(), __callStatic()
 *  __get(),  __toString(), __invoke(), __clone() are magical in PHP classes.
 * You cannot have functions with these names in any of your classes unless
 * you want the magic functionality associated with them.
 * Example of magical methods:
 * __toString()
 *  The __toString() method allows a class to decide how it will react when it is treated like
 *  a string. For example, what echo $obj; will print. This method must return a string.
 *  Example #2 Simple example
 * <?php
 * // Declare a simple class
 * class TestClass
 * {
 *   public $foo;
 *
 *   public function __construct($foo)
 *   {
 *       $this->foo = $foo;
 *   }
 *
 *   public function __toString()
 *   {
 *       return $this->foo;
 *   }
 * }
 * $class = new TestClass('Hello');
 * echo $class;
 * ?>
 * The above example will output:
 *  Hello
 *
 * Note that PH7 does not support all the magical method and introudces __toFloat(),__toInt()
 * which have the same behaviour as __toString() but for float and integer types
 * respectively.
 * Refer to the official documentation for more information.
 */
PH7_PRIVATE sxi32 PH7_ClassInstanceCallMagicMethod(
	ph7_vm *pVm,               /* VM that own all this stuff */
	ph7_class *pClass,         /* Target class */
	ph7_class_instance *pThis, /* Target object */
	const char *zMethod,       /* Magic method name [i.e: __toString()]*/
	sxu32 nByte,               /* zMethod length*/
	const SyString *pAttrName, /* Attribute name */
	ph7_value *pResult         /* OUT: magic method return value. NULL to discard */
	)
{
	ph7_value *apArg[2] = { 0 , 0 };
	ph7_class_method *pMeth;
	ph7_value sAttr; /* cc warning */
	sxi32 rc;
	int nArg;
	int bMagicGet = nByte == sizeof("__get")-1 && SyMemcmp(zMethod,"__get",nByte) == 0;
	int bMagicIsset = nByte == sizeof("__isset")-1 && SyMemcmp(zMethod,"__isset",nByte) == 0;
	if( (bMagicGet || bMagicIsset) && pAttrName
	 && PH7_ClassNativePropOwns(pThis,pAttrName) ){
		/* php's read_property / has_property handler for a name the class's own
		 * table carries: it answers before the standard path ever looks for a
		 * magic accessor, so a subclass's `__get` does not shadow ext/dom's
		 * surface. The read-modify-write and `??=` rails reach the handler here;
		 * the member opcode's own read gate asks it a step earlier. */
		PH7_NativePropCtx sNat;
		ph7_value sNatVal;
		PH7_MemObjInit(pVm,&sNatVal);
		if( PH7_ClassNativePropAsk(pThis,&sNat,
				bMagicIsset ? PH7_NATIVE_PROP_ISSET : PH7_NATIVE_PROP_READ,pAttrName,&sNatVal) ){
			if( sNat.zThrowClass ){
				VmBoundaryPark(pVm,VmThrowFixedErrorCode(pVm,sNat.zThrowClass,
					sNat.iThrowCode,sNat.zThrowMsg));
			}else if( pResult ){
				PH7_MemObjStore(&sNatVal,pResult);
			}
			PH7_MemObjRelease(&sNatVal);
			return SXRET_OK;
		}
		PH7_MemObjRelease(&sNatVal);
	}
	/* Make sure the magic method is available */
	pMeth = PH7_ClassExtractMethod(&(*pClass),zMethod,nByte);
	if( pMeth == 0 ){
		/* No such method,return immediately */
		return SXERR_NOTFOUND;
	}
	nArg = 0;
	/* Copy arguments */
	if( pAttrName ){
		PH7_MemObjInitFromString(pVm,&sAttr,pAttrName);
		sAttr.nIdx = SXU32_HIGH; /* Mark as constant */
		apArg[0] = &sAttr;
		nArg = 1;
	}
	/* Call the magic method now */
	rc = PH7_VmCallMagicMethod(pVm,&(*pThis),pMeth,pResult,nArg,apArg);
	/* Clean up */
	if( pAttrName ){
		PH7_MemObjRelease(&sAttr);
	}
	return rc;
}
/*
 * Extract the value of a class instance [i.e: Object in the PHP jargon].
 * This function is simply a wrapper on ExtractClassAttrValue().
 */
PH7_PRIVATE ph7_value * PH7_ClassInstanceExtractAttrValue(ph7_class_instance *pThis,VmClassAttr *pAttr)
{
   /* Extract the attribute value */
	ph7_value *pValue;
	pValue = ExtractClassAttrValue(pThis->pVm,pAttr);
	return pValue;
}
/*
 * Convert a class instance [i.e: Object in the PHP jargon] into a hashmap [i.e: array in the PHP jargon].
 * Return SXRET_OK on success. Any other value indicates failure.
 * Note on object conversion to array:
 *  Acccording to the PHP language reference manual
 *  If an object is converted to an array, the result is an array whose elements are the object's properties.
 *  The keys are the member variable names.
 *
 *  The following example:
 *  class Test {
 *   public $A = 25<<1;  // 50
 *	 public $c = rand_str(3);   // Random string of length 3
 *	 public $d = rand() & 1023; // Random number between 0..1023
 *  }
 *  var_dump((array) new Test());
 *	Will output:
 *  array(3) {
 *   [A] =>
 *      int(50)
 *   [c] =>
 *     string(3 'aps')
 *   [d] =>
 *     int(991)
 *  }
 * You have noticed that PH7 allow class attributes [i.e: $a,$c,$d in the example above]
 * have any complex expression (even function calls/Annonymous functions) as their default
 * value unlike the standard PHP engine.
 * This is a very powerful feature that you have to look at.
 */
PH7_PRIVATE sxi32 PH7_ClassInstanceToHashmap(ph7_class_instance *pThis,ph7_hashmap *pMap)
{
	/* The cast initializes no lazy object (php reads the table as it stands), but
	 * an initialized proxy's table is its real instance's. */
	pThis = PH7_ClassInstanceLazyTarget(pThis->pVm,pThis);
	{
		/* php's get_properties handler, which is what the (array) cast reads: a
		 * DateTime casts to date/timezone_type/timezone, not to the hidden slots
		 * holding its timestamp. A class whose hook answers only the DEBUG surface
		 * (WeakReference) fills nothing here, and that EMPTY answer is php's — the
		 * hook is authoritative, so there is no falling back to the slot walk. It
		 * used to fall back when the hook filled nothing, which was invisible while
		 * every hooked class also had no visible property: an ArrayObject SUBCLASS
		 * with an empty storage would have cast to its own `p` where php casts to
		 * the (empty) storage. */
		ph7_value sPresent;
		PH7_MemObjInit(pThis->pVm,&sPresent);
		sPresent.x.pOther = pMap;
		MemObjSetType(&sPresent,MEMOBJ_HASHMAP);
		if( PH7_ClassInstancePresent(pThis,&sPresent,0) ){
			/* The map IS the destination; do not release the carrier's hashmap. */
			sPresent.x.pOther = 0;
			sPresent.iFlags = MEMOBJ_NULL;
			return SXRET_OK;
		}
		sPresent.x.pOther = 0;
		sPresent.iFlags = MEMOBJ_NULL;
		PH7_MemObjRelease(&sPresent);
	}
	return PH7_ClassInstanceToHashmapRaw(pThis,pMap);
}
/*
 * Is this property NOT THERE YET?
 *
 * php 7.4's typed properties have a third state beside "holds a value" and "does not
 * exist": a typed property with no default is UNINITIALIZED at `new`, reading it is an
 * Error rather than a null, and every surface that presents an object's properties
 * leaves it out — get_object_vars(), get_mangled_object_vars(), the (array) cast,
 * foreach, json_encode(), serialize(), print_r() and var_export(). var_dump() is the one
 * exception and only half of one: it NAMES the property and prints `uninitialized(T)`
 * where the value would be, and does not count it in the header.
 *
 * The state is already tracked (it is what makes the read throw); this asks it by name
 * so the eight surfaces agree. VM_CLASS_ATTR_UNINIT doubles as the readonly write-once
 * latch, which wants the same answer: a readonly property must be typed and cannot have
 * a default, so before its first write php calls it uninitialized too.
 */
PH7_PRIVATE int PH7_ClassAttrUninitialized(VmClassAttr *pVmAttr)
{
	return pVmAttr != 0 && (pVmAttr->iState & VM_CLASS_ATTR_UNINIT) != 0;
}
/*
 * The same question asked by the four surfaces that read through a php 8.4 `get` HOOK —
 * get_object_vars(), json_encode(), foreach and var_export().
 *
 * A hooked property's value is whatever its hook answers, so an empty backing slot is
 * not an absence there: a VIRTUAL property has no slot at all and still has a value
 * (php lists `virt` in all four), and a BACKED one whose hook reads its own slot raises
 * the uninitialized Error from inside the hook — which is php's answer for these four
 * and not something to pre-empt by skipping the property. Only a property with no `get`
 * at all is absent.
 */
PH7_PRIVATE int PH7_ClassAttrUninitializedForRead(VmClassAttr *pVmAttr)
{
	return PH7_ClassAttrUninitialized(pVmAttr)
		&& (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_HOOK_GET) == 0;
}
/*
 * The SLOT walk under the cast above, with php's get_properties handler left out:
 * the instance's own property table, mangled, and nothing else.
 *
 * This is what `get_mangled_object_vars()` answers — php asks the same handler with a
 * different PURPOSE there, and every class here that has a handler answers the raw
 * table for it: `get_mangled_object_vars(new ArrayObject([1,2]))` is the EMPTY array
 * where the cast is `[1,2]`, and a DateTime's is empty where the cast has three keys.
 * Since PHL's engine slots are hidden (and php's equivalents live outside the property
 * table entirely), dropping the handler is the whole difference.
 */
static sxi32 ClassInstanceToHashmapRaw(ph7_class_instance *pThis,ph7_hashmap *pMap,int bOwnOnly)
{
	SyHashEntry *pEntry;
	VmClassAttr *pAttr;
	ph7_value *pValue;
	ph7_value sName;
	/* Reset the loop cursor */
	SyHashResetLoopCursor(&pThis->hAttr);
	PH7_MemObjInitFromString(pThis->pVm,&sName,0);
	while((pEntry = SyHashGetNextEntry(&pThis->hAttr)) != 0 ){
		/* Point to the current attribute */
		pAttr = (VmClassAttr *)pEntry->pUserData;
		if( !PH7_ClassInstanceAttrPresented(pAttr) ){
			/* Not part of the raw table: a class-level member, a typed property
			 * never written, or a php 8.4 VIRTUAL hooked one. */
			continue;
		}
		if( bOwnOnly && (pAttr->pAttr->iFlags & (PH7_CLASS_ATTR_NATIVE_SET
			|PH7_CLASS_ATTR_NATIVE_VIRTUAL|PH7_CLASS_ATTR_NATIVE_LAZY)) ){
			/* The STATE of a native class whose state happens to be public
			 * (DateInterval's ten, DatePeriod's seven): the caller is building the
			 * shape those belong to, and wants only what the OBJECT added to it. */
			continue;
		}
		/* Extract attribute value */
		pValue = ExtractClassAttrValue(pThis->pVm,pAttr);
		if( pValue ){
			PH7_ClassInstanceAttrKey(pThis,pAttr,&sName);
			/* Perform the insertion. An OWN-props walk laid beside a shape the
			 * caller already built ADDS rather than updates: php's
			 * add_common_properties is a zend_hash_add, so a subclass property
			 * named like one of the internal keys loses to the internal value
			 * there (`class S extends DateTime { public $date; }` serializes the
			 * DATE). */
			if( bOwnOnly ){
				ph7_hashmap_node *pDup = 0;
				if( PH7_HashmapLookup(pMap,&sName,&pDup) == SXRET_OK ){
					SyBlobReset(&sName.sBlob);
					continue;
				}
			}
			if( PH7_ClassAttrIsRef(pThis,pAttr) ){
				/* php hands out the property's own REFERENCE, not a copy of what it
				 * holds: `$v = (array)$o; $v['p'] = 9;` reaches the object when `p` is
				 * a reference, and `var_dump()` marks the element `&` in both places.
				 * Only a property that IS one -- something else names its slot -- and
				 * never the ordinary copy every other element still takes. */
				PH7_HashmapInsertByRef(pMap,&sName,pAttr->nIdx);
			}else{
				PH7_HashmapInsert(pMap,&sName,pValue);
			}
			/* Reset the string cursor */
			SyBlobReset(&sName.sBlob);
		}
	}
	PH7_MemObjRelease(&sName);
	return SXRET_OK;
}
PH7_PRIVATE sxi32 PH7_ClassInstanceToHashmapRaw(ph7_class_instance *pThis,ph7_hashmap *pMap)
{
	return ClassInstanceToHashmapRaw(pThis,pMap,0);
}
/*
 * The same walk, restricted to what the OBJECT added: a native class's own public
 * STATE is left out, so a subclass's properties can be laid beside the shape that
 * state builds rather than inside it. php's add_common_properties.
 */
PH7_PRIVATE sxi32 PH7_ClassInstanceOwnPropsToHashmap(ph7_class_instance *pThis,ph7_hashmap *pMap)
{
	return ClassInstanceToHashmapRaw(pThis,pMap,1);
}
/*
 * Iterate throw class attributes and invoke the given callback [i.e: xWalk()] for each
 * retrieved attribute.
 * Note that argument are passed to the callback by copy. That is,any modification to
 * the attribute value in the callback body will not alter the real attribute value.
 * If the callback wishes to abort processing [i.e: it's invocation] it must return
 * a value different from PH7_OK.
 * Refer to [ph7_object_walk()] for more information.
 */
PH7_PRIVATE sxi32 PH7_ClassInstanceWalk(
	ph7_class_instance *pThis, /* Target object */
	int (*xWalk)(const char *,ph7_value *,void *), /* Walker callback */
	void *pUserData /* Last argument to xWalk() */
	)
{
	SyHashEntry *pEntry; /* Hash entry */
	VmClassAttr *pAttr;  /* Pointer to the attribute */
	ph7_value *pValue;   /* Attribute value */
	ph7_value sValue;    /* Copy of the attribute value */
	int rc;
	/* Reset the loop cursor */
	SyHashResetLoopCursor(&pThis->hAttr);
	PH7_MemObjInit(pThis->pVm,&sValue);
	/* Start the walk process */
	while((pEntry = SyHashGetNextEntry(&pThis->hAttr)) != 0 ){
		/* Point to the current attribute */
		pAttr = (VmClassAttr *)pEntry->pUserData;
		if( PH7_ATTR_UNPRESENTED(pAttr) ){
			/* Class-level members are not part of the object (php) */
			continue;
		}
		if( PH7_ClassAttrUninitialized(pAttr) ){
			continue; /* typed, never written: not there yet (php) */
		}
		/* Extract attribute value */
		pValue = ExtractClassAttrValue(pThis->pVm,pAttr);
		if( pValue ){
			PH7_MemObjLoad(pValue,&sValue);
			/* Invoke the supplied callback */
			rc =  xWalk(SyStringData(&pAttr->pAttr->sName),&sValue,pUserData);
			PH7_MemObjRelease(&sValue);
			if( rc != PH7_OK){
				/* User callback request an operation abort */
				return SXERR_ABORT;
			}
		}
	}
	/* All done */
	return SXRET_OK;
}
/*
 * The instance's attribute entry for a property name, INCLUDING the empty one.
 *
 * SyHashGet answers 0 for a zero-length key engine-wide, so a property named ""
 * — php's own `s:0:""` payload builds one, and every surface that walks hAttr
 * shows it — can only be found by walking the list. Used by the presentation
 * surfaces that snapshot names and re-look-up each one before reading it (a PHP
 * 8.4 get hook may unset a property mid-walk), where the plain hash probe would
 * silently drop it from the output while var_dump, which walks directly, showed
 * it. The walk uses the hash's embedded loop cursor, so it must not run inside
 * another walk of the SAME table — the callers below re-enter only through the
 * hook dispatch, which happens after this returns.
 */
PH7_PRIVATE SyHashEntry * PH7_ClassInstanceAttrEntry(ph7_class_instance *pThis,const char *zName,sxu32 nName)
{
	SyHashEntry *pEntry;
	if( nName > 0 ){
		return SyHashGet(&pThis->hAttr,(const void *)zName,nName);
	}
	SyHashResetLoopCursor(&pThis->hAttr);
	while( (pEntry = SyHashGetNextEntry(&pThis->hAttr)) != 0 ){
		if( pEntry->nKeyLen == 0 ){
			return pEntry;
		}
	}
	return 0;
}
/*
 * Extract a class atrribute value.
 * Return a pointer to the attribute value on success. Otherwise NULL.
 * Note:
 *  Access to static and constant attribute is not allowed. That is,the function
 *  will return NULL in case someone (host-application code) try to extract
 *  a static/constant attribute.
 */
PH7_PRIVATE ph7_value * PH7_ClassInstanceFetchAttr(ph7_class_instance *pThis,const SyString *pName)
{
	SyHashEntry *pEntry;
	VmClassAttr *pAttr;
	/* Query the attribute hashtable */
	pEntry = SyHashGet(&pThis->hAttr,(const void *)pName->zString,pName->nByte);
	if( pEntry == 0 ){
		/* No such attribute */
		return 0;
	}
	/* Point to the class atrribute */
	pAttr = (VmClassAttr *)pEntry->pUserData;
	/* Check if we are dealing with a static/constant attribute */
	if( pAttr->pAttr->iFlags & (PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_STATIC) ){
		/* Access is forbidden */
		return 0;
	}
	/* Return the attribute value */
	return ExtractClassAttrValue(pThis->pVm,pAttr);
}
/*
 * Does a WRITE through `$obj[k]` land on this class's storage? php answers with
 * the class's read_dimension handler: an internal class whose own handler hands
 * back the real element supports indirect modification, while everything routed
 * through zend_std_read_dimension — every userland ArrayAccess, and the SPL
 * classes that keep the standard handler (SplFixedArray, the SplDoublyLinkedList
 * family, SplObjectStorage) — gets a TEMPORARY back, so the write is lost and php
 * says so. The engine cannot tell those apart from the interface alone: both
 * implement ArrayAccess.
 *
 * PHL's equivalent evidence is the offsetGet that ANSWERS: the native one on a
 * class carrying PH7_CLASS_DIM_WRITABLE means the storage is reachable, and a
 * userland OVERRIDE of it means it is not — which is php's own rule for an
 * ArrayObject subclass (spl_array_read_dimension steps aside for a declared
 * offsetGet). A `&offsetGet` return is php's other yes: it hands back a reference,
 * so the write reaches whatever it aliases.
 */
PH7_PRIVATE int PH7_VmDimFetchWritable(ph7_class *pClass)
{
	ph7_class_method *pGet;
	ph7_class *pCur;
	if( pClass == 0 ){
		return FALSE;
	}
	pGet = PH7_ClassExtractMethod(pClass,"offsetGet",sizeof("offsetGet")-1);
	if( pGet == 0 ){
		return FALSE;
	}
	if( pGet->sFunc.iFlags & VM_FUNC_REF_RETURN ){
		return TRUE;
	}
	if( (pGet->sFunc.iFlags & VM_FUNC_NATIVE) == 0 ){
		return FALSE;
	}
	for( pCur = pClass ; pCur ; pCur = pCur->pBase ){
		if( pCur->iFlags & PH7_CLASS_DIM_WRITABLE ){
			return TRUE;
		}
	}
	return FALSE;
}
/*
 * The three accessors a VM_FUNC_NATIVE method body uses to reach its receiver.
 *
 * A native method is dispatched down the host-function path, so it is handed the
 * plain (ph7_context*, argc, argv) of any builtin — the receiver rides on the
 * context instead of occupying an argument slot. That is the whole point: the C
 * routine that used to be a global `__prefix_verb($target, ...)` thunk taking its
 * target explicitly becomes a method whose target is $this.
 */
/*
 * The receiver, or NULL when the method was called statically (and always NULL in
 * a plain host function). Borrowed: the operand stack holds the reference for the
 * duration of the call, so the body must not unref it.
 */
PH7_PRIVATE ph7_class_instance * PH7_ContextThis(ph7_context *pCtx)
{
	return pCtx->pThis;
}
/*
 * The class the call was made THROUGH — php's late-static-binding target, so an
 * inherited native method sees the SUBCLASS here, not the class that declared it.
 * NULL in a plain host function.
 */
PH7_PRIVATE ph7_class * PH7_ContextCalledClass(ph7_context *pCtx)
{
	return pCtx->pCalledClass;
}
/*
 * The receiver as a ph7_value, so the body can use the ordinary object helpers
 * (ph7_object_fetch_attr, ph7_value_is_object, ph7_result_value, ...) instead of
 * reaching into ph7_class_instance. NULL when there is no receiver.
 *
 * The view ALIASES the instance without bumping its refcount: it lives exactly as
 * long as the call, during which the caller's reference is already keeping the
 * object alive, and VmReleaseCallContext drops the alias without unreffing. Handing
 * it to ph7_result_value() is safe — that copies through PH7_MemObjStore, which
 * takes its own reference.
 */
PH7_PRIVATE ph7_value * PH7_ContextThisValue(ph7_context *pCtx)
{
	if( pCtx->pThis == 0 ){
		return 0;
	}
	if( !pCtx->bThisInit ){
		PH7_MemObjInit(pCtx->pVm,&pCtx->sThis);
		pCtx->sThis.x.pOther = pCtx->pThis;
		pCtx->sThis.iFlags = MEMOBJ_OBJ;
		pCtx->sThis.nIdx = SXU32_HIGH;
		pCtx->bThisInit = 1;
	}
	return &pCtx->sThis;
}

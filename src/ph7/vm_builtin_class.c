/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
PH7_PRIVATE int vm_builtin_get_class(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class *pClass;
	SyString *pName;
	if( nArg < 1 ){
		/* php reads the EXECUTED scope, the class the running code was written in --
		 * not the late-static-bound one: a parent's method answers the parent from a
		 * child instance. With no scope at all it is an Error, never FALSE. */
		pClass = PH7_VmCallerScope(pCtx->pVm);
		if( pClass == 0 ){
			return PH7_VmThrowException(pCtx,"Error",
				"get_class() without arguments must be called from within a class");
		}
		/* php 8.3 deprecated the spelling, and warns only once a scope is found */
		PH7_VmThrowError(pCtx->pVm,0,E_DEPRECATED,"Calling get_class() without arguments is deprecated");
		pName = &pClass->sName;
		ph7_result_string(pCtx,pName->zString,(int)pName->nByte);
	}else{
		/* Extract the target class */
		pClass = PH7_VmExtractClassFromValue(pCtx->pVm,apArg[0]);
		if( pClass ){
			pName = &pClass->sName;
			/* Return the class name */
			ph7_result_string(pCtx,pName->zString,(int)pName->nByte);
		}else{
			/* Not a class instance,return FALSE */
			ph7_result_bool(pCtx,0);
		}
	}
	return PH7_OK;
}
/*
 * string get_parent_class([object $object = NULL ] )
 *   Returns the name of the parent class of an object
 * Parameters
 *  object
 *   The tested object. This parameter may be omitted when inside a class.
 * Return
 *  The name of the parent class of which object is an instance.
 *  Returns FALSE if object is not an object or if the object does
 *  not have a parent.
 *  If object is omitted when inside a class, the name of that class is returned.
 */
PH7_PRIVATE int vm_builtin_get_parent_class(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class *pClass;
	SyString *pName;
	if( nArg < 1 ){
		/* The executed scope's parent, as get_class() reads it; FALSE outside a class.
		 * php 8.3 deprecated the spelling, and warns before it looks, scope or not. */
		PH7_VmThrowError(pCtx->pVm,0,E_DEPRECATED,"Calling get_parent_class() without arguments is deprecated");
		pClass = PH7_VmCallerScope(pCtx->pVm);
		if( pClass && pClass->pBase ){
			/* Point to the class name */
			pName = &pClass->pBase->sName;
			ph7_result_string(pCtx,pName->zString,(int)pName->nByte);
		}else{
			/* Not inside class,return FALSE */
			ph7_result_bool(pCtx,0);
		}
	}else{
		/* Extract the target class */
		pClass = PH7_VmExtractClassFromValue(pCtx->pVm,apArg[0]);
		if( pClass == 0 ){
			/* php's Z_PARAM_OBJ_OR_CLASS_NAME: anything that is not an object or the
			 * name of a class -- an int, null, '' or a typo -- is one TypeError in
			 * either file mode, never FALSE. Its row in vm_arg_check.c is marked `~`
			 * so the declared `object|string` screen stands aside for this one. */
			char zGiven[64];
			return PH7_VmThrowException(pCtx,"TypeError",
				"get_parent_class(): Argument #1 ($object_or_class) must be an object "
				"or a valid class name, %s given",VmValueGivenName(apArg[0],zGiven,sizeof(zGiven)));
		}
		if( pClass->pBase ){
			pName = &pClass->pBase->sName;
			/* Return the parent class name */
			ph7_result_string(pCtx,pName->zString,(int)pName->nByte);
		}else{
			/* Object does not have a parent class */
			ph7_result_bool(pCtx,0);
		}
	}
	return PH7_OK;
}
/*
 * string get_called_class(void)
 *   Gets the name of the class the static method is called in.
 * Parameters
 *  None.
 * Return
 *  Returns the class name. Throws Error if called from outside a class.
 */
PH7_PRIVATE int vm_builtin_get_called_class(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class *pClass;
	/* Check if we are inside a class [i.e: a method call] */
	pClass = PH7_VmPeekTopClass(pCtx->pVm);
	if( pClass ){
		SyString *pName;
		/* Point to the class name */
		pName = &pClass->sName;
		ph7_result_string(pCtx,pName->zString,(int)pName->nByte);
	}else{
		SXUNUSED(nArg); /* cc warning */
		SXUNUSED(apArg);
		/* php refuses rather than answering FALSE */
		return PH7_VmThrowException(pCtx,"Error","get_called_class() must be called from within a class");
	}
	return PH7_OK;
}
/*
 * Extract a ph7_class from the given ph7_value.
 * The given value must be of type object [i.e: class instance] or
 * string which hold the class name.
 */
PH7_PRIVATE ph7_class * PH7_VmExtractClassFromValue(ph7_vm *pVm,ph7_value *pArg)
{
	ph7_class *pClass = 0;
	if( ph7_value_is_object(pArg) ){
		/* Class instance already loaded,no need to perform a lookup */
		pClass = ((ph7_class_instance *)pArg->x.pOther)->pClass;
	}else if( ph7_value_is_string(pArg) ){
		const char *zClass;
		int nLen;
		/* Extract class name */
		zClass = ph7_value_to_string(pArg,&nLen);
		/* A leading '\' (the global-namespace anchor) is stripped by
		 * PH7_VmExtractClass itself now (PH7_VmClassNameAnchor), so do not
		 * strip here too — a second strip would wrongly resolve "\\Foo". */
		if( nLen > 0 ){
			/* Resolve through PH7_VmExtractClass so a class named by STRING is
			 * autoloaded on a miss — php autoloads the class of a [class,method]
			 * callable (is_callable/array_map/call_user_func), and of the class
			 * argument to method_exists()/property_exists(). iLoadable=FALSE keeps
			 * abstract classes and interfaces (a static method on an abstract class
			 * is a valid callable). */
			pClass = PH7_VmExtractClass(pVm,zClass,(sxu32)nLen,FALSE,0);
		}
	}
	return pClass;
}
/*
 * php's screen for a `$object_or_class` its ZPP takes as a bare zval: anything that
 * is neither an object nor a string is one TypeError naming the type given, in
 * either file mode. method_exists() and property_exists() spell it in their C
 * bodies, the three relation functions through Z_PARAM_OBJ_OR_STR; none of them
 * DECLARES the type, which is why their aBuiltinSig[] rows leave it bare and the
 * screen lives here. Answers the throw's status when it refused, PH7_OK otherwise.
 */
static sxi32 VmObjectOrClassScreen(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	if( nArg > 0
	 && (apArg[0]->iFlags & (MEMOBJ_STRING|MEMOBJ_OBJ)) != 0
	 && (apArg[0]->iFlags & MEMOBJ_NULL) == 0 ){
		return PH7_OK;
	}
	return PH7_VmThrowException(pCtx,"TypeError",
		"%s(): Argument #1 ($object_or_class) must be of type object|string, %s given",
		ph7_function_name(pCtx),
		nArg > 0 ? VmValueGivenName(apArg[0],zGiven,sizeof(zGiven)) : "no value");
}
/*
 * bool property_exists(mixed $class,string $property)
 *   Checks if the object or class has a property.
 * Parameters
 *  class
 *   The class name or an object of the class to test for
 * property
 *  The name of the property
 * Return
 *   Returns TRUE if the property exists,FALSE otherwise.
 */
PH7_PRIVATE int vm_builtin_property_exists(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 0; /* Assume attribute does not exists */
	if( nArg > 1 ){
		ph7_class *pClass;
		sxi32 rc = VmObjectOrClassScreen(pCtx,nArg,apArg);
		if( rc != PH7_OK ){
			return rc;
		}
		if( (apArg[0]->iFlags & MEMOBJ_OBJ)
		 && PH7_VmIsIncompleteClass(pCtx->pVm,((ph7_class_instance *)apArg[0]->x.pOther)->pClass) ){
			/* An incomplete OBJECT: php's has_property probe is the access warning
			 * (qualified with this builtin's own name) answering false. The class
			 * asked about by NAME stays an ordinary lookup. */
			SyBlob sIncMsg;
			SyBlobInit(&sIncMsg,&pCtx->pVm->sAllocator);
			PH7_VmIncompleteMsg(pCtx->pVm,(ph7_class_instance *)apArg[0]->x.pOther,
				"access a property",&sIncMsg);
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"%.*s",
				(int)SyBlobLength(&sIncMsg),(const char *)SyBlobData(&sIncMsg));
			SyBlobRelease(&sIncMsg);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		pClass = PH7_VmExtractClassFromValue(pCtx->pVm,apArg[0]);
		if( pClass ){
			const char *zName;
			int nLen;
			/* Extract attribute name */
			zName = ph7_value_to_string(apArg[1],&nLen);
			if( nLen >= 0 ){   /* "" is a name an object can carry */
				/* php looks in ce->properties_info and NOWHERE else: a METHOD of this
				 * name is not a property (`property_exists('C','someMethod')` is false),
				 * and neither is a class CONSTANT. PHL searched the method table too and
				 * answered true for both. */
				SyHashEntry *pAttrE = SyHashGet(&pClass->hAttr,(const void *)zName,(sxu32)nLen);
				ph7_class_attr *pAttr = pAttrE ? (ph7_class_attr *)pAttrE->pUserData : 0;
				if( pAttr && PH7_ATTR_UNDECLARED_LAZY(pAttr)
				 && (apArg[0]->iFlags & MEMOBJ_OBJ) ){
					/* A property php does not declare (DateInterval's ten, an
					 * ON-DEMAND one) is on the objects that hold it and on no other:
					 * the class table cannot be what answers here. */
					ph7_class_instance *pThis = (ph7_class_instance *)apArg[0]->x.pOther;
					if( pThis == 0
					 || SyHashGet(&pThis->hAttr,(const void *)zName,(sxu32)nLen) == 0 ){
						pAttr = 0;
					}
				}else if( pAttr && PH7_ATTR_UNDECLARED_LAZY(pAttr) ){
					pAttr = 0;   /* asked about the CLASS: php declares no such name */
				}
				if( pAttr && (pAttr->iFlags & PH7_CLASS_ATTR_HIDDEN) != 0 ){
					/* A native class's ENGINE SLOT is php's own C struct, not a
					 * declared property: `property_exists($doc, '__res')` is false
					 * under php because no such name is in its properties_info.
					 * They are already hidden from Reflection, var_dump and the
					 * (array) cast; this was the one door that still showed them. */
					pAttr = 0;
				}
				if( pAttr && (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0 ){
					/* A base's PRIVATE property is invisible to the child it was asked
					 * about, php's `property_info->ce == ce` rule: PHL copies one down
					 * onto every child (its own methods read it through $this), so the
					 * table alone said true where php says false. Static or instance,
					 * the rule is the same; protected and public are inherited outright.
					 * A trait's property belongs to the class that COMPOSED it. */
					res = 1;
					if( pAttr->iProtection == PH7_CLASS_PROT_PRIVATE
					 && pAttr->pDeclClass != 0
					 && PH7_VmComposingClass(pClass,pAttr->pDeclClass) != pClass ){
						res = 0;
					}
				}
				/* A DYNAMIC (runtime-added) property lives on the INSTANCE's
				 * attribute table, not the class's — php reports those too
				 * (band A #3b; pre-fix property_exists() was blind to them). */
				if( res == 0 && (apArg[0]->iFlags & MEMOBJ_OBJ) ){
					ph7_class_instance *pThis = (ph7_class_instance *)apArg[0]->x.pOther;
					SyHashEntry *pObjE = pThis
						? SyHashGet(&pThis->hAttr,(const void *)zName,(sxu32)nLen) : 0;
					VmClassAttr *pObjAttr = pObjE ? (VmClassAttr *)pObjE->pUserData : 0;
					/* Only a genuinely DYNAMIC one: every instance carries a slot for every
					 * DECLARED member too, so an unqualified instance lookup answered true
					 * for the base private the class-table rule above had just refused. */
					if( pObjAttr && pObjAttr->pAttr
					 && (pObjAttr->pAttr->iFlags & PH7_CLASS_ATTR_DYNAMIC) ){
						res = 1;
					}else if( pThis && nLen > 0 ){
						/* An object is asked through has_property, in the CALLING scope:
						 * from inside the class that declared it, a base's private is the
						 * object's own property (its mangled slot) -- there unless it is
						 * unset or an uninitialized typed one. */
						SyHashEntry *pScE = PH7_ClassInstanceScopedAttrEntry(pCtx->pVm,pThis,
							zName,(sxu32)nLen,SyHashKey(&pThis->hAttr,(const void *)zName,(sxu32)nLen));
						VmClassAttr *pScAttr = pScE ? (VmClassAttr *)pScE->pUserData : 0;
						if( pScAttr && pScAttr != pObjAttr
						 && (pScAttr->iState & VM_CLASS_ATTR_UNINIT) == 0 ){
							res = 1;
						}
					}
					if( res == 0 && pThis ){
						/* php asks the class's has_property handler here too, which
						 * is what reports a PDORow's COLUMNS -- a name no table
						 * carries and every read answers. Its verdict is the value's
						 * (a column holding SQL NULL reports false), which is what
						 * php's own handler answers to this question. */
						PH7_NativePropCtx sNat;
						SyString sNatName;
						ph7_value sNatVal;
						SyStringInitFromBuf(&sNatName,zName,(sxu32)nLen);
						PH7_MemObjInit(pCtx->pVm,&sNatVal);
						if( PH7_ClassNativePropAsk(pThis,&sNat,PH7_NATIVE_PROP_EXISTS,
								&sNatName,&sNatVal)
						 && sNat.zThrowClass == 0 && ph7_value_to_bool(&sNatVal) ){
							res = 1;
						}
						PH7_MemObjRelease(&sNatVal);
					}
				}
			}
		}
	}
	ph7_result_bool(pCtx,res);
	return PH7_OK;
}
/*
 * bool method_exists(mixed $class,string $method)
 *   Checks if the given method is a class member.
 * Parameters
 *  class
 *   The class name or an object of the class to test for
 * property
 *  The name of the method
 * Return
 *   Returns TRUE if the method exists,FALSE otherwise.
 */
PH7_PRIVATE int vm_builtin_method_exists(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 0; /* Assume method does not exists */
	if( nArg > 1 ){
		ph7_class *pClass;
		sxi32 rc = VmObjectOrClassScreen(pCtx,nArg,apArg);
		if( rc != PH7_OK ){
			return rc;
		}
		if( (apArg[0]->iFlags & MEMOBJ_OBJ)
		 && PH7_VmIsIncompleteClass(pCtx->pVm,((ph7_class_instance *)apArg[0]->x.pOther)->pClass) ){
			/* An incomplete OBJECT consults its method resolution, which the
			 * carrier refuses with php's catchable call Error (probe-verified;
			 * the class asked about by NAME answers false the ordinary way). */
			SyBlob sIncMsg;
			sxi32 rcInc;
			SyBlobInit(&sIncMsg,&pCtx->pVm->sAllocator);
			PH7_VmIncompleteMsg(pCtx->pVm,(ph7_class_instance *)apArg[0]->x.pOther,
				"call a method",&sIncMsg);
			rcInc = PH7_VmThrowException(pCtx,"Error","%.*s",
				(int)SyBlobLength(&sIncMsg),(const char *)SyBlobData(&sIncMsg));
			SyBlobRelease(&sIncMsg);
			return rcInc;
		}
		pClass = PH7_VmExtractClassFromValue(pCtx->pVm,apArg[0]);
		if( pClass ){
			const char *zName;
			int nLen;
			/* Extract method name */
			zName = ph7_value_to_string(apArg[1],&nLen);
			if( nLen > 0 && !PH7_ClassMethodIsHook(zName,(sxu32)nLen) ){
				/* Perform the lookup in the method table (a property hook's hidden
				 * method is no method in php) */
				SyHashEntry *pEntry = SyHashGet(&pClass->hMethod,(const void *)zName,(sxu32)nLen);
				if( pEntry ){
					/* ...and apply php's one visibility rule here (`func->common.scope
					 * == ce`): a PRIVATE method is only a method of the class that
					 * declares it. PHL copies a base's private down so an inherited
					 * public method can still dispatch it, which made
					 * `method_exists('Child','basePrivate')` answer true where php
					 * answers false — the same shape property_exists() had. Nothing
					 * about the CALLING scope enters into it: php answers false for the
					 * child from inside the BASE too. A trait's method belongs to the
					 * class that COMPOSED it. The rule is for a class NAME only: asked
					 * about an OBJECT, php answers for every method in the table. */
					ph7_class_method *pMeth = (ph7_class_method *)pEntry->pUserData;
					res = 1;
					if( (apArg[0]->iFlags & MEMOBJ_OBJ) == 0
					 && pMeth->iProtection == PH7_CLASS_PROT_PRIVATE
					 && PH7_VmMethodScopeName(pCtx->pVm,pClass,pMeth) != pClass ){
						res = 0;
					}
				}else if( apArg[0]->iFlags & MEMOBJ_OBJ ){
					/* an OBJECT is asked through its get_method handler, which a dual
					 * iterator answers for its inner iterator's methods too */
					ph7_class_instance *pIn = 0;
					ph7_class_method *pInMeth = 0;
					SyString sMeth;
					SyStringInitFromBuf(&sMeth,zName,(sxu32)nLen);
					res = PH7_ClassExtractMethod(pClass,"__call",sizeof("__call")-1) == 0
						&& PH7_SplOuterForward(pCtx->pVm,(ph7_class_instance *)apArg[0]->x.pOther,
							&sMeth,&pIn,&pInMeth);   /* a __call answers first, as a trampoline */
				}
			}
		}
	}
	ph7_result_bool(pCtx,res);
	return PH7_OK;
}
/*
 * bool class_exists(string $class_name [, bool $autoload = true ] )
 *   Checks if the class has been defined.
 * Parameters
 *  class_name
 *   The class name. The name is matched in a case-sensitive manner
 *   unlinke the standard PHP engine.
 *  autoload
 *   Whether or not to call __autoload by default.
 * Return
 *   TRUE if class_name is a defined class, FALSE otherwise.
 */
PH7_PRIVATE int vm_builtin_class_exists(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 0; /* Assume class does not exist */
	if( nArg > 0 ){
		SyHashEntry *pEntry = 0;
		const char *zName;
		int nLen;
		int iAutoload = 1; /* Default: autoload enabled */
		sxu32 nName;
		/* Extract given name */
		zName = ph7_value_to_string(apArg[0],&nLen);
		if( nArg >= 2 ){
			iAutoload = ph7_value_to_bool(apArg[1]);
		}
		/* Strip a leading '\' (global-namespace anchor) — this builtin hashes
		 * hClass directly, bypassing PH7_VmExtractClass, so anchor here. */
		nName = (sxu32)nLen;
		PH7_VmClassNameAnchor(&zName,&nName);
		if( nName > 0 ){
			/* Perform a hash lookup first */
			pEntry = PH7_VmClassEntry(pCtx->pVm,zName,nName);
		}
		/* A lone "\" strips to no name, and php hands no name to the autoloader. */
		if( pEntry == 0 && nName > 0 && iAutoload ){
			/* Try autoload, then re-check */
			ph7_class *pClass = PH7_VmTriggerAutoload(pCtx->pVm,zName,nName,FALSE);
			if( pClass ){
				pEntry = PH7_VmClassEntry(pCtx->pVm,zName,nName);
			}
		}
		if( pEntry ){
			/* Walk the collision chain: return TRUE only for concrete or abstract classes,
			 * not for interfaces or traits (matching PHP behavior). */
			ph7_class *pClass = (ph7_class *)pEntry->pUserData;
			while( pClass ){
				if( (pClass->iFlags & (PH7_CLASS_INTERFACE|PH7_CLASS_TRAIT)) == 0 ){
					res = 1;
					break;
				}
				pClass = pClass->pNextName;
			}
		}
	}
	ph7_result_bool(pCtx,res);
	return PH7_OK;
}
/*
 * bool interface_exists(string $class_name [, bool $autoload = true ] )
 *   Checks if the interface has been defined.
 * Parameters
 *  class_name
 *   The class name. The name is matched in a case-sensitive manner
 *   unlinke the standard PHP engine.
 *  autoload
 *   Whether or not to call __autoload by default.
 * Return
 *   TRUE if class_name is a defined class, FALSE otherwise.
 */
PH7_PRIVATE int vm_builtin_interface_exists(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 0; /* Assume interface does not exist */
	if( nArg > 0 ){
		SyHashEntry *pEntry = 0;
		const char *zName;
		int nLen;
		int iAutoload = 1; /* Default: autoload enabled */
		sxu32 nName;
		/* Extract given name */
		zName = ph7_value_to_string(apArg[0],&nLen);
		if( nArg >= 2 ){
			iAutoload = ph7_value_to_bool(apArg[1]);
		}
		/* Strip a leading '\' (global-namespace anchor); this builtin bypasses
		 * PH7_VmExtractClass and hashes hClass directly. */
		nName = (sxu32)nLen;
		PH7_VmClassNameAnchor(&zName,&nName);
		/* Perform a hash lookup */
		if( nName > 0 ){
			pEntry = PH7_VmClassEntry(pCtx->pVm,zName,nName);
		}
		/* A lone "\" strips to no name, and php hands no name to the autoloader. */
		if( pEntry == 0 && nName > 0 && iAutoload ){
			/* Try autoload — pass iLoadable=FALSE so we get interfaces too */
			ph7_class *pClass = PH7_VmTriggerAutoload(pCtx->pVm,zName,nName,FALSE);
			if( pClass ){
				pEntry = PH7_VmClassEntry(pCtx->pVm,zName,nName);
			}
		}
		if( pEntry ){
			ph7_class *pClass = (ph7_class *)pEntry->pUserData;
			while( pClass ){
				if( pClass->iFlags & PH7_CLASS_INTERFACE ){
					/* interface is available */
					res = 1;
					break;
				}
				/* Next with the same name */
				pClass = pClass->pNextName;
			}
		}
	}
	ph7_result_bool(pCtx,res);
	return PH7_OK;
}
/*
 * bool trait_exists(string $trait [, bool $autoload = true ] )
 *   Checks if the trait has been defined.
 * Parameters
 *  trait
 *   The trait name (case-sensitive here, unlike the standard PHP engine).
 *  autoload
 *   Whether to invoke autoloading if the trait is not yet defined.
 * Return
 *   TRUE if trait is a defined trait, FALSE otherwise.
 */
PH7_PRIVATE int vm_builtin_trait_exists(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 0; /* Assume trait does not exist */
	if( nArg > 0 ){
		SyHashEntry *pEntry = 0;
		const char *zName;
		int nLen;
		int iAutoload = 1; /* Default: autoload enabled */
		sxu32 nName;
		/* Extract given name */
		zName = ph7_value_to_string(apArg[0],&nLen);
		if( nArg >= 2 ){
			iAutoload = ph7_value_to_bool(apArg[1]);
		}
		/* Strip a leading '\' (global-namespace anchor); this builtin bypasses
		 * PH7_VmExtractClass and hashes hClass directly. */
		nName = (sxu32)nLen;
		PH7_VmClassNameAnchor(&zName,&nName);
		/* Perform a hash lookup */
		if( nName > 0 ){
			pEntry = PH7_VmClassEntry(pCtx->pVm,zName,nName);
		}
		/* A lone "\" strips to no name, and php hands no name to the autoloader. */
		if( pEntry == 0 && nName > 0 && iAutoload ){
			/* Try autoload — pass iLoadable=FALSE so we get traits too */
			ph7_class *pClass = PH7_VmTriggerAutoload(pCtx->pVm,zName,nName,FALSE);
			if( pClass ){
				pEntry = PH7_VmClassEntry(pCtx->pVm,zName,nName);
			}
		}
		if( pEntry ){
			ph7_class *pClass = (ph7_class *)pEntry->pUserData;
			while( pClass ){
				if( pClass->iFlags & PH7_CLASS_TRAIT ){
					/* trait is available */
					res = 1;
					break;
				}
				/* Next with the same name */
				pClass = pClass->pNextName;
			}
		}
	}
	ph7_result_bool(pCtx,res);
	return PH7_OK;
}
/*
 * bool class_alias(string $class, string $alias, bool $autoload = true)
 *   Creates an alias for a class.
 * Parameters
 *  class
 *    The original class (interface, trait or enum — php aliases all four).
 *  alias
 *   The alias name for the class.
 *  autoload
 *   Whether to autoload $class when it is not declared yet. php's default is TRUE,
 *   and this is not a detail: the ordinary use of this builtin is a compatibility
 *   shim written against a class the AUTOLOADER owns —
 *   `class_alias('\\PHPUnit\\Framework\\TestCase','\\PHPUnit_Framework_TestCase')`
 *   in monolog's test bootstrap is exactly that, and with no autoload it silently
 *   answered false, so every test class extending the alias was undefined.
 * Return
 *   Returns TRUE on success or FALSE on failure.
 */
PH7_PRIVATE int vm_builtin_class_alias(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zOld,*zNew,*zOldRaw,*zNewRaw;
	int nOldLen,nNewLen;
	sxu32 nOld,nNew;
	int iAutoload = 1;
	SyHashEntry *pEntry;
	ph7_class *pClass;
	char *zDup;
	sxi32 rc;
	if( nArg < 2 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract old class name */
	zOld = zOldRaw = ph7_value_to_string(apArg[0],&nOldLen);
	/* Extract alias name */
	zNew = zNewRaw = ph7_value_to_string(apArg[1],&nNewLen);
	if( nArg >= 3 ){
		iAutoload = ph7_value_to_bool(apArg[2]);
	}
	/* Strip a leading '\' (global-namespace anchor) from BOTH names: php
	 * resolves the target and stores the alias without it, so class_exists()
	 * on the plain name then matches. */
	nOld = (sxu32)nOldLen;
	nNew = (sxu32)nNewLen;
	PH7_VmClassNameAnchor(&zOld,&nOld);
	PH7_VmClassNameAnchor(&zNew,&nNew);
	/* Perform a hash lookup */
	pEntry = nOld > 0 ? PH7_VmClassEntry(pCtx->pVm,zOld,nOld) : 0;
	if( pEntry == 0 && iAutoload && nOld > 0 ){
		/* Not declared yet: ask the autoloader, exactly as class_exists() does.
		 * iLoadable is FALSE so an interface or a trait comes back too — php
		 * aliases those as readily as a class. */
		if( PH7_VmTriggerAutoload(pCtx->pVm,zOld,nOld,FALSE) ){
			pEntry = PH7_VmClassEntry(pCtx->pVm,zOld,nOld);
		}
	}
	if( pEntry ==  0 ){
		/* php names the class it could not find and answers false. The sentence
		 * carries no `class_alias(): ` prefix, so it is raised on the VM rather
		 * than through the context. */
		VmErrorFormat(pCtx->pVm,PH7_CTX_WARNING,"Class \"%.*s\" not found",nOldLen,zOldRaw);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the class */
	pClass = (ph7_class *)pEntry->pUserData;
	{
		/* php's zend_assert_valid_class_name, ahead of the redeclaration test: a
		 * reserved word is an uncatchable fatal, quoting the alias as given. */
		/* (the alias's last segment is judged, and `array` and `callable` are
		 * reserved here too: `A\int`, `Array`) */
		SyString sAlias;
		sxu32 k,iLast = 0;
		for( k = 0 ; k < nNew ; ++k ){
			if( zNew[k] == '\\' ){
				iLast = k + 1;
			}
		}
		SyStringInitFromBuf(&sAlias,&zNew[iLast],nNew - iLast);
		if( PH7_IsReservedClassName(&sAlias)
		 || (sAlias.nByte == sizeof("array")-1 && SyStrnicmp(sAlias.zString,"array",sAlias.nByte) == 0)
		 || (sAlias.nByte == sizeof("callable")-1 && SyStrnicmp(sAlias.zString,"callable",sAlias.nByte) == 0) ){
			/* php quotes the LOWERCASED name, the key it was about to file. */
			SyBlob sLow;
			SyBlobInit(&sLow,&pCtx->pVm->sAllocator);
			for( k = 0 ; k < nNew ; ++k ){
				char c = (char)SyToLower((unsigned char)zNew[k]);
				SyBlobAppend(&sLow,&c,1);
			}
			SyBlobNullAppend(&sLow);
			PH7_VmFatalError(pCtx->pVm,"Cannot use \"%s\" as a class alias as it is reserved",
				(const char *)SyBlobData(&sLow));
			SyBlobRelease(&sLow);
			PH7_VmFatalHalt(pCtx->pVm);
			return PH7_ABORT;
		}
	}
	if( nNew > 0 && PH7_VmClassEntry(pCtx->pVm,zNew,nNew) != 0 ){
		/* The alias name is already a declared class/interface/trait/enum. php
		 * refuses and — this is php's own quirk, not a slip — names the file and
		 * line of the class being ALIASED, not of the name already taken. */
		/* ...and words it with the ALIASED class's kind (zend_get_object_type):
		 * aliasing an interface onto a taken name is "Cannot redeclare interface b" */
		const char *zKind = (pClass->iFlags & PH7_CLASS_INTERFACE) ? "interface"
			: (pClass->iFlags & PH7_CLASS_TRAIT) ? "trait"
			: (pClass->iFlags & PH7_CLASS_ENUM) ? "enum" : "class";
		if( pClass->sFile.nByte > 0 ){
			VmErrorFormat(pCtx->pVm,PH7_CTX_WARNING,
				"Cannot redeclare %s %.*s (previously declared in %.*s:%u)",
				zKind,nNewLen,zNewRaw,
				(int)pClass->sFile.nByte,pClass->sFile.zString,pClass->nLine);
		}else{
			/* No defining file: php's own wording for a class it did not compile. */
			VmErrorFormat(pCtx->pVm,PH7_CTX_WARNING,
				"Cannot redeclare %s %.*s",zKind,nNewLen,zNewRaw);
		}
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nNew < 1 ){
		/* Invalid alias name,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Duplicate alias name */
	zDup = SyMemBackendStrDup(&pCtx->pVm->sAllocator,zNew,nNew);
	if( zDup == 0 ){
		/* Out of memory,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Create the alias */
	rc = SyHashInsert(&pCtx->pVm->hClass,(const void *)zDup,nNew,pClass);
	if( rc != SXRET_OK ){
		SyMemBackendFree(&pCtx->pVm->sAllocator,zDup);
	}
	ph7_result_bool(pCtx,rc == SXRET_OK);
	return PH7_OK;
}
/*
 * The three KINDS hClass holds. php keeps classes, interfaces, traits and enums in one
 * table too and each of its three list builtins filters that table down to its own kind:
 * an ENUM is a class (`get_declared_classes()` reports it), an interface and a trait are
 * not.
 */
#define VM_DECLARED_CLASS      0
#define VM_DECLARED_INTERFACE  1
#define VM_DECLARED_TRAIT      2

static int VmDeclaredEntryKind(ph7_class *pClass)
{
	if( pClass->iFlags & PH7_CLASS_INTERFACE ){
		return VM_DECLARED_INTERFACE;
	}
	if( pClass->iFlags & PH7_CLASS_TRAIT ){
		return VM_DECLARED_TRAIT;
	}
	return VM_DECLARED_CLASS;
}
struct VmDeclaredList {
	int iKind;           /* Which VM_DECLARED_* kind this list wants */
	ph7_value *pArray;   /* The array being built */
	ph7_value *pName;    /* Scratch name */
};
/*
 * One row of a get_declared_*() answer.
 *
 * The NAME reported is the table KEY, not the class struct's own name — a distinction
 * only `class_alias()` makes visible, since it puts a second key over the same class.
 * php reports the class's declared spelling for the key that IS its name and the ALIAS
 * for the other, so `class_alias('C1','C1Alias')` answers both `C1` and `c1alias`,
 * lower-cased because that is the spelling php's own alias key is stored under. PHL
 * keeps the declared spelling in every key, so the fold is applied here.
 */
static sxi32 VmDeclaredNameStep(SyHashEntry *pEntry,void *pUserData)
{
	struct VmDeclaredList *pList = (struct VmDeclaredList *)pUserData;
	ph7_class *pClass = (ph7_class *)pEntry->pUserData;
	SyString *pDecl = &pClass->sName;
	if( VmDeclaredEntryKind(pClass) != pList->iKind || (pClass->iFlags & PH7_CLASS_HIDDEN) ){
		/* ...and a class whose statement has not run is not declared yet */
		return SXRET_OK;
	}
	if( pEntry->nKeyLen == pDecl->nByte
		&& SyStrnmicmp((const char *)pEntry->pKey,pDecl->zString,pEntry->nKeyLen) == 0 ){
		/* The key this class was DECLARED under */
		ph7_value_string(pList->pName,pDecl->zString,(int)pDecl->nByte);
	}else{
		/* A class_alias() key: php reports it folded */
		const char *zKey = (const char *)pEntry->pKey;
		sxu32 n;
		for( n = 0 ; n < pEntry->nKeyLen ; ++n ){
			char c = (char)SyToLower(zKey[n]);
			ph7_value_string(pList->pName,&c,1);
		}
	}
	ph7_array_add_elem(pList->pArray,0/*Automatic index assign*/,pList->pName); /* Will make it's own copy */
	ph7_value_reset_string_cursor(pList->pName);
	return SXRET_OK;
}

/*
 * Build php's get_declared_classes()/get_declared_interfaces()/get_declared_traits()
 * answer for one kind.
 */
static int VmDeclaredNameList(ph7_context *pCtx,int iKind)
{
	struct VmDeclaredList sList;
	/* Create a new array first */
	sList.iKind = iKind;
	sList.pArray = ph7_context_new_array(pCtx);
	sList.pName = ph7_context_new_scalar(pCtx);
	if( sList.pArray == 0 || sList.pName == 0 ){
		/* Out of memory,return NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* hClass is head-pushed, so its forward order is reverse-insertion; php reports
	 * these lists in DECLARATION order (its own class table is append-ordered), which
	 * is what the backward walk yields. */
	SyHashForEachReverse(&pCtx->pVm->hClass,VmDeclaredNameStep,(void *)&sList);
	/* Return the created array */
	ph7_result_value(pCtx,sList.pArray);
	return PH7_OK;
}
/*
 * array get_declared_classes(void)
 *   Returns an array with the name of the defined classes
 * Parameters
 *  None
 * Return
 *   Returns an array of the names of the declared classes
 *   in the current script.
 * Note:
 *   NULL is returned on failure.
 */
PH7_PRIVATE int vm_builtin_get_declared_classes(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); /* cc warning */
	SXUNUSED(apArg);
	return VmDeclaredNameList(pCtx,VM_DECLARED_CLASS);
}
/*
 * array get_declared_interfaces(void)
 *   Returns an array with the name of the defined interfaces
 * Parameters
 *  None
 * Return
 *   Returns an array of the names of the declared interfaces
 *   in the current script.
 * Note:
 *   NULL is returned on failure.
 */
PH7_PRIVATE int vm_builtin_get_declared_interfaces(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); /* cc warning */
	SXUNUSED(apArg);
	return VmDeclaredNameList(pCtx,VM_DECLARED_INTERFACE);
}
/*
 * array get_declared_traits(void)
 *   Returns an array with the name of the defined traits.
 */
PH7_PRIVATE int vm_builtin_get_declared_traits(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); /* cc warning */
	SXUNUSED(apArg);
	return VmDeclaredNameList(pCtx,VM_DECLARED_TRAIT);
}
/*
 * Does this method-table entry answer to the method's OWN name (rather than to an
 * adaptation alias made from it)? An alias is a copy that names its origin.
 */
static int VmMethodEntryIsOwnName(SyHashEntry *pEntry,ph7_class_method *pMeth)
{
	SXUNUSED(pEntry);
	return pMeth->pAliasOf == 0;
}
/*
 * php's order for the methods of ONE inheritance level, which is not the line order:
 * the level's own BODY methods come first, then each USED trait in `use` order, and
 * within a trait each of its methods in the TRAIT's declaration order, preceded by the
 * aliases made from it -- `class C { function own(){} use T { m1 as z1; m1 as y1; } }`
 * answers own, z1, y1, m1, m2. A trait method's line is the TRAIT's, so no sort by line
 * can say that. apLvl holds the level's entries with its body in declaration order and
 * two aliases of one method in their adaptation-block order; each entry it claims is
 * cleared and appended to pOut, and anything the walks do not claim -- an alias made
 * inside a trait that another trait then composed, say -- goes out last, in the order
 * given. get_class_methods() and ReflectionClass::getMethods() both list through this.
 */
PH7_PRIVATE void PH7_ClassLevelMethodOrder(ph7_vm *pVm,ph7_class *pLevel,SyHashEntry **apLvl,
	sxu32 nLvl,SySet *pOut)
{
	ph7_class **apTrait = (ph7_class **)SySetBasePtr(&pLevel->aTrait);
	sxu32 nTrait = SySetUsed(&pLevel->aTrait);
	sxu32 i,k;
	for( i = 0; i < nLvl; i++ ){
		ph7_class_method *pM = (ph7_class_method *)apLvl[i]->pUserData;
		ph7_class *pOwn = (ph7_class *)pM->sFunc.pUserData;
		if( pOwn == 0 || pOwn == pLevel ){
			SySetPut(pOut,(const void *)&apLvl[i]);
			apLvl[i] = 0;
		}
	}
	for( k = 0 ; k < nTrait ; ++k ){
		ph7_class *pTrait = apTrait[k];
		SySet aTr,aTrOrd;
		SyHashEntry **apTr;
		SyHashEntry *pTrE;
		sxu32 t,nTr;
		SySetInit(&aTr,&pVm->sAllocator,sizeof(SyHashEntry *));
		SySetInit(&aTrOrd,&pVm->sAllocator,sizeof(SyHashEntry *));
		SyHashResetLoopCursor(&pTrait->hMethod);
		while((pTrE = SyHashGetNextEntry(&pTrait->hMethod)) != 0 ){
			SySetPut(&aTr,(const void *)&pTrE);
		}
		/* The trait's own table walks newest-first, so backwards is its insertion
		 * order -- and the trait's OWN level order on top of that is the order it
		 * hands its methods on in, which a trait composing another trait needs. */
		apTr = (SyHashEntry **)SySetBasePtr(&aTr);
		nTr = SySetUsed(&aTr);
		for( t = 0 ; t < nTr / 2 ; ++t ){
			pTrE = apTr[t];
			apTr[t] = apTr[nTr - 1 - t];
			apTr[nTr - 1 - t] = pTrE;
		}
		PH7_ClassLevelMethodOrder(pVm,pTrait,apTr,nTr,&aTrOrd);
		apTr = (SyHashEntry **)SySetBasePtr(&aTrOrd);
		for( t = 0 ; t < SySetUsed(&aTrOrd) ; ++t ){
			ph7_class_method *pOrigin = (ph7_class_method *)apTr[t]->pUserData;
			int bWantAlias;
			/* First pass emits the aliases made from this method, second the
			 * method itself -- php's order for `m1 as z1`. */
			for( bWantAlias = 1 ; bWantAlias >= 0 ; --bWantAlias ){
				for( i = 0; i < nLvl; i++ ){
					ph7_class_method *pM,*pSrc;
					if( apLvl[i] == 0 ){
						continue;
					}
					pM = (ph7_class_method *)apLvl[i]->pUserData;
					pSrc = pM->pAliasOf ? pM->pAliasOf : pM;
					/* The very method this trait lists matches whoever declared it: a
					 * method the trait itself took from a NESTED trait names that one,
					 * and so does the class's own copy of it (a method with statics is
					 * copied per composing class, keeping its declarer). */
					if( pSrc != pOrigin
					 && (((ph7_class *)pM->sFunc.pUserData != pTrait
					   && pM->sFunc.pUserData != pOrigin->sFunc.pUserData)
					 || pSrc->sFunc.sName.nByte != pOrigin->sFunc.sName.nByte
					 || SyStrnmicmp(pSrc->sFunc.sName.zString,
							pOrigin->sFunc.sName.zString,
							pSrc->sFunc.sName.nByte) != 0) ){
						continue;
					}
					if( VmMethodEntryIsOwnName(apLvl[i],pM) == bWantAlias ){
						continue;
					}
					SySetPut(pOut,(const void *)&apLvl[i]);
					apLvl[i] = 0;
				}
			}
		}
		SySetRelease(&aTrOrd);
		SySetRelease(&aTr);
	}
	for( i = 0; i < nLvl; i++ ){
		if( apLvl[i] != 0 ){
			SySetPut(pOut,(const void *)&apLvl[i]);
		}
	}
}
/*
 * Which inheritance LEVEL does this method-table entry belong to — the class php would
 * have added it under? A method declared in a class body is its own; a trait's is the
 * class that COMPOSED it, which is two different questions depending on the entry. An
 * adaptation ALIAS is a copy no other class made, so the HIGHEST class in the chain still
 * holding this key over this very struct is the one whose `use` block wrote it. A trait
 * method under its own name is the same struct in every class that uses the trait, and
 * php's own table shows the LOWEST one: a subclass that re-uses its parent's trait
 * composes its own copy, and the parent's inherited entry never replaces it.
 */
static ph7_class * VmMethodListLevel(ph7_class *pClass,SyHashEntry *pEntry,ph7_class_method *pMeth)
{
	ph7_class *pDecl = (ph7_class *)pMeth->sFunc.pUserData;
	ph7_class *pWalk,*pHigh = 0;
	if( pDecl == 0 || (pDecl->iFlags & PH7_CLASS_TRAIT) == 0 ){
		return pDecl;
	}
	if( !VmMethodEntryIsOwnName(pEntry,pMeth) ){
		for( pWalk = pClass ; pWalk ; pWalk = pWalk->pBase ){
			SyHashEntry *pE = SyHashGet(&pWalk->hMethod,pEntry->pKey,pEntry->nKeyLen);
			if( pE && pE->pUserData == (void *)pMeth ){
				pHigh = pWalk;
			}
		}
		if( pHigh ){
			return pHigh;
		}
	}
	return PH7_VmComposingClass(pClass,pDecl);
}
/*
 * Append one method-table entry's name to the result array. The name is the entry's HASH
 * KEY, the name the class answers to, which is what php lists.
 */
static void VmEmitMethodName(ph7_value *pArray,ph7_value *pName,SyHashEntry *pEntry)
{
	ph7_value_string(pName,(const char *)pEntry->pKey,(int)pEntry->nKeyLen);
	ph7_array_add_elem(pArray,0/*Automatic index assign*/,pName); /* Will make it's own copy */
	ph7_value_reset_string_cursor(pName);
}
/*
 * The three functions that answer what a class is RELATED to: the ancestors it
 * extends, the interfaces it carries and the traits it composed. All three
 * resolve the same argument and say the same two things when they cannot, so the
 * lookup is written once here.
 *
 * php's ZPP for `$object_or_class` is Z_PARAM_OBJ_OR_STR, which screens without
 * DECLARING -- VmObjectOrClassScreen() above.
 */
static ph7_class * VmClassRelationTarget(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zName,*zLook;
	int nLen,nShow,bAutoload;
	sxu32 nLook;
	SyHashEntry *pEntry;
	if( VmObjectOrClassScreen(pCtx,nArg,apArg) != PH7_OK ){
		return 0;
	}
	if( apArg[0]->iFlags & MEMOBJ_OBJ ){
		ph7_class_instance *pInst = (ph7_class_instance *)apArg[0]->x.pOther;
		return pInst ? pInst->pClass : 0;
	}
	bAutoload = nArg > 1 ? ph7_value_to_bool(apArg[1]) : 1;
	zName = ph7_value_to_string(apArg[0],&nLen);
	zLook = zName;
	nLook = (sxu32)nLen;
	/* A leading '\' is the global-namespace anchor for the LOOKUP and part of the
	 * name for the DIAGNOSTIC: php reports back what it was handed. */
	PH7_VmClassNameAnchor(&zLook,&nLook);
	pEntry = nLook > 0 ? PH7_VmClassEntry(pCtx->pVm,zLook,nLook) : 0;
	if( pEntry == 0 && nLook > 0 && bAutoload ){
		if( PH7_VmTriggerAutoload(pCtx->pVm,zLook,nLook,FALSE) ){
			pEntry = PH7_VmClassEntry(pCtx->pVm,zLook,nLook);
		}
	}
	if( pEntry ){
		/* Anything a class name can stand for answers, php's zend_lookup_class
		 * included: an interface, a trait and an enum all have relations to
		 * report, and PHL's class_exists() gate said FALSE for every one of them
		 * -- so `class_implements('Countable')` was false rather than a list. */
		return (ph7_class *)pEntry->pUserData;
	}
	/* php has TWO sentences here and the difference is whether it was allowed to
	 * look: the autoloading form says the name could not be LOADED, the other only
	 * that it does not exist. PHL said neither -- all three answered a bare false,
	 * so a typo in a class name was completely silent. The name is printed as php
	 * prints it, which stops at the first NUL. */
	for( nShow = 0 ; nShow < nLen && zName[nShow] ; ++nShow ){}
	/* The context prints `class_uses(): ` in front of this itself. */
	ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
		bAutoload ? "Class %.*s does not exist and could not be loaded"
		          : "Class %.*s does not exist",
		nShow,zName);
	return 0;
}
/* `[$name => $name, ...]` over a list of classes, php's shape for all three. */
static int VmClassRelationList(ph7_context *pCtx,ph7_class **apClass,sxu32 nClass)
{
	ph7_value *pArray,*pName;
	sxu32 n;
	pArray = ph7_context_new_array(pCtx);
	pName = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pName == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	for( n = 0 ; n < nClass ; ++n ){
		SyString *pStr = &apClass[n]->sName;
		/* The name is its own key. A ph7_value key rather than the strkey door,
		 * which wants a NUL-terminated C string a SyString does not promise. */
		ph7_value_string(pName,SyStringData(pStr),(int)SyStringLength(pStr));
		ph7_array_add_elem(pArray,pName,pName);
		ph7_value_reset_string_cursor(pName);
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array|false class_parents($object_or_class, bool $autoload = true)
 *  Every ancestor of the class, nearest first, keyed by its own name.
 */
PH7_PRIVATE int vm_builtin_class_parents(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class *pClass = VmClassRelationTarget(pCtx,nArg,apArg);
	SySet aOut;
	int rc;
	if( pClass == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SySetInit(&aOut,&pCtx->pVm->sAllocator,sizeof(ph7_class *));
	/* An INTERFACE keeps its first parent on pBase here where php keeps none at
	 * all, so an interface answers the empty list the way php's does. */
	if( (pClass->iFlags & PH7_CLASS_INTERFACE) == 0 ){
		ph7_class *pUp = pClass->pBase;
		sxu32 nGuard = 0;
		while( pUp && nGuard++ < 1024 ){
			SySetPut(&aOut,(const void *)&pUp);
			pUp = pUp->pBase;
		}
	}
	rc = VmClassRelationList(pCtx,(ph7_class **)SySetBasePtr(&aOut),SySetUsed(&aOut));
	SySetRelease(&aOut);
	return rc;
}
/*
 * array|false class_implements($object_or_class, bool $autoload = true)
 *  Every interface the class carries, in the order zend linked them (the one
 *  Reflection publishes too -- see PH7_ReflectInterfacesOf).
 */
PH7_PRIVATE int vm_builtin_class_implements(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class *pClass = VmClassRelationTarget(pCtx,nArg,apArg);
	SySet aOut;
	int rc;
	if( pClass == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SySetInit(&aOut,&pCtx->pVm->sAllocator,sizeof(ph7_class *));
	PH7_ReflectInterfacesOf(pCtx->pVm,pClass,&aOut);
	rc = VmClassRelationList(pCtx,(ph7_class **)SySetBasePtr(&aOut),SySetUsed(&aOut));
	SySetRelease(&aOut);
	return rc;
}
/*
 * array|false class_uses($object_or_class, bool $autoload = true)
 *  The traits this class composed ITSELF, in the order its `use` clauses named
 *  them. Not the ancestors' -- php answers the empty list for a subclass of a
 *  class that uses a trait -- and not the traits those traits flattened in.
 */
PH7_PRIVATE int vm_builtin_class_uses(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class *pClass = VmClassRelationTarget(pCtx,nArg,apArg);
	if( pClass == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	return VmClassRelationList(pCtx,
		(ph7_class **)SySetBasePtr(&pClass->aTrait),SySetUsed(&pClass->aTrait));
}
/*
 * array get_class_methods(object|string $object_or_class)
 *   Returns an array with the names of the class methods the CALLING SCOPE can reach,
 *   in php's order: each class's own body methods, then its trait composition, then the
 *   same again for every ancestor.
 * Parameters
 *  object_or_class
 *   The class name or a class instance. Anything that does not resolve to a class is a
 *   TypeError naming the type given — this builtin never answers NULL.
 */
PH7_PRIVATE int vm_builtin_get_class_methods(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pName,*pArray;
	SyHashEntry *pEntry;
	ph7_class *pClass;
	/* Extract the target class first */
	pClass = 0;
	if( nArg > 0 ){
		pClass = PH7_VmExtractClassFromValue(pCtx->pVm,apArg[0]);
	}
	if( pClass == 0 ){
		/* php screens the VALUE, not the type: anything that does not resolve to a
		 * class — a name nothing declares, an int, an array, null — is ONE TypeError
		 * naming the type given. PHL answered NULL for most of them (and the shared
		 * ZPP screen's `must be of type object|string` for the rest), so a typo in a
		 * class name silently listed nothing. This is why get_class_methods() joins
		 * get_class_vars() on the self-checked list in vm_arg_check.c. */
		char zGiven[64];
		return PH7_VmThrowException(pCtx,"TypeError",
			"get_class_methods(): Argument #1 ($object_or_class) must be an object "
			"or a valid class name, %s given",
			nArg > 0 ? VmValueGivenName(apArg[0],zGiven,sizeof(zGiven)) : "no value");
	}
	/* Create a new array  */
	pArray = ph7_context_new_array(pCtx);
	pName = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pName == 0){
		/* Out of memory,return NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Fill the array with the defined methods, in php's order: the class's own
	 * methods in DECLARATION order, then each ancestor's in ITS declaration
	 * order (band A #4 — the raw hash walk returned reverse-insertion/LIFO
	 * order). SyHash iterates newest-first, so a reversed walk restores
	 * insertion order; grouping by declaring class (sFunc.pUserData, the class
	 * a method was compiled into) walks own-then-parent like php. An override
	 * lives once in the hash under the subclass, so no dedup is needed. */
	{
		SySet aTmp;
		SyHashEntry **apEntry;
		ph7_class *pLevel;
		sxu32 n;
		/* Names are emitted from each entry's HASH KEY, the name the class
		 * answers to. */
		SySetInit(&aTmp,&pCtx->pVm->sAllocator,sizeof(SyHashEntry *));
		SyHashResetLoopCursor(&pClass->hMethod);
		while((pEntry = SyHashGetNextEntry(&pClass->hMethod)) != 0 ){
			SySetPut(&aTmp,(const void *)&pEntry);
		}
		apEntry = (SyHashEntry **)SySetBasePtr(&aTmp);
		for( pLevel = pClass; pLevel; pLevel = pLevel->pBase ){
			/* Collect this level's methods, then emit in DECLARATION order
			 * (sorted by nLine — same-level methods share a source file; a
			 * hash-order fallback covers line-less internal methods). */
			SySet aLvl;
			SyHashEntry **apLvl;
			sxu32 i,j;
			SySetInit(&aLvl,&pCtx->pVm->sAllocator,sizeof(SyHashEntry *));
			/* Hash-order fallback for same-line methods: the class's OWN entries
			 * come out in declaration order when walked newest-first, while
			 * inherited copies (inserted by PH7_ClassInherit's walk of the base
			 * hash) come out in declaration order walked oldest-first. */
			for( n = 0; n < SySetUsed(&aTmp); n++ ){
				sxu32 nPick = (pLevel == pClass) ? (SySetUsed(&aTmp) - 1 - n) : n;
				ph7_class_method *pMethod = (ph7_class_method *)apEntry[nPick]->pUserData;
				/* The level a method belongs to is the class that OWNS it — for a trait
				 * method the class that composed it, not the trait. Reading sFunc.pUserData
				 * raw put every trait method on the CLASS's own level even when a BASE was
				 * the one that used the trait, so a subclass listed its inherited trait
				 * methods before its own. */
				ph7_class *pDecl = VmMethodListLevel(pClass,apEntry[nPick],pMethod);
				/* A FABRICATED method is not in php's function table, and this walk is
				 * that table: `get_class_methods($closure)` does not name `__invoke`
				 * even though `method_exists($closure,'__invoke')` is true. */
				if( pMethod->iFlags & PH7_CLASS_ATTR_FABRICATED ){
					continue;
				}
				/* Nor is a property hook's hidden method: php reports the hook on the
				 * PROPERTY and lists no method for it. */
				if( PH7_ClassMethodIsHook((const char *)apEntry[nPick]->pKey,apEntry[nPick]->nKeyLen) ){
					continue;
				}
				/* php lists only what the CALLING scope could reach: public always,
				 * protected within the hierarchy, private only from the class that
				 * declares it. PHL listed the whole table, so global-scope code was handed
				 * every private and protected name a class holds. Same decision
				 * get_class_vars() already makes for properties. */
				if( pMethod->iProtection != PH7_CLASS_PROT_PUBLIC ){
					SyString sMName;
					SyStringInitFromBuf(&sMName,(const char *)apEntry[nPick]->pKey,
						apEntry[nPick]->nKeyLen);
					/* The DECISION is the owning class's, which is not always the LEVEL
					 * above: an inherited alias is listed with the class whose `use` block
					 * wrote it, and judged against the class that composed the method. */
					if( !PH7_VmClassMemberAccess(pCtx->pVm,
							PH7_VmMethodScopeName(pCtx->pVm,pClass,pMethod),&sMName,
							pMethod->iProtection,FALSE) ){
						continue;
					}
				}
				if( pDecl != pLevel ){
					/* A declarer outside the base chain (a used trait, or none)
					 * counts as the class's own level, like php. */
					ph7_class *pWalk;
					if( pLevel != pClass || pDecl == pClass ){
						continue;
					}
					for( pWalk = pClass; pWalk; pWalk = pWalk->pBase ){
						if( pWalk == pDecl ){
							break;
						}
					}
					if( pWalk != 0 ){
						continue; /* in-chain: its own level emits it */
					}
				}
				SySetPut(&aLvl,(const void *)&apEntry[nPick]);
			}
			apLvl = (SyHashEntry **)SySetBasePtr(&aLvl);
			if( pLevel != pClass && (pLevel->iFlags & PH7_CLASS_INTERNAL) && SySetUsed(&aLvl) > 1 ){
				/* An INTERNAL ancestor's methods carry no line, and the subclass's copy
				 * of them is in whatever order its inheritance walk inserted them --
				 * reversed once per level. The ancestor's OWN table is in its
				 * declaration order (walked newest-first, so backwards), which is the
				 * order the reflection walk reads too. */
				SySet aOwn;
				SyHashEntry *pOwnE, **apOwn;
				sxu32 nOwn;
				SySetInit(&aOwn,&pCtx->pVm->sAllocator,sizeof(SyHashEntry *));
				SyHashResetLoopCursor(&pLevel->hMethod);
				while( (pOwnE = SyHashGetNextEntry(&pLevel->hMethod)) != 0 ){
					SySetPut(&aOwn,(const void *)&pOwnE);
				}
				apOwn = (SyHashEntry **)SySetBasePtr(&aOwn);
				nOwn = SySetUsed(&aOwn);
				for( i = 1; i < SySetUsed(&aLvl); i++ ){
					SyHashEntry *pKey = apLvl[i];
					sxu32 rKey = 0, rPrev = 0, r;
					for( r = 0 ; r < nOwn ; ++r ){
						if( apOwn[r]->pUserData == pKey->pUserData ){ rKey = nOwn - r; break; }
					}
					for( j = i; j > 0; j-- ){
						rPrev = 0;
						for( r = 0 ; r < nOwn ; ++r ){
							if( apOwn[r]->pUserData == apLvl[j-1]->pUserData ){ rPrev = nOwn - r; break; }
						}
						if( rPrev <= rKey ){
							break;
						}
						apLvl[j] = apLvl[j-1];
					}
					apLvl[j] = pKey;
				}
				SySetRelease(&aOwn);
			}
			/* Insertion sort by declaration line (stable) */
			for( i = 1; i < SySetUsed(&aLvl); i++ ){
				SyHashEntry *pKey = apLvl[i];
				for( j = i; j > 0 && ((ph7_class_method *)apLvl[j-1]->pUserData)->nLine
						> ((ph7_class_method *)pKey->pUserData)->nLine; j-- ){
					apLvl[j] = apLvl[j-1];
				}
				apLvl[j] = pKey;
			}
			{
				SySet aOrd;
				SyHashEntry **apOrd;
				SySetInit(&aOrd,&pCtx->pVm->sAllocator,sizeof(SyHashEntry *));
				PH7_ClassLevelMethodOrder(pCtx->pVm,pLevel,apLvl,SySetUsed(&aLvl),&aOrd);
				apOrd = (SyHashEntry **)SySetBasePtr(&aOrd);
				for( i = 0; i < SySetUsed(&aOrd); i++ ){
					VmEmitMethodName(pArray,pName,apOrd[i]);
				}
				SySetRelease(&aOrd);
			}
			SySetRelease(&aLvl);
		}
		SySetRelease(&aTmp);
	}
	/* Return the created array */
	ph7_result_value(pCtx,pArray);
	/*
	 * Don't worry about freeing memory here,everything will be relased
	 * automatically as soon we return from this foreign function.
	 */
	return PH7_OK;
}
/*
 * The class a TRAIT method's frame is really executing in: walk the receiver's ancestry
 * (or, with no receiver, the current `self`) to the first class that uses this trait.
 * `class Base { use T; } class Kid extends Base {}` answers Base from a Kid instance, which
 * is where php composed the method. The trait itself stands when nothing in the chain lists
 * it — a trait used by another trait reaching this through an unusual path; php has no such
 * scope, but a lie would be worse.
 */
static ph7_class * VmTraitScopeFrom(ph7_vm *pVm,ph7_class *pTrait,VmFrame *pFrame)
{
	ph7_class *pWalk = pFrame ? pFrame->pSelfClass : 0;
	if( pWalk == 0 ){
		/* No activation of its own (a closure body, an initializer): the ambient self. */
		pWalk = VmCurrentSelf(&(*pVm));
	}
	return PH7_VmTraitUsingClass(&(*pVm),pTrait,pWalk ? pWalk : pTrait);
}
/*
 * php's zend_get_executed_scope(): the class whose code is running, which is what every
 * visibility decision is made against — and what php NAMES in the Error when it refuses
 * ("... from scope C", or "from global scope" when this answers 0).
 *
 * Extracted from PH7_VmClassMemberAccess, which used to be the only reader; the message
 * sites hardcoded "from global scope" and so reported the wrong scope for every
 * private/protected refusal raised from inside a class.
 */
PH7_PRIVATE ph7_class * PH7_VmCallerScope(ph7_vm *pVm)
{
	VmFrame *pFrame = pVm->pFrame;
	ph7_vm_func *pVmFunc;
	ph7_class *pScope = 0;
	while( pFrame && pFrame->pParent && (pFrame->iFlags & (VM_FRAME_EXCEPTION|VM_FRAME_CATCH) ) ){
		/* Safely ignore the exception frame */
		pFrame = pFrame->pParent;
	}
	if( pFrame == 0 ){
		return 0;
	}
	if( pVm->pFakeScope && pVm->pFakeScopeFrame == (void *)pFrame ){
		return pVm->pFakeScope;   /* php's EG(fake_scope), see ph7_vm */
	}
	pVmFunc = (ph7_vm_func *)pFrame->pUserData;
	/* An INITIALIZER -- a class constant's, or an instance property's default -- is a
	 * mini-program run by VmLocalExec, which pushes no frame of its own. The frame still
	 * current is therefore the one the `new` executed in, and every branch below would
	 * answer the CONSTRUCTING class. php runs an initializer in its DECLARING class's
	 * scope: `private const A;` beside `private string $x = self::A;` is readable from
	 * that initializer no matter where the `new` happens to be, and reading it as the
	 * caller made a library's own tunable default an Error the moment the object was
	 * built from inside another class (phpcs's Tokens::WEIGHTINGS, Collision's
	 * Highlighter::ARROW_SYMBOL_UTF8 -- neither tool could START).
	 *
	 * pConstEvalClass alone is not the test: it stays set while the initializer runs, so
	 * a METHOD the initializer calls would inherit the initializer's scope. The marker is
	 * the frame the eval began in -- the same test PH7_VmPeekDeclaringClass makes for
	 * `self::` -- and once a method pushes a frame it stops matching. */
	if( pVm->pConstEvalClass
	 && pVm->pConstEvalFrame == (void *)VmSkipExceptionFrames(pVm->pFrame) ){
		pScope = pVm->pConstEvalClass;
		goto normalize_trait;
	}
	/* The calling scope is the executing method's declaring class — OR, for a bound closure
	 * (Closure::bindTo/call), the explicit scope override carried on the frame (Increment 2). */
	if( pFrame->pBoundScope ){
		return pFrame->pBoundScope; /* an explicit rebind names a CLASS; never a trait */
	}
	if( pFrame->iFlags & VM_FRAME_UNSCOPED ){
		return 0;
	}
	if( pVmFunc && (pVmFunc->iFlags & VM_FUNC_CLASS_METHOD) ){
		pScope = (ph7_class *)pVmFunc->pUserData;
	}else if( pVmFunc && (pVmFunc->iFlags & VM_FUNC_CLOSURE) && pVmFunc->pUserData ){
		/* A closure/arrow-fn defined inside a class carries its creation-site
		 * class in pUserData (stamped by OP_LOAD_CLOSURE via
		 * PH7_VmPeekDeclaringClass, the same scope `self::`/`parent::` resolve
		 * against inside the body). php binds that class as the closure's scope,
		 * so `$this->privateMethod()` / `self::$private` inside the closure are
		 * allowed — an explicit Closure::bindTo/bind rebind still wins above via
		 * pBoundScope. */
		pScope = (ph7_class *)pVmFunc->pUserData;
	}else if( pVm->pConstEvalClass ){
		/* Constant/property initializer bytecode runs without a method
		 * frame; its scope is the class being initialized (php: a private
		 * constant is reachable from its own class's initializers). */
		pScope = pVm->pConstEvalClass;
	}
normalize_trait:
	if( pScope && (pScope->iFlags & PH7_CLASS_TRAIT) != 0 ){
		/* php COMPOSES a trait method into the using class at compile time, so the scope
		 * its code executes in IS that class — `protected` members of the class are its
		 * own from in there, and so are the class's protected METHODS. PHL shares a trait
		 * method by pointer and its declaring class stays the trait, so this answered the
		 * trait and every protected access from a trait body was refused. */
		pScope = VmTraitScopeFrom(&(*pVm),pScope,pFrame);
	}
	return pScope;
}
/*
 * php's scope of a PLAIN closure (its func->common.scope), which is what php qualifies it
 * with wherever it names it -- the `class` of a backtrace frame, and the `C::` in front of
 * `{closure:…}` in an argument diagnostic. In php's order: an explicit rebind's scope
 * (pBound); else the class the closure was WRITTEN in, the using class for a trait's
 * (pFrom names the class the call went through); else, for a closure carrying a `$this`,
 * `Closure` itself -- php gives a scopeless closure that dummy scope the moment an object
 * is bound to it. 0 for a closure with neither.
 *
 * `bindTo($o, null)` on a closure written in a class is php's `Closure` too, and PHL cannot
 * tell it from a keep-scope rebind (both leave $__scope empty), so that one answers the
 * written class.
 */
PH7_PRIVATE ph7_class * PH7_VmClosureFuncScope(ph7_vm *pVm,ph7_vm_func *pFunc,ph7_class *pBound,
	int bThis,ph7_class *pFrom)
{
	ph7_class *pScope = pBound;
	if( pScope == 0 && pFunc && (pFunc->iFlags & VM_FUNC_CLOSURE) && pFunc->pUserData ){
		pScope = (ph7_class *)pFunc->pUserData;
		if( (pScope->iFlags & PH7_CLASS_TRAIT) != 0 ){
			if( pFrom == 0 ){
				pFrom = (ph7_class *)pFunc->pLsbClass;
			}
			if( pFrom ){
				pScope = PH7_VmTraitUsingClass(&(*pVm),pScope,pFrom);
			}
		}
	}
	if( pScope == 0 && bThis ){
		pScope = pVm->pClosureClass;
	}
	return pScope;
}
/*
 * php's zend_get_parent_private_method: code in class S calling `$this->m()` (or a
 * `[$this, 'm']` callable) on an instance of a SUBCLASS reaches S's OWN private m(),
 * whatever the subclass declares under that name -- a public override included
 * (`Bar::pub()` calls `Bar::priv()` on a `Foo` that redeclares a public priv()).
 * Answers the method to call: S's private one, or pMeth as found.
 */
PH7_PRIVATE ph7_class_method * PH7_VmParentPrivateMethod(ph7_vm *pVm,ph7_class *pClass,
	ph7_class_method *pMeth,const char *zName,sxu32 nName)
{
	ph7_class *pScope = PH7_VmCallerScope(&(*pVm));
	ph7_class_method *pOwn;
	if( pScope == 0 || pScope == pClass || pMeth == 0
	 || (ph7_class *)pMeth->sFunc.pUserData == pScope || !PH7_VmInstanceOf(pClass,pScope) ){
		return pMeth;
	}
	pOwn = PH7_ClassExtractMethod(pScope,zName,nName);
	/* (a trait's private method belongs to the class that composed it) */
	if( pOwn && pOwn != pMeth && pOwn->iProtection == PH7_CLASS_PROT_PRIVATE
	 && PH7_VmMethodScopeName(&(*pVm),pScope,pOwn) == pScope ){
		return pOwn;
	}
	return pMeth;
}
/*
 * The DECLARING-side twin of PH7_VmCallerScope: the class php NAMES as a method's
 * owner. php composes a trait INTO the class that uses it — the composed method's scope
 * IS that class — so `trait T { private function p(){} } class C { use T; }` refuses with
 * "Call to private method C::p()", from a subclass instance too, and never says T. PHL
 * keeps the trait in sFunc.pUserData (the ACCESS decision wants it there — see
 * PH7_VmClassMemberAccess's trait grants), so the noun is derived here instead: walk the
 * class the lookup went through up its ancestry to the first one that uses this trait.
 *
 * pClass is the class the method was reached through (the receiver's, or the named one).
 * A non-trait declarer is returned unchanged, which is php too: a base's private method
 * refused on a child instance names the BASE.
 */
PH7_PRIVATE ph7_class * PH7_VmMethodScopeName(ph7_vm *pVm,ph7_class *pClass,ph7_class_method *pMeth)
{
	SXUNUSED(pVm);
	return PH7_VmComposingClass(pClass,
		(pMeth && pMeth->sFunc.pUserData) ? (ph7_class *)pMeth->sFunc.pUserData : pClass);
}
/*
 * The rule itself, shared by the method side above and the ATTRIBUTE side (a trait's
 * property is composed into the using class exactly as its methods are, and
 * property_exists() asks the same "is this member's class the one I asked about"
 * question). A declarer that is not a trait is the answer; a trait resolves to the first
 * class in pClass's ancestry that uses it, and stands for itself when nothing does.
 */
PH7_PRIVATE ph7_class * PH7_VmComposingClass(ph7_class *pClass,ph7_class *pDecl)
{
	/* One rule, one implementation: a trait's members belong to the class that composed
	 * them, found by walking pClass's ancestry -- through NESTED trait use as well, since
	 * php flattens `class C { use Outer; } trait Outer { use Inner; }` into C whole. This
	 * walk used to look at each class's OWN trait list only, so a member reached through
	 * two levels kept the inner trait as its owner and every visibility rule about it
	 * became a question about the trait. */
	return PH7_VmMemberOwnerClass(pDecl,pClass);
}
/*
 * The name php prints for a method: the identity the class REGISTERED it under, not the
 * one in the method struct. A trait adaptation splits the two — `hi as private pHi` files
 * the method under `pHi` while the struct stays `hi` — and php, which compiles the alias
 * into a function of its own, names `pHi`. Falls back to the requested name when the class
 * holds no entry for it.
 */
PH7_PRIVATE void PH7_ClassMethodRegisteredName(ph7_class *pClass,const char *zName,sxu32 nByte,SyString *pOut)
{
	SyHashEntry *pEntry = pClass ? SyHashGet(&pClass->hMethod,(const void *)zName,nByte) : 0;
	if( pEntry ){
		SyStringInitFromBuf(pOut,(const char *)pEntry->pKey,pEntry->nKeyLen);
	}else{
		SyStringInitFromBuf(pOut,zName,nByte);
	}
}
/*
 * This function return TRUE(1) if the given class attribute stored
 * in the pAttrName parameter is visible and thus can be extracted
 * from the current scope.Otherwise FALSE is returned.
 */
PH7_PRIVATE int PH7_VmClassMemberAccess(
	ph7_vm *pVm,               /* Target VM */
	ph7_class *pClass,         /* Target Class */
	const SyString *pAttrName, /* Attribute name */
	sxi32 iProtection,         /* Attribute protection level [i.e: public,protected or private] */
	int bLog                   /* TRUE to log forbidden access. */
	)
{
	if( iProtection != PH7_CLASS_PROT_PUBLIC ){
		ph7_class *pCallerScope = PH7_VmCallerScope(&(*pVm));
		if( pCallerScope == 0 ){
			goto dis; /* Not in a class scope: access is forbidden */
		}
		if( iProtection == PH7_CLASS_PROT_PRIVATE ){
			/* php grants private access by DECLARING class: the caller's own
			 * class must declare a private attribute of this name (a base
			 * method touching its own private on a CHILD instance passes; a
			 * child method touching an inherited base-private fails). An attr
			 * whose declaring "class" is a TRAIT behaves as if declared by the
			 * adopting class. Fallbacks: the caller being a trait used by the
			 * instance's class (legacy trait-body scope), or — when the caller
			 * class carries no such attr entry at all — the legacy exact-class
			 * match (dynamic props and other non-declared shapes). */
			ph7_class *pCaller = pCallerScope;
			SyHashEntry *pOwnE = SyHashGet(&pCaller->hAttr,
				(const void *)pAttrName->zString,pAttrName->nByte);
			ph7_class_attr *pOwn = pOwnE ? (ph7_class_attr *)pOwnE->pUserData : 0;
			int bGranted = 0;
			if( pOwn && pOwn->iProtection == PH7_CLASS_PROT_PRIVATE ){
				if( pOwn->pDeclClass == 0
				 || pOwn->pDeclClass == pCaller
				 || (pOwn->pDeclClass->iFlags & PH7_CLASS_TRAIT) != 0 ){
					bGranted = 1;
				}
			}else if( pOwn == 0 && pCaller == pClass ){
				bGranted = 1;
			}
			if( !bGranted ){
				/* Check if the caller is a trait used by pClass */
				ph7_class **apTrait;
				sxu32 nTrait,k;
				apTrait = (ph7_class **)SySetBasePtr(&pClass->aTrait);
				nTrait = SySetUsed(&pClass->aTrait);
				for(k = 0; k < nTrait; k++){
					if( apTrait[k] == pCaller ){
						bGranted = 1;
						break;
					}
				}
			}
			if( !bGranted && (pClass->iFlags & PH7_CLASS_TRAIT) != 0 ){
				/* The target "class" is itself a trait: a trait-copied private
				 * member behaves as if declared in the adopting class, so a
				 * caller that USES the trait gets access (php: `self::s()`
				 * from a using class's static method reaching a trait-private
				 * static — the callee resolves via the shared trait VmFunc
				 * whose owner is the trait, not the class). */
				ph7_class **apTrait;
				sxu32 nTrait,k;
				apTrait = (ph7_class **)SySetBasePtr(&pCaller->aTrait);
				nTrait = SySetUsed(&pCaller->aTrait);
				for(k = 0; k < nTrait; k++){
					if( apTrait[k] == pClass ){
						bGranted = 1;
						break;
					}
				}
			}
			if( !bGranted ){
				goto dis; /* Access is forbidden */
			}
		}else{
			/* Protected */
			ph7_class *pBase = pCallerScope;
			/* The walk below exists for one shape only -- a SIBLING scope, which reaches
			 * a protected member through the ancestor that INTRODUCES it. When the two
			 * classes are on one inheritance chain the walk cannot change the answer, so
			 * it is skipped: the introducing class is by construction an ancestor-or-self
			 * of pClass, so it lies on that same chain, and one of the two directions of
			 * the test below therefore holds however far the walk climbs. Asked over the
			 * pBase links alone rather than through PH7_VmInstanceOf, so an interface in
			 * the picture cannot make the shortcut claim more than the walk would. It is
			 * the ordinary case -- a class touching its own protected member -- and the
			 * walk it skips costs two hash lookups per ANCESTOR, per access. */
			{
				ph7_class *pChain;
				for( pChain = pClass ; pChain ; pChain = pChain->pBase ){
					if( pChain == pBase ){
						return 1;
					}
				}
				for( pChain = pBase ; pChain ; pChain = pChain->pBase ){
					if( pChain == pClass ){
						return 1;
					}
				}
			}
			/* php checks the hierarchy against the class that INTRODUCES the member,
			 * not the one that (re)declares the override we resolved. A protected
			 * member declared in a common ancestor B and overridden in a child C is
			 * still reachable from a SIBLING scope S (also extending B) — S and C both
			 * descend from B. Walk pClass up to the top-most ancestor that genuinely
			 * declares a member of this name (a method via sFunc.pUserData, or an attr
			 * via pDeclClass — hMethod/hAttr also carry inherited copies, so match on the
			 * true declaring class) and test the hierarchy against that introducing
			 * class. `child_only` (declared solely in C) keeps pClass and stays denied
			 * from a sibling, matching php. */
			ph7_class *pIntro = pClass;
			ph7_class *pAnc;
			for( pAnc = pClass ; pAnc ; pAnc = pAnc->pBase ){
				ph7_class_method *pAncMeth = PH7_ClassExtractMethod(pAnc,pAttrName->zString,pAttrName->nByte);
				SyHashEntry *pAncAttrE = SyHashGet(&pAnc->hAttr,(const void *)pAttrName->zString,pAttrName->nByte);
				ph7_class_attr *pAncAttr = pAncAttrE ? (ph7_class_attr *)pAncAttrE->pUserData : 0;
				int bHere = 0;
				int bPrivate = 0;
				if( pAncMeth && (ph7_class *)pAncMeth->sFunc.pUserData == pAnc ){
					bHere = 1;
					bPrivate = pAncMeth->iProtection == PH7_CLASS_PROT_PRIVATE;
				}
				if( pAncAttr && (pAncAttr->pDeclClass == pAnc || pAncAttr->pDeclClass == 0) ){
					bHere = 1;
					bPrivate = bPrivate || pAncAttr->iProtection == PH7_CLASS_PROT_PRIVATE;
				}
				if( bHere && bPrivate && pAnc != pClass ){
					/* a PRIVATE declaration is no prototype: the protected member
					 * below it is introduced where it was redeclared, and the chain
					 * stops here (php's zend_get_function_root_class) */
					break;
				}
				if( bHere ){
					pIntro = pAnc; /* keep climbing: the LAST (highest) match wins */
				}
			}
			/* Must be in the same class hierarchy as the introducing class */
			if( !PH7_VmInstanceOf(pIntro,pBase) && !PH7_VmInstanceOf(pBase,pIntro) ){
				int bTraitGrant = 0;
				if( (pClass->iFlags & PH7_CLASS_TRAIT) != 0 ){
					/* Same trait-target rule as the private branch above */
					ph7_class **apTrait;
					sxu32 nTrait,k;
					apTrait = (ph7_class **)SySetBasePtr(&pBase->aTrait);
					nTrait = SySetUsed(&pBase->aTrait);
					for(k = 0; k < nTrait; k++){
						if( apTrait[k] == pClass ){
							bTraitGrant = 1;
							break;
						}
					}
				}
				if( !bTraitGrant ){
					goto dis; /* Access is forbidden */
				}
			}
		}
	}
	return 1; /* Access is granted */
dis:
	if( bLog ){
		VmErrorFormat(&(*pVm),PH7_CTX_ERR,
			"Access to the class attribute '%z->%z' is forbidden",
			&pClass->sDisp,pAttrName);
	}
	return 0; /* Access is forbidden */
}
/*
 * The same question about one PROPERTY rather than about a NAME.
 *
 * A private member belongs to a SLOT, not to a name: once a base's private
 * instance property is carried into a subclass under php's mangled storage name
 * (PH7_ClassAttrStorageName), one object can hold two of them, and the name-based
 * rule above would hand the executing scope whichever it was shown -- a subclass
 * method reading its own `$q` would be granted its base's `$q` just as readily.
 * php decides an inherited private by identity alone: the executing scope IS the
 * declaring class, or the slot is not reachable at all.
 *
 * A property the reflected class DECLARED is left to the name-based rule, whose
 * trait grants and legacy fallbacks are what every other caller has always had.
 */
PH7_PRIVATE int PH7_VmClassAttrAccess(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,int bLog)
{
	if( pAttr->iProtection == PH7_CLASS_PROT_PRIVATE
	 && (pClass->iFlags & PH7_CLASS_TRAIT) == 0 ){
		ph7_class *pScope = PH7_VmCallerScope(&(*pVm));
		ph7_class *pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
		int bDeny = 0;
		if( pScope && pOwner ){
			if( pScope == pOwner ){
				return 1;   /* php's rule, stated positively */
			}
			if( pOwner != pClass ){
				/* An INHERITED private: this slot is the declaring class's and no
				 * one else's, so identity is the whole rule. */
				bDeny = 1;
			}else{
				/* The scope declares a private of this NAME, but it is a member of
				 * its own -- granting on the name would hand a base method the
				 * CHILD's property (and the other way round). Properties and
				 * constants are php's two separate namespaces, so ask the table
				 * this member belongs to. */
				SyHash *pTab = (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT)
					? &pScope->hConst : &pScope->hAttr;
				SyHashEntry *pE = SyHashGet(pTab,
					(const void *)SyStringData(&pAttr->sName),SyStringLength(&pAttr->sName));
				ph7_class_attr *pOwn = pE ? (ph7_class_attr *)pE->pUserData : 0;
				if( pOwn && pOwn != pAttr && pOwn->iProtection == PH7_CLASS_PROT_PRIVATE ){
					bDeny = 1;
				}
			}
		}
		if( bDeny ){
			if( bLog ){
				VmErrorFormat(&(*pVm),PH7_CTX_ERR,
					"Access to the class attribute '%z->%z' is forbidden",
					&pClass->sDisp,&pAttr->sName);
			}
			return 0;
		}
	}
	return PH7_VmClassMemberAccess(&(*pVm),pClass,&pAttr->sName,pAttr->iProtection,bLog);
}
/*
 * Where a property's declaring class sits in the ORDER get_class_vars() lists
 * the chain's properties in: 0 is listed first. A property copied in from a
 * TRAIT counts as the listed class's own, because php compiles a trait's
 * properties into the using class itself.
 *
 * php's property table is built by inheritance plus declaration, and the two
 * run in a different order per kind of class: a USER class declares its own
 * properties while it compiles and the inheritance step APPENDS its parent's
 * afterwards, but an INTERNAL class is registered with its parent first and
 * declares its own properties after (ReflectionMethod lists the inherited
 * `name` before its own `class`). So each class in the chain puts itself at
 * the front of its parent's list if it is a user class, at the back if it is
 * internal. The engine's own table is keyed by name and carries the inherited
 * entries first, which is why listing it has to sort rather than walk.
 */
static int VmClassAttrListPos(ph7_class *pClass,ph7_class_attr *pAttr,int nChain)
{
	ph7_class *pCls = pClass;
	int iDepth = 0, iFront = 0;
	while( pCls ){
		int bInternal = (pCls->iFlags & PH7_CLASS_INTERNAL) != 0;
		if( pAttr->pDeclClass == pCls ){
			/* an internal class follows every class above it */
			return bInternal ? iFront + (nChain - 1 - iDepth) : iFront;
		}
		if( !bInternal ){
			++iFront;   /* a user class stands in front of what it inherits */
		}
		pCls = pCls->pBase;
		++iDepth;
	}
	return (pClass->iFlags & PH7_CLASS_INTERNAL) ? nChain - 1 : 0;
}
/*
 * array get_class_vars(string/object $class_name)
 *   Get the default properties of the class
 * Parameters
 *  class_name
 *   The class name or class instance
 * Return
 *  Returns an associative array of declared properties visible from the current scope
 *  with their default value. The resulting array elements are in the form
 *  of varname => value.
 * Note:
 *   NULL is returned on failure.
 */
PH7_PRIVATE int vm_builtin_get_class_vars(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pName,*pArray,sValue;
	SyHashEntry *pEntry;
	ph7_class *pClass,*pWalk;
	int iPass,iDepth,iMaxDepth;
	/* Extract the target class first */
	pClass = 0;
	if( nArg > 0 ){
		pClass = PH7_VmExtractClassFromValue(pCtx->pVm,apArg[0]);
	}
	if( pClass == 0 ){
		/* php screens the VALUE, not the type: anything stringifiable is accepted,
		 * and a name that does not resolve to a class is a TypeError quoting the
		 * stringified argument ("...must be a valid class name, Array given"). This
		 * is why get_class_vars() opts out of the shared ZPP type screen in vm.c. */
		int nLen = 0;
		const char *zVal = "";
		if( nArg > 0 ){
			if( (apArg[0]->iFlags & MEMOBJ_HASHMAP) != 0 ){
				zVal = "Array";
				nLen = (int)sizeof("Array") - 1;
			}else{
				zVal = ph7_value_to_string(apArg[0],&nLen);
			}
		}
		return PH7_VmThrowException(pCtx,"TypeError",
			"get_class_vars(): Argument #1 ($class) must be a valid class name, %.*s given",
			nLen,zVal);
	}
	if( PH7_VmClassResolving(pClass) ){
		/* Listing the properties reads every static slot, which materializes the
		 * class's static table: a default that threw at the declaration raises
		 * here, as it does in php. */
		sxi32 rcMat = PH7_VmMaterializeClassStatics(pCtx->pVm,pClass);
		if( rcMat != SXRET_OK ){
			return rcMat;
		}
	}
	/* Create a new array  */
	pArray = ph7_context_new_array(pCtx);
	pName = ph7_context_new_scalar(pCtx);
	PH7_MemObjInit(pCtx->pVm,&sValue);
	if( pArray == 0 || pName == 0){
		/* Out of memory,return NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Fill the array with the defined attribute visible from the current scope.
	 *
	 * php walks the property table TWICE — every non-static first, then every
	 * static — so the answer is the instance properties in declaration order
	 * followed by the statics in declaration order, never the two interleaved
	 * the way one pass over a single table produces them.
	 *
	 * And what a static contributes is its DEFAULT, read out of the class's
	 * default table: php never looks at the live static slot here, so a
	 * `C::$s = 'live'` before the call does not change the answer. The class
	 * DEFAULT is the compiled initializer, which is what the non-static arm
	 * has always evaluated, so both arms now go through the same one. */
	iMaxDepth = 0;
	for( pWalk = pClass ; pWalk ; pWalk = pWalk->pBase ){
		++iMaxDepth;
	}
	for( iPass = 0 ; iPass < 2 ; ++iPass ){
	  for( iDepth = 0 ; iDepth < iMaxDepth ; ++iDepth ){
		SyHashResetLoopCursor(&pClass->hAttr);
		while((pEntry = SyHashGetNextEntry(&pClass->hAttr)) != 0 ){
			ph7_class_attr *pAttr = (ph7_class_attr *)pEntry->pUserData;
			int bStatic;
			if( pAttr->iFlags & (PH7_CLASS_ATTR_HOOK_VIRTUAL|PH7_CLASS_ATTR_NATIVE_VIRTUAL) ){
				/* php 8.4: VIRTUAL properties have no backing store --
				 * get_class_vars() excludes them (raw surface). A native
				 * class's fabricated ones (DatePeriod's) are virtual too. */
				continue;
			}
			if( PH7_ATTR_UNDECLARED_LAZY(pAttr) ){
				continue;   /* no declaration php knows of (DateInterval's ten) */
			}
			bStatic = (pAttr->iFlags & (PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_STATIC)) != 0;
			if( bStatic != iPass || VmClassAttrListPos(pClass,pAttr,iMaxDepth) != iDepth ){
				continue;
			}
			/* A PRIVATE property is listed only by the class that DECLARED it.
			 * The shared visibility screen answers the question a member ACCESS
			 * asks — may this scope reach the name — and grants a subclass its
			 * inherited copy of a base private, which is the right answer for a
			 * read through the base's own methods and the wrong one here: php
			 * compares the property's declaring class against the scope and
			 * drops it, so a parent's private never appears in a subclass's
			 * listing. */
			if( pAttr->iProtection == PH7_CLASS_PROT_PRIVATE
			 && pAttr->pDeclClass != 0
			 && pAttr->pDeclClass != PH7_VmCallerScope(pCtx->pVm) ){
				continue;
			}
			/* Check if the access is allowed */
			if( PH7_VmClassMemberAccess(pCtx->pVm,pClass,&pAttr->sName,pAttr->iProtection,FALSE) ){
				SyString *pAttrName = &pAttr->sName;
				ph7_value *pValue = 0;
				if( pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT ){
					/* Constants are materialized lazily and read from their slot */
					PH7_VmMaterializeClassConst(pCtx->pVm,pClass,pAttr);
					pValue = (ph7_value *)PH7_MemObjAt(&pCtx->pVm->aMemObj,pAttr->nIdx);
				}else if( !bStatic && SySetUsed(&pAttr->aByteCode) > 0
				       && PH7_VmResolvedDefaultCached(pCtx->pVm,pClass,pAttr) != 0 ){
					/* An instance default the class's resolution (above) evaluated:
					 * php reads its updated default table, so the initializer is not
					 * run -- nor its deprecations said -- a second time. A STATIC
					 * default is read from php's untouched default table, which is
					 * evaluated again, below. */
					pValue = PH7_VmResolvedDefaultCached(pCtx->pVm,pClass,pAttr);
				}else if( SySetUsed(&pAttr->aByteCode) > 0 ){
					ph7_class *pSaveCtx = pCtx->pVm->pConstEvalClass;
					void *pSaveFrame = pCtx->pVm->pConstEvalFrame;
					PH7_MemObjRelease(&sValue);
					/* Compute default value (any complex expression) associated with this
					 * attribute, as `new` does: self:: and parent:: in it name the class
					 * that declared the property, whatever scope asks */
					pCtx->pVm->pConstEvalClass = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
					pCtx->pVm->pConstEvalFrame = (void *)VmSkipExceptionFrames(pCtx->pVm->pFrame);
					VmLocalExec(pCtx->pVm,&pAttr->aByteCode,&sValue,FALSE);
					pCtx->pVm->pConstEvalClass = pSaveCtx;
					pCtx->pVm->pConstEvalFrame = pSaveFrame;
					PH7_VmResolvedDefault(pCtx->pVm,pClass,pAttr,&sValue);
					pValue = &sValue;
				}
				/* Fill in the array */
				ph7_value_string(pName,pAttrName->zString,pAttrName->nByte);
				ph7_array_add_elem(pArray,pName,pValue); /* Will make it's own copy */
				/* Reset the cursor */
				ph7_value_reset_string_cursor(pName);
			}
		}
	  }
	}
	PH7_MemObjRelease(&sValue);
	/* Return the created array */
	ph7_result_value(pCtx,pArray);
	/*
	 * Don't worry about freeing memory here,everything will be relased
	 * automatically as soon we return from this foreign function.
	 */
	return PH7_OK;
}
/*
 * array get_object_vars(object $this)
 *   Gets the properties of the given object
 * Parameters
 *  this
 *   A class instance
 * Return
 *  Returns an associative array of defined object accessible non-static properties
 *  for the specified object in scope. If a property have not been assigned a value
 *  it will be returned with a NULL value.
 * Note:
 *   NULL is returned on failure.
 */
PH7_PRIVATE int vm_builtin_get_object_vars(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = 0;
	ph7_value *pName,*pArray;
	SyHashEntry *pEntry;
	if( nArg > 0 && (apArg[0]->iFlags & MEMOBJ_OBJ) ){
		/* Extract the target instance */
		pThis = (ph7_class_instance *)apArg[0]->x.pOther;
	}
	if( pThis == 0 ){
		/* No such instance,return NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	if( pThis->iFlags & VM_INSTANCE_LAZY_GHOST ){
		sxi32 rcLz = PH7_ClassInstanceLazyTouch(pCtx->pVm,pCtx,pThis);
		if( rcLz != SXRET_OK ){
			return rcLz;
		}
	}
	/* a lazy proxy's properties are its real instance's */
	pThis = PH7_ClassInstanceLazyTarget(pCtx->pVm,pThis);
	/* Create a new array  */
	pArray = ph7_context_new_array(pCtx);
	pName = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pName == 0){
		/* Out of memory,return NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* A class whose get_properties handler answers this purpose too: php asks
	 * the handler with ZEND_PROP_PURPOSE_GET_OBJECT_VARS, and SimpleXMLElement
	 * is the one native class here that answers it with the same table it shows
	 * var_dump. Every other one answers its real (empty) slots, which is the
	 * walk below. */
	if( PH7_ClassVarsFromPresent(pThis->pClass)
	 && PH7_ClassInstancePresent(pThis,pArray,0) ){
		ph7_result_value(pCtx,pArray);
		return PH7_OK;
	}
	/* Fill the array with the defined attribute visible from the current scope.
	 * SNAPSHOT the attribute names first: a PHP 8.4 get hook dispatched mid-walk
	 * runs user code that may re-enter an hAttr walk on this instance (resetting
	 * the hash's single embedded loop cursor) or unset()/create properties. The
	 * names point into CLASS-owned attr storage (they outlive instance mutation);
	 * each is re-looked-up before use so an entry unset by an earlier hook is
	 * skipped instead of read after free. The name snapshotted is the STORAGE
	 * key -- an inherited private lives under php's mangled one -- while the key
	 * php puts in the answer is the property's plain name. */
	{
		SySet sNames;
		SyString *aName;
		sxu32 iName,nName;
		SySetInit(&sNames,&pCtx->pVm->sAllocator,sizeof(SyString));
		SyHashResetLoopCursor(&pThis->hAttr);
		while((pEntry = SyHashGetNextEntry(&pThis->hAttr)) != 0 ){
			VmClassAttr *pVmAttr = (VmClassAttr *)pEntry->pUserData;
			if( PH7_ATTR_UNPRESENTED(pVmAttr) ){
				/* Only non-static/constant attributes are extracted */
				continue;
			}
			if( PH7_ClassAttrUninitializedForRead(pVmAttr) ){
				continue; /* typed, never written: not there yet (php) */
			}
			if( (pVmAttr->pAttr->iFlags & (PH7_CLASS_ATTR_HOOK_GET|PH7_CLASS_ATTR_HOOK_VIRTUAL))
			 == PH7_CLASS_ATTR_HOOK_VIRTUAL ){
				continue; /* virtual set-only property: no value to expose (php) */
			}
			if( PH7_ClassInstanceAttrShadowed(pCtx->pVm,pThis,pEntry) ){
				continue; /* an earlier accessible slot already answers for this name */
			}
			{
				SyString sKey;
				SyStringInitFromBuf(&sKey,(const char *)pEntry->pKey,pEntry->nKeyLen);
				SySetPut(&sNames,(const void *)&sKey);
			}
		}
		aName = (SyString *)SySetBasePtr(&sNames);
		nName = SySetUsed(&sNames);
		for( iName = 0 ; iName < nName ; ++iName ){
			SyString *pAttrName = &aName[iName];
			VmClassAttr *pVmAttr;
			pEntry = SyHashGet(&pThis->hAttr,(const void *)pAttrName->zString,pAttrName->nByte);
			if( pEntry == 0 ){
				continue; /* unset by an earlier hook */
			}
			pVmAttr = (VmClassAttr *)pEntry->pUserData;
			/* Check if the access is allowed */
			if( PH7_VmClassAttrAccess(pCtx->pVm,pThis->pClass,pVmAttr->pAttr,FALSE) ){
				ph7_value *pValue = 0;
				ph7_value sHookVal;
				sxi32 rcHk;
				/* PHP 8.4 property hooks: get_object_vars() reads through the get
				 * hook (virtual properties included); raw slot otherwise. */
				PH7_MemObjInit(pCtx->pVm,&sHookVal);
				rcHk = PH7_VmHookGetAttrValue(pThis,pVmAttr,&sHookVal);
				if( rcHk == SXRET_OK ){
					pValue = &sHookVal;
				}else if( rcHk == SXERR_NOTFOUND ){
					/* Extract attribute */
					pValue = PH7_ClassInstanceExtractAttrValue(pThis,pVmAttr);
				}else{
					/* the hook threw — parked on the boundary rail; php aborts the
					 * whole builtin at the first throw (the helper's boundary gate
					 * keeps LATER hooks from running; raw values it falls back to
					 * are discarded when the throw routes) */
					PH7_MemObjRelease(&sHookVal);
					break;
				}
				if( pValue ){
					/* Insert attribute name in the array -- php unmangles it. */
					ph7_value_string(pName,SyStringData(&pVmAttr->pAttr->sName),
						(int)SyStringLength(&pVmAttr->pAttr->sName));
					if( rcHk == SXERR_NOTFOUND
					 && PH7_ClassAttrIsRef(pThis,pVmAttr) ){
						/* php hands out the property's own REFERENCE for a property that
						 * IS one, so a write through the returned element reaches the
						 * object. A HOOK's answer is a computed value with no slot behind
						 * it and stays a copy. */
						PH7_HashmapInsertByRef((ph7_hashmap *)pArray->x.pOther,
							pName,pVmAttr->nIdx);
					}else{
						ph7_array_add_elem(pArray,pName,pValue); /* Will make it's own copy */
					}
				}
				PH7_MemObjRelease(&sHookVal);
				/* Reset the cursor */
				ph7_value_reset_string_cursor(pName);
			}
		}
		SySetRelease(&sNames);
	}
	/* Return the created array */
	ph7_result_value(pCtx,pArray);
	/*
	 * Don't worry about freeing memory here,everything will be relased
	 * automatically as soon we return from this foreign function.
	 */
	return PH7_OK;
}
/*
 * array get_mangled_object_vars(object $object)
 *  The object's own property table, with php's visibility MANGLING left on the keys:
 *  a protected `p` is "\0*\0p" and a private one "\0Declaring\0p".
 *
 *  It is get_object_vars()'s opposite in both of that function's decisions — no
 *  visibility screen (every property is reported, from every level of the chain) and
 *  no property HOOK (a `get` is not dispatched; the backing slot is what is reported,
 *  and a VIRTUAL hooked property, having no slot, is not reported at all). It is not
 *  the (array) cast either: the cast asks a native class's own handler, so
 *  `(array) new ArrayObject([1,2])` is `[1,2]` where this answers the EMPTY table.
 */
PH7_PRIVATE int vm_builtin_get_mangled_object_vars(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = 0;
	ph7_value *pArray;
	if( nArg > 0 && (apArg[0]->iFlags & MEMOBJ_OBJ) ){
		/* Extract the target instance */
		pThis = (ph7_class_instance *)apArg[0]->x.pOther;
	}
	if( pThis == 0 ){
		/* The `object $object` signature row refuses everything else before we run */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		/* Out of memory,return NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* an initialized proxy's table is its real instance's (nothing is initialized) */
	pThis = PH7_ClassInstanceLazyTarget(pCtx->pVm,pThis);
	PH7_ClassInstanceToHashmapRaw(pThis,(ph7_hashmap *)pArray->x.pOther);
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/* Bound on `extends` chain depth — matches PH7_THROWABLE_WALK_MAX_DEPTH in
 * compile.c. Defends against compiler cycles even though interface cycle
 * detection should reject them up front. */
#define PH7_INTERFACE_WALK_MAX_DEPTH 64
/*
 * TRUE if pTarget is reachable from pIface as an ancestor interface: walk the
 * `extends` chain (pBase) AND each additional parent-interface set (aInterface),
 * so a multiple-interface `interface C extends A, B` is recognized through BOTH
 * A and B (php allows an interface to extend several interfaces). Recursion is
 * depth-bounded — a malformed cycle cannot run unbounded.
 */
static int VmInterfaceReaches(ph7_class *pIface,ph7_class *pTarget,int iDepth)
{
	while( pIface && iDepth <= PH7_INTERFACE_WALK_MAX_DEPTH ){
		ph7_class **apParent;
		sxu32 n;
		if( pIface == pTarget ){
			return TRUE;
		}
		/* Additional parent interfaces (interface X extends A, B, …) live in
		 * aInterface; the first parent stays on the pBase chain below. */
		apParent = (ph7_class **)SySetBasePtr(&pIface->aInterface);
		for( n = 0 ; n < SySetUsed(&pIface->aInterface) ; n++ ){
			if( VmInterfaceReaches(apParent[n],pTarget,iDepth+1) ){
				return TRUE;
			}
		}
		pIface = pIface->pBase;
		iDepth++;
	}
	return FALSE;
}
/*
 * This function returns TRUE if the given class is an implemented
 * interface.Otherwise FALSE is returned.
 */
static int VmQueryInterfaceSet(ph7_class *pClass,SySet *pSet)
{
	ph7_class **apInterface;
	sxu32 n;
	if( SySetUsed(pSet) < 1 ){
		/* Empty interface container */
		return FALSE;
	}
	/* Point to the set of implemented interfaces */
	apInterface = (ph7_class **)SySetBasePtr(pSet);
	/* Perform the lookup, walking each interface's parent chain so that
	 * Iterator extends Traversable (and similar) is recognized. */
	for( n = 0 ; n < SySetUsed(pSet) ; n++ ){
		if( VmInterfaceReaches(apInterface[n],pClass,0) ){
			return TRUE;
		}
	}
	return FALSE;
}
/*
 * This function returns TRUE if the given class (first argument)
 * is an instance of the main class (second argument).
 * Otherwise FALSE is returned.
 */
PH7_PRIVATE int PH7_VmInstanceOf(ph7_class *pThis,ph7_class *pClass)
{
	ph7_class *pParent;
	sxi32 rc;
	if( pThis == pClass ){
		/* Instance of the same class */
		return TRUE;
	}
	/* Check implemented interfaces */
	rc = VmQueryInterfaceSet(pClass,&pThis->aInterface);
	if( rc ){
		return TRUE;
	}
	/* Check parent classes */
	pParent = pThis->pBase;
	while( pParent ){
		if( pParent == pClass ){
			/* Same instance */
			return TRUE;
		}
		/* Check the implemented interfaces */
		rc = VmQueryInterfaceSet(pClass,&pParent->aInterface);
		if( rc ){
			return TRUE;
		}
		/* Point to the parent class */
		pParent = pParent->pBase;
	}
	/* Not an instance of the the given class */
	return FALSE;
}
/*
 * This function returns TRUE if the given class (first argument)
 * is a subclass of the main class (second argument).
 * Otherwise FALSE is returned.
 */
static int VmSubclassOf(ph7_class *pClass,ph7_class *pBase)
{
	SyHashEntry *pEntry;
	SyString *pName;
	while( pClass ){
		pName = &pClass->sName;
		/* Query the derived hashtable for a class-hierarchy match */
		pEntry = SyHashGet(&pBase->hDerived,(const void *)pName->zString,pName->nByte);
		if( pEntry ){
			return TRUE;
		}
		/* Query the interfaces implemented by THIS class in the chain — so an
		 * interface implemented by a PARENT (B extends A implements I) is found,
		 * mirroring PH7_VmInstanceOf. The original code queried only the first
		 * class's aInterface, missing inherited interfaces. */
		if( VmQueryInterfaceSet(pBase,&pClass->aInterface) ){
			return TRUE;
		}
		pClass = pClass->pBase;
	}
	/* Not a subclass */
	return FALSE;
}
/*
 * The CLASS argument of is_a() and is_subclass_of(): php looks it up with
 * ZEND_FETCH_CLASS_NO_AUTOLOAD -- the object-or-class argument is the only one
 * it will autoload -- so a name that is not loaded is simply no match.
 */
static ph7_class * VmRelationClassArg(ph7_vm *pVm,ph7_value *pArg)
{
	if( ph7_value_is_object(pArg) ){
		return ((ph7_class_instance *)pArg->x.pOther)->pClass;
	}
	if( ph7_value_is_string(pArg) ){
		int nLen;
		const char *zClass = ph7_value_to_string(pArg,&nLen);
		return nLen > 0 ? PH7_VmLookupClass(pVm,zClass,(sxu32)nLen) : 0;
	}
	return 0;
}
/*
 * bool is_a(object|string $object_or_class,string $class,bool $allow_string = false)
 *   Checks if the object/class is of this class or has this class (or interface)
 *   as one of its parents.
 * Parameters
 *  object_or_class
 *   The tested object, or a class name string (only honored when allow_string is TRUE).
 * class
 *  The class or interface name to test against.
 * allow_string
 *  When TRUE, a string first argument is resolved as a class name; php's default
 *  is FALSE, so is_a() returns FALSE for a string first argument without it. The
 *  flag is IGNORED for an object first argument (php).
 * Return
 *   Returns TRUE if object_or_class is of class class or has class as one of its
 *   parents (or implements it as an interface), FALSE otherwise.
 */
PH7_PRIVATE int vm_builtin_is_a(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 0; /* Assume FALSE by default */
	if( nArg > 1 ){
		ph7_class *pThisClass = 0;
		if( ph7_value_is_object(apArg[0]) ){
			/* An object first argument: allow_string is ignored (php). */
			pThisClass = ((ph7_class_instance *)apArg[0]->x.pOther)->pClass;
		}else if( ph7_value_is_string(apArg[0]) && nArg > 2 && ph7_value_to_bool(apArg[2]) ){
			/* A string first argument is resolved to a class ONLY when allow_string
			 * (the 3rd argument) is TRUE — valid php since 5.3.9, and a sibling of
			 * is_subclass_of()'s string form. Autoloads on a miss via
			 * PH7_VmExtractClassFromValue; a leading '\' is anchored there. */
			pThisClass = PH7_VmExtractClassFromValue(pCtx->pVm,apArg[0]);
		}
		if( pThisClass ){
			/* Extract the given class (never autoloaded: see VmRelationClassArg) */
			ph7_class *pClass = VmRelationClassArg(pCtx->pVm,apArg[1]);
			if( pClass ){
				/* Perform the query — instanceof, so the class ITSELF matches
				 * (unlike is_subclass_of, which excludes self). */
				res = PH7_VmInstanceOf(pThisClass,pClass);
			}
		}
	}
	/* Query result */
	ph7_result_bool(pCtx,res);
	return PH7_OK;
}
/*
 * int spl_object_id(object $object)
 *  Return the integer object handle (per-instance id) of the given object.
 * PHL note: PHP 8 throws a TypeError when passed a non-object; PHL returns NULL
 * to stay consistent with the engine's graceful-degradation convention.
 */
PH7_PRIVATE int vm_builtin_spl_object_id(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis;
	if( nArg < 1 || !ph7_value_is_object(apArg[0]) ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	pThis = (ph7_class_instance *)apArg[0]->x.pOther;
	ph7_result_int64(pCtx,(ph7_int64)pThis->nObjId);
	return PH7_OK;
}
/* Arm (bSet) or drop the one re-initialization each readonly property of a fresh
 * clone gets while clone()'s updates are applied (see VM_CLASS_ATTR_REINIT). */
static void VmCloneReinitMarks(ph7_class_instance *pClone,int bSet)
{
	SyHashEntry *pEntry;
	for( pEntry = SyHashFirstEntry(&pClone->hAttr) ; pEntry ; pEntry = SyHashEntryNext(pEntry) ){
		VmClassAttr *pVmAttr = (VmClassAttr *)pEntry->pUserData;
		if( pVmAttr && pVmAttr->pAttr && (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_READONLY)
		 && PH7_VmAttrInst(pVmAttr) == pClone ){
			if( bSet ){
				/* only an initialized one: an empty property's first write is its
				 * initialization, and leaves it with no second chance */
				if( (pVmAttr->iState & VM_CLASS_ATTR_UNINIT) == 0 ){
					pVmAttr->iState |= VM_CLASS_ATTR_REINIT;
				}
			}else{
				pVmAttr->iState &= ~VM_CLASS_ATTR_REINIT;
			}
		}
	}
}
/*
 * object clone(object $object, array $withProperties = [])
 *  php 8.5's clone-with: `clone` is a real internal function there, so every
 *  indirect spelling reaches it — `clone(...)` as a first-class callable,
 *  `$f = 'clone'; $f($o)`, `call_user_func('clone', $o)` — and the arity/type
 *  refusals are the ordinary runtime ones, not a compile error. The direct
 *  `clone($o, [...])` source form compiles to a CALL of this function, and the
 *  `clone $o` OPERATOR keeps its own opcode.
 *
 *  The property updates are applied AFTER __clone(), each as a scope-aware write
 *  (visibility, readonly re-init, typed coercion) — VmCloneApplyUpdate, shared
 *  with nothing else now. A host function runs on the CALLER's frame, so the
 *  scope those writes are judged against is php's: the scope that called clone().
 */
PH7_PRIVATE int vm_builtin_clone(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pSrc,*pClone;
	char zGiven[64];
	/* Arity and the two parameter types are the aBuiltinSig[] row's; a value that
	 * reaches here is an object (arg #1) and, if given, an array (arg #2). */
	if( nArg < 1 || !ph7_value_is_object(apArg[0]) ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"clone(): Argument #1 ($object) must be of type object, %s given",
			nArg > 0 ? VmValueGivenName(apArg[0],zGiven,sizeof(zGiven)) : "no value");
	}
	pSrc = (ph7_class_instance *)apArg[0]->x.pOther;
	/* The uncloneable classes, same rule and wording as the operator: an enum case
	 * (the singleton identity would break), a class whose instances own a C-side
	 * resource, and Generator/Fiber. */
	if( (pSrc->pClass->iFlags & PH7_CLASS_ENUM) || PH7_ClassIsUncloneable(pSrc->pClass)
		|| pSrc->pClass == pVm->pGeneratorClass || pSrc->pClass == pVm->pFiberClass ){
		return PH7_VmThrowException(pCtx,"Error",
			"Trying to clone an uncloneable object of class %z",&pSrc->pClass->sDisp);
	}
	{
		const char *zExc = "Error";
		const char *zWhy = PH7_ClassCloneRefusal(pSrc,&zExc);
		if( zWhy ){
			return PH7_VmThrowException(pCtx,zExc,"%s",zWhy);
		}
	}
	/* A lazy object is cloned as the operator clones it (VmExecOpClone): a ghost is
	 * initialized first, and a proxy's copy is made through its real instance. */
	if( pSrc->iFlags & VM_INSTANCE_LAZY_GHOST ){
		sxi32 rcLz = PH7_ClassInstanceLazyTouch(pVm,0,pSrc);
		if( rcLz == PH7_ABORT || rcLz == PH7_EXCEPTION ){
			return rcLz;
		}
	}
	if( (pSrc->iFlags & (VM_INSTANCE_LAZY_PROXY|VM_INSTANCE_LAZY_GHOST)) == VM_INSTANCE_LAZY_PROXY ){
		pClone = PH7_ClassInstanceLazyCloneProxy(pVm,pSrc);
	}else{
		pClone = PH7_CloneClassInstance(pSrc);
	}
	if( pClone == 0 ){
		/* (a proxy's initializer that threw leaves no copy, and is the answer) */
		return pVm->nBoundaryRc != 0 ? PH7_EXCEPTION : PH7_VmMemoryError(pVm);
	}
	/* Hand the clone to the caller BEFORE the updates run: an update that throws
	 * leaves the object owned by the return slot, which releases it. */
	PH7_MemObjRelease(pCtx->pRet);
	pCtx->pRet->x.pOther = pClone;
	MemObjSetType(pCtx->pRet,MEMOBJ_OBJ);
	if( nArg > 1 && ph7_value_is_array(apArg[1]) ){
		ph7_hashmap *pMap = (ph7_hashmap *)apArg[1]->x.pOther;
		ph7_hashmap_node *pNode = pMap->pFirst;
		sxu32 n;
		sxi32 rcUpd = SXRET_OK;
		/* php gives every readonly property of the copy ONE re-initialization for
		 * the updates, whatever __clone() did with its own: a set hook that writes
		 * the property during an earlier update spends it, and a later update of
		 * that property is then refused. */
		VmCloneReinitMarks(pClone,1);
		for( n = pMap->nEntry ; n > 0 && pNode && rcUpd == SXRET_OK ; --n ){
			ph7_value *pVal,sVal;
			const char *zName;
			sxu32 nName;
			char zKeyBuf[64];
			sxi32 rc;
			if( pNode->iType == HASHMAP_INT_NODE ){
				/* An int key becomes the property name (php: `$5`). */
				nName = SyBufferFormat(zKeyBuf,sizeof(zKeyBuf),"%qd",pNode->xKey.iKey);
				zName = zKeyBuf;
			}else{
				zName = (const char *)SyBlobData(&pNode->xKey.sKey);
				nName = SyBlobLength(&pNode->xKey.sKey);
			}
			pVal = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pNode->nValIdx);
			if( pVal && PH7_VmSlotHolderCount(pVm,pNode->nValIdx) > 1 ){
				/* an element that is a live reference (`['x' => &$v]`): php refuses
				 * to bind a property to it -- one whose other holder has gone is a
				 * plain value again and goes through */
				VmCloneReinitMarks(pClone,0);
				return PH7_VmThrowException(pCtx,"Error",
					"Cannot assign by reference when cloning with updated properties");
			}
			if( pVal ){
				/* Snapshot the update value first: applying it may create a dynamic
				 * property, whose slot reservation used to reallocate pVm->aMemObj
				 * and dangle pVal. Redundant since P1 (fixed segments); left for the
				 * harvest sweep. */
				PH7_MemObjInit(pVm,&sVal);
				PH7_MemObjLoad(pVal,&sVal);
				rc = VmCloneApplyUpdate(pVm,pClone,zName,nName,&sVal);
				PH7_MemObjRelease(&sVal);
				if( rc != SXRET_OK ){
					rcUpd = rc;
					break;
				}
			}
			pNode = pNode->pPrev; /* pFirst -> pPrev is the forward link */
		}
		VmCloneReinitMarks(pClone,0);
		if( rcUpd != SXRET_OK ){
			return rcUpd;
		}
	}
	return PH7_OK;
}
/*
 * string spl_object_hash(object $object)
 *  Return a 32-char hex identifier, unique and stable per live object.
 * PHL note: PHP derives this from the internal handle plus a per-process key, so
 * the exact value is NOT reproducible. PHL returns the zero-padded object id,
 * which preserves the only guaranteed properties: unique per live object, stable
 * across calls, and distinct objects -> distinct strings. A non-object returns
 * NULL (PHP 8 throws a TypeError; see spl_object_id above).
 */
PH7_PRIVATE int vm_builtin_spl_object_hash(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis;
	if( nArg < 1 || !ph7_value_is_object(apArg[0]) ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	pThis = (ph7_class_instance *)apArg[0]->x.pOther;
	ph7_result_string_format(pCtx,"%08x%08x%08x%08x",0,0,0,(unsigned int)pThis->nObjId);
	return PH7_OK;
}
/*
 * bool is_subclass_of(object|string $object_or_class,string $class,bool $allow_string = true)
 *   Checks if the object/class has this class (or interface) as one of its
 *   parents — the subclass relation, which EXCLUDES the class itself.
 * Parameters
 *  object_or_class
 *   The tested object, or a class name string (honored unless allow_string is FALSE).
 * class
 *  The class or interface name to test against.
 * allow_string
 *  When FALSE, a string first argument is NOT resolved and the call returns FALSE.
 *  php's default here is TRUE (unlike is_a's FALSE). The flag is IGNORED for an
 *  object first argument (php).
 * Return
 *  Returns TRUE if object_or_class is a proper subclass of class (or implements it
 *  as an interface, directly or via a parent), FALSE otherwise.
 */
PH7_PRIVATE int vm_builtin_is_subclass_of(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 0; /* Assume FALSE by default */
	if( nArg > 1 ){
		ph7_class *pClass = 0;
		if( ph7_value_is_object(apArg[0]) ){
			/* An object first argument: allow_string is ignored (php). */
			pClass = ((ph7_class_instance *)apArg[0]->x.pOther)->pClass;
		}else if( ph7_value_is_string(apArg[0]) && (nArg < 3 || ph7_value_to_bool(apArg[2])) ){
			/* A string first argument is resolved as a class name UNLESS allow_string
			 * (the 3rd argument) is explicitly FALSE — php's default here is TRUE.
			 * Autoloads on a miss via PH7_VmExtractClassFromValue; a leading '\' is
			 * anchored there. Sibling of is_a()'s string form (which defaults OFF). */
			pClass = PH7_VmExtractClassFromValue(pCtx->pVm,apArg[0]);
		}
		if( pClass ){
			/* Extract the target class (never autoloaded: see VmRelationClassArg) */
			ph7_class *pMain = VmRelationClassArg(pCtx->pVm,apArg[1]);
			if( pMain ){
				/* Perform the query — subclass-only (excludes self, unlike is_a). */
				res = VmSubclassOf(pClass,pMain);
			}
		}
	}
	/* Query result */
	ph7_result_bool(pCtx,res);
	return PH7_OK;
}
/*
 * php folds `call_user_func('f', ...)` / `call_user_func_array('f', $a)` into a DIRECT
 * call of f when the callable is a literal string naming a function its compiler can
 * bind; any other callable (a variable, a Closure, an array pair) goes through
 * ZEND_INIT_USER_CALL, which marks the call DYNAMIC. A literal reaches the C body as
 * a constant-marked operand (nIdx == SXU32_HIGH, the mark OP_CALL reads for its own
 * callee), so the same question is answerable here. See ph7_vm::bDynamicForward.
 */
static int VmForwardIsDynamic(const ph7_value *pCallable)
{
	return pCallable->nIdx != SXU32_HIGH || (pCallable->iFlags & MEMOBJ_STRING) == 0;
}
/*
 * Did php's compiler fold THIS forward away? Only a compile-time bound call
 * (PH7_CTX_CALL_CT_BOUND: no spread, no `name:` argument, not unqualified inside a
 * namespace) of the two names zend_compile_func_cuf knows. forward_static_call and
 * _array share these C bodies but are never folded. Anything else is a real internal
 * call: the forward keeps a frame of its own, its callback's frame has no call site,
 * the callback runs DYNAMIC, and a dropped answer is the forward's, not the callback's.
 */
static int VmForwardFolded(ph7_context *pCtx)
{
	const SyString *pName = &pCtx->pFunc->sName;
	if( (pCtx->iFlags & PH7_CTX_CALL_CT_BOUND) == 0 ){
		return 0;
	}
	return (pName->nByte == sizeof("call_user_func") - 1
	        && SyStrnicmp(pName->zString,"call_user_func",pName->nByte) == 0)
	    || (pName->nByte == sizeof("call_user_func_array") - 1
	        && SyStrnicmp(pName->zString,"call_user_func_array",pName->nByte) == 0);
}
/*
 * Arm the latches the callback's OP_CALL consumes, and answer whether the forward was
 * folded: only a folded one binds its callback under the caller's strict_types, since a
 * real internal call leaves php no calling file to take the mode from.
 */
static int VmForwardArm(ph7_context *pCtx,const ph7_value *pCallable)
{
	ph7_vm *pVm = pCtx->pVm;
	if( VmForwardFolded(pCtx) ){
		/* php's compiler rewrites the forward into a direct call of the callback, so
		 * a DROPPED answer here is a dropped answer for the callback: hand the bit
		 * on, one call deep. */
		pVm->bDiscardCallback = pVm->bHostDiscard;
		pVm->bDynamicForward = VmForwardIsDynamic(pCallable);
		return 1;
	}
	pVm->bDiscardCallback = 0;
	pVm->bDynamicForward = 1;
	pVm->pNativeFrameName = &pCtx->pFunc->sName;
	return 0;
}
/*
 * The bound forward's reason, with the throw an AUTOLOADER raises while the screen
 * looks for the class held back: ZEND_INIT_USER_CALL raises its own TypeError whatever
 * is already pending, so the autoloader's exception comes out as that TypeError's
 * previous. (A function's parameter screen stops at the autoloader's throw instead.)
 */
static sxi32 VmForwardReasonFenced(ph7_context *pCtx,ph7_value *pCb)
{
	ph7_vm *pVm = pCtx->pVm;
	sxi32 nBrcIn = pVm->nBoundaryRc;
	sxu32 nFenceIn = pVm->nThrowFence;
	ph7_class_instance *pExcIn = pVm->pFencedExc;
	ph7_class_instance *pExc;
	char zReason[256];
	const char *zWhy;
	sxi32 rc;
	pVm->pFencedExc = 0;
	pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
	zWhy = PH7_VmCallableReason(pVm,pCb,zReason,sizeof(zReason));
	pVm->nThrowFence = nFenceIn;
	pExc = pVm->pFencedExc;
	pVm->pFencedExc = pExcIn;
	if( pVm->nBoundaryRc == PH7_ABORT && nBrcIn != PH7_ABORT ){
		if( pExc ){
			PH7_ClassInstanceUnref(pExc);
		}
		return PH7_ABORT;
	}
	if( pExc == 0 ){
		if( zWhy == 0 ){
			return PH7_OK;
		}
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #1 ($callback) must be a valid callback, %s",ph7_function_name(pCtx),zWhy);
	}
	pVm->nBoundaryRc = nBrcIn; /* nothing was caught in place: nothing to route */
	if( zWhy == 0 ){
		/* (the class came after all: the exception leaves alone) */
		rc = VmThrowException(pVm,pExc);
	}else{
		rc = PH7_VmThrowExceptionPrev(pCtx,pExc,"TypeError",
			"%s(): Argument #1 ($callback) must be a valid callback, %s",ph7_function_name(pCtx),zWhy);
	}
	PH7_ClassInstanceUnref(pExc);
	return rc;
}
/*
 * Screen a forward's callback. A call php's compiler bound (PH7_CTX_CALL_CT_BOUND) is
 * compiled into ZEND_INIT_USER_CALL, and it is that opcode which resolves the callable: an
 * error handler throwing on the scope deprecation leaves no reason behind, so php raises
 * `must be a valid callback, (null)` with the handler's exception as its previous. Any other
 * shape runs the function's own parameter screen, where the handler's exception is bare.
 */
static sxi32 VmForwardScreen(ph7_context *pCtx,ph7_value *pCb)
{
	ph7_class_instance *pExc;
	VmNativeCall *pRec = pCtx->pVm->pNativeCall;
	sxi32 rc;
	if( pRec && pRec->pName == &pCtx->pFunc->sName && VmForwardFolded(pCtx) ){
		/* A folded forward is no call in php, so it has no frame of its own for a
		 * trace to show: not under this screen's refusal, and not above whatever
		 * its callback runs (VmNativeCall.bElided). */
		pRec->bElided = 1;
	}
	if( (pCtx->iFlags & PH7_CTX_CALL_CT_BOUND) == 0 ){
		return PH7_CheckCallbackArg(pCtx,pCb,1,"callback",0);
	}
	PH7_VmCbScreenEnter(pCtx->pVm);
	rc = PH7_VmCallableDeprecationFenced(pCtx->pVm,pCb,&pExc);
	if( pExc ){
		rc = PH7_VmThrowExceptionPrev(pCtx,pExc,"TypeError",
			"%s(): Argument #1 ($callback) must be a valid callback, (null)",ph7_function_name(pCtx));
		PH7_ClassInstanceUnref(pExc);
	}else if( rc == PH7_OK ){
		rc = VmForwardReasonFenced(pCtx,pCb);
	}
	PH7_VmCbScreenLeave(pCtx->pVm);
	return rc;
}
/*
 * Does the code that called this internal function run in a class scope? php asks it of
 * the frame IMMEDIATELY above (prev_execute_data), never walking past it: a userland
 * frame answers its own scope (a method's class, a closure's creation-site or bound
 * scope), and an internal caller answers ITS class -- so array_map() has none while
 * ReflectionFunction::invoke() has one wherever it is called from. A call_user_func php's
 * compiler folded is no frame, so the walk steps over it.
 */
static int VmCallerHasClassScope(ph7_context *pCtx)
{
	VmNativeCall *pRec = pCtx->pVm->pNativeCall;
	VmNativeCall *pPrev;
	if( pRec && pRec->pName == &pCtx->pFunc->sName ){
		for( pPrev = pRec->pPrev ; pPrev && pPrev->bElided ; pPrev = pPrev->pPrev ){
		}
		if( pPrev && pPrev->pFrame == pRec->pFrame ){
			/* Entered with no userland activation in between: an internal caller. */
			return pPrev->pClass != 0;
		}
	}
	if( (pCtx->pVm->pFrame->iFlags & (VM_FRAME_FIBER|VM_FRAME_EXCEPTION))
			== (VM_FRAME_FIBER|VM_FRAME_EXCEPTION) ){
		/* Run AS a fiber's body, on the trampoline's transparent frame: php's caller
		 * is the fiber's own entry frame, which has no scope wherever it was started. */
		return 0;
	}
	return PH7_VmPeekDeclaringClass(pCtx->pVm) != 0;
}
/* forward_static_call() and forward_static_call_array() are call_user_func() and
 * call_user_func_array() plus php's late-static-binding hand-off: arm it for the
 * one dispatch they are about to make (consumed in VmCallUserFunctionMapped). */
static void VmForwardStaticArm(ph7_context *pCtx)
{
	SyString *pName = &pCtx->pFunc->sName;
	pCtx->pVm->bForwardStatic = pName->nByte >= sizeof("forward_static_call") - 1
		&& SyStrnicmp(pName->zString,"forward_static_call",sizeof("forward_static_call") - 1) == 0;
}
PH7_PRIVATE int vm_builtin_call_user_func(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value sResult; /* Store callback return value here */
	sxi32 rc;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	{
		/* php validates the callback BEFORE calling anything; the dispatcher below would
		 * otherwise answer NULL in silence for an unresolvable one. */
		sxi32 rcCb = VmForwardScreen(pCtx,apArg[0]);
		if( rcCb != PH7_OK ){
			return rcCb;
		}
	}
	if( pCtx->pFunc->sName.nByte == sizeof("forward_static_call") - 1
	    && SyStrnicmp(pCtx->pFunc->sName.zString,"forward_static_call",pCtx->pFunc->sName.nByte) == 0
	    && !VmCallerHasClassScope(pCtx) ){
		/* Refused after the callback screen, as php's body does after its ZPP. Only this
		 * one of the two forwards asks; forward_static_call_array() runs anywhere. */
		return PH7_VmThrowException(pCtx,"Error",
			"Cannot call forward_static_call() when no class scope is active");
	}
	PH7_MemObjInit(pCtx->pVm,&sResult);
	sResult.nIdx = SXU32_HIGH; /* Mark as constant */
	/* php passes call_user_func()'s arguments BY VALUE: warn on a by-ref formal and copy */
	rc = PH7_VmCufDropByRefArgs(pCtx,apArg[0],nArg - 1,&apArg[1],
		(pCtx->pArgMap && pCtx->pArgMap->bHasNamed && pCtx->pArgMap->nTotal > 1)
			? &pCtx->pArgMap->aNames[1] : 0);
	if( rc != SXRET_OK ){
		PH7_MemObjRelease(&sResult);
		return rc;
	}
	/* Try to invoke the callback. If the call_user_func() call site used
	 * name: arguments (e.g. call_user_func('f', b: 9)), forward them to the
	 * callback. The inner call's argument i is the outer argument i+1 (outer
	 * argument 0 is the callback), so the inner name array is simply the outer
	 * names shifted by one — no copy needed: VmResolveNamedArgs treats any index
	 * >= nTotal as positional, so a shorter map covers the callback's args. */
	if( pCtx->pArgMap && pCtx->pArgMap->bHasNamed && nArg > 1 ){
		VmCallArgMap *pOuter = pCtx->pArgMap;
		VmCallArgMap sInner;
		/* Zero first: a field added to the map must read as unset when
		 * forwarded, not as stack garbage. */
		SyZero(&sInner,sizeof(sInner));
		sInner.bHasNamed = 1;
		sInner.bIsNamespaced = 0;
		/* Named args to call_user_func coerce in WEAK mode even from a
		 * strict_types=1 caller (verified vs php 8.5.7): a name: argument
		 * collected into the variadic and re-spread loses the strict context.
		 * call_user_func_array does NOT share this quirk (it stays strict). */
		sInner.bStrict = 0;
		sInner.nTotal = pOuter->nTotal > 1 ? pOuter->nTotal - 1 : 0;
		sInner.aNames = sInner.nTotal > 0 ? &pOuter->aNames[1] : 0;
		/* A `name:` argument is one php's compiler does not fold, so this is
		 * always a real internal call (VmForwardFolded). */
		VmForwardArm(pCtx,apArg[0]);
		VmForwardStaticArm(pCtx);
		rc = PH7_VmCallUserFunctionWithMap(pCtx->pVm,apArg[0],nArg - 1,&apArg[1],&sResult,&sInner);
	}else{
		/* call_user_func is one of php's two FORWARDS: once folded, the callback binds
		 * under the mode of the file that wrote the call_user_func, not weakly like every
		 * other internal callback. Carry that one bit on a map of its own — the positional
		 * wrapper would latch the call weak (which is right for array_map and every
		 * other internal invocation, and wrong here). */
		VmCallArgMap sFwd;
		SyZero(&sFwd,sizeof(sFwd));
		sFwd.bStrict = (VmForwardArm(pCtx,apArg[0]) && pCtx->pArgMap && pCtx->pArgMap->bStrict) ? 1 : 0;
		VmForwardStaticArm(pCtx);
		rc = PH7_VmCallUserFunctionWithMap(pCtx->pVm,apArg[0],nArg - 1,&apArg[1],&sResult,&sFwd);
	}
	/* The latches are consumed by the OP_CALL the dispatch builds; clear them for
	 * the paths that never reach one, so they cannot describe some later call. */
	pCtx->pVm->bDiscardCallback = 0;
	pCtx->pVm->bDynamicForward = 0;
	pCtx->pVm->bForwardStatic = 0;
	if( rc == PH7_EXCEPTION ){
		/* The callback raised: propagate so the OP_CALL dispatcher unwinds
		 * through the nearest try/catch instead of returning FALSE. */
		PH7_MemObjRelease(&sResult);
		return PH7_EXCEPTION;
	}
	if( rc != SXRET_OK ){
		/* An error occured while invoking the given callback [i.e: not defined] */
		ph7_result_bool(pCtx,0); /* return false */
	}else{
		/* Callback result */
		ph7_result_value(pCtx,&sResult); /* Will make it's own copy */
	}
	PH7_MemObjRelease(&sResult);
	return PH7_OK;
}
/*
 * value call_user_func_array(callable $callback,array $param_arr)
 *  Call a callback with an array of parameters.
 * Parameter
 *  $callback
 *   The callable to be called.
 * $param_arr
 *  The parameters to be passed to the callback, as an indexed array.
 * Return
 *  Returns the return value of the callback, or FALSE on error.
 */
PH7_PRIVATE int vm_builtin_call_user_func_array(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_hashmap_node *pEntry; /* Current hashmap entry */
	ph7_value *pValue,sResult;/* Store callback return value here */
	ph7_hashmap *pMap;        /* Target hashmap */
	SySet aArg;               /* Argument value pointers */
	SyString *aNames = 0;     /* Name map, lazily allocated when a string key appears */
	ph7_hashmap_node **apNode = 0; /* Per-position node: is this element a REFERENCE? */
	sxu8 *aKeepRef = 0;       /* Per-position: a reference element a __call keeps whole */
	ph7_value *aCopy = 0;     /* The plain elements' copies: php hands a callee a VALUE */
	sxu32 nCopy = 0;
	sxu32 nSlot = 0;          /* Number of collected arguments */
	int bFolded;              /* php's compiler folded this forward (VmForwardFolded) */
	sxi32 rc;
	sxu32 n;
	if( nArg < 2 || !ph7_value_is_array(apArg[1]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	{
		sxi32 rcCb = VmForwardScreen(pCtx,apArg[0]);
		if( rcCb != PH7_OK ){
			return rcCb;
		}
	}
	PH7_MemObjInit(pCtx->pVm,&sResult);
	sResult.nIdx = SXU32_HIGH; /* Mark as constant */
	/* Initialize the arguments container */
	SySetInit(&aArg,&pCtx->pVm->sAllocator,sizeof(ph7_value *));
	/* Turn hashmap entries into callback arguments. A string key becomes a
	 * named argument (PHP 8: call_user_func_array($cb, ['b' => 9])), an integer
	 * key stays positional. The name map points straight at each node's key
	 * blob: the source array stays pinned on the operand stack for the whole
	 * call, so the blobs outlive argument binding. A pure list array (no string
	 * keys) never allocates aNames and takes the plain positional path. */
	pMap = (ph7_hashmap *)apArg[1]->x.pOther;
	pEntry = pMap->pFirst; /* First inserted entry */
	for( n = 0 ; n < pMap->nEntry ; n++ ){
		/* Extract node value */
		if( (pValue = (ph7_value *)PH7_MemObjAt(&pCtx->pVm->aMemObj,pEntry->nValIdx)) != 0 ){
			if( pEntry->iType == HASHMAP_BLOB_NODE ){
				if( aNames == 0 ){
					/* First string key: allocate the whole map, zeroed so every
					 * not-yet-seen slot defaults to positional. */
					aNames = (SyString *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,pMap->nEntry * sizeof(SyString));
					if( aNames == 0 ){
						SySetRelease(&aArg);
						PH7_MemObjRelease(&sResult);
						if( apNode ){
							SyMemBackendFree(&pCtx->pVm->sAllocator,apNode);
						}
						if( aCopy ){
							for( n = 0 ; n < nCopy ; n++ ){
								PH7_MemObjRelease(&aCopy[n]);
							}
							SyMemBackendFree(&pCtx->pVm->sAllocator,aCopy);
						}
						return PH7_ContextMemoryError(pCtx);
					}
					SyZero(aNames,pMap->nEntry * sizeof(SyString));
				}
				SyStringInitFromBuf(&aNames[nSlot],SyBlobData(&pEntry->xKey.sKey),SyBlobLength(&pEntry->xKey.sKey));
			}
			if( apNode == 0 ){
				apNode = (ph7_hashmap_node **)SyMemBackendAlloc(&pCtx->pVm->sAllocator,
					pMap->nEntry * sizeof(ph7_hashmap_node *));
				if( apNode ){
					SyZero(apNode,pMap->nEntry * sizeof(ph7_hashmap_node *));
				}
			}
			if( apNode ){
				apNode[nSlot] = pEntry;
			}
			if( !PH7_HashmapNodeIsRef(pEntry) ){
				/* A plain element is passed as a COPY: a by-reference parameter (or a
				 * builtin's prefer-ref one, array_multisort) works on that copy and the
				 * caller's array is left alone. Only an element that is itself a
				 * reference (`[&$v]`) reaches the callee as that reference. */
				if( aCopy == 0 ){
					aCopy = (ph7_value *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,
						pMap->nEntry * sizeof(ph7_value));
				}
				if( aCopy ){
					ph7_value *pCopy = &aCopy[nCopy++];
					PH7_MemObjInit(pCtx->pVm,pCopy);
					PH7_MemObjStore(pValue,pCopy);
					pCopy->nIdx = SXU32_HIGH;
					pCopy->iFlags |= MEMOBJ_AUX_CUFVAL; /* a copy made on purpose */
					pValue = pCopy;
				}
			}
			SySetPut(&aArg,(const void *)&pValue);
			nSlot++;
		}
		/* Point to the next entry */
		pEntry = pEntry->pPrev; /* Reverse link */
	}
	/* php honours a by-REFERENCE parameter here only when the argument-array ELEMENT is
		 * itself a reference; a plain element is copied, and php says so. The values were
		 * already php-exact (the callee aliases the array's own element) — the diagnostic
		 * was the whole gap. Raised before the invoke, which is where php raises it. */
	if( apNode ){
		PH7_VmWarnByRefArgsGivenValue(pCtx->pVm,apArg[0],(int)nSlot,apNode,aNames);
		for( n = 0 ; n < nSlot ; n++ ){
			if( apNode[n] && PH7_HashmapNodeIsRef(apNode[n]) ){
				if( aKeepRef == 0 ){
					aKeepRef = (sxu8 *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,nSlot);
					if( aKeepRef == 0 ){
						break;
					}
					SyZero(aKeepRef,nSlot);
				}
				aKeepRef[n] = 1;
			}
		}
		SyMemBackendFree(&pCtx->pVm->sAllocator,apNode);
		apNode = 0;
	}
	/* Try to invoke the callback. Like call_user_func, this is a php FORWARD, and
	 * folded or not it arms the same latches. */
	bFolded = VmForwardArm(pCtx,apArg[0]);
	if( aNames ){
		VmCallArgMap sMap;
		SyZero(&sMap,sizeof(sMap)); /* new map fields must read unset, not stack garbage */
		sMap.bHasNamed = 1;
		sMap.bIsNamespaced = 0;
		/* Coercion strictness follows the caller's file; the OP_CALL dispatcher
		 * forwards the call site's map on pArgMap (0 only at non-OP_CALL sites). */
		sMap.bStrict = (bFolded && pCtx->pArgMap) ? pCtx->pArgMap->bStrict : 0;
		sMap.nTotal = nSlot;
		sMap.aNames = aNames;
		sMap.aKeepRef = aKeepRef;
		VmForwardStaticArm(pCtx);
		rc = PH7_VmCallUserFunctionWithMap(pCtx->pVm,apArg[0],(int)nSlot,
			(ph7_value **)SySetBasePtr(&aArg),&sResult,&sMap);
		SyMemBackendFree(&pCtx->pVm->sAllocator,aNames);
	}else{
		/* The other FORWARD: same rule as call_user_func above — the caller's file
		 * mode reaches the callback, where every other internal invocation is weak. */
		VmCallArgMap sFwd;
		SyZero(&sFwd,sizeof(sFwd));
		sFwd.bStrict = (bFolded && pCtx->pArgMap && pCtx->pArgMap->bStrict) ? 1 : 0;
		sFwd.aKeepRef = aKeepRef;
		VmForwardStaticArm(pCtx);
		rc = PH7_VmCallUserFunctionWithMap(pCtx->pVm,apArg[0],(int)nSlot,
			(ph7_value **)SySetBasePtr(&aArg),&sResult,&sFwd);
	}
	if( aKeepRef ){
		SyMemBackendFree(&pCtx->pVm->sAllocator,aKeepRef);
	}
	if( aCopy ){
		for( n = 0 ; n < nCopy ; n++ ){
			PH7_MemObjRelease(&aCopy[n]);
		}
		SyMemBackendFree(&pCtx->pVm->sAllocator,aCopy);
	}
	pCtx->pVm->bDiscardCallback = 0;   /* see the call_user_func sibling */
	pCtx->pVm->bDynamicForward = 0;
	pCtx->pVm->bForwardStatic = 0;
	if( rc == PH7_EXCEPTION ){
		/* The callback raised: propagate so the OP_CALL dispatcher unwinds. */
		PH7_MemObjRelease(&sResult);
		SySetRelease(&aArg);
		return PH7_EXCEPTION;
	}
	if( rc != SXRET_OK ){
		/* An error occured while invoking the given callback [i.e: not defined] */
		ph7_result_bool(pCtx,0); /* return false */
	}else{
		/* Callback result */
		ph7_result_value(pCtx,&sResult); /* Will make it's own copy */
	}
	/* Cleanup the mess left behind */
	PH7_MemObjRelease(&sResult);
	SySetRelease(&aArg);
	return PH7_OK;
}

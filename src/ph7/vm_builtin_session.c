/**
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include <time.h>
#ifndef PH7_DISABLE_BUILTIN_FUNC
#ifndef PH7_DISABLE_DISK_IO
/*
 * Sessions: file-backed session_* functions over the $_SESSION superglobal.
 *
 * This was an embedded-PHP chunk holding its state on a private `__SessS` class
 * with five static properties, plus five `__sess_*` PHP helpers. All six names
 * are gone: the state is on the VM (pVm->iSessStatus / sSessId / sSessName /
 * sSessPath) and the functions are these C routines. Moving the
 * state off a PHP class also decoupled the INI subsystem, which used to reach
 * into `__SessS::$name` / `$path` to live-wire session.name / session.save_path
 * and now reads the same VM fields.
 *
 * Session files keep php's DEFAULT "php" serialize-handler format
 * (`key|<serialized>` runs), so they still interoperate with a stock php install
 * both ways. The primitives that format needs -- serialize/unserialize -- and the
 * file IO are reached by CALLING the engine's own builtins by name rather than
 * duplicating them here: one mechanism (VmSessCall) for all of them, which is
 * also what keeps the stream-wrapper behaviour of file_get_contents/file_put_contents
 * identical to what the chunk had.
 */

/* php's session_status() values (PHP_SESSION_DISABLED is never reported here). */
#define VM_SESSION_NONE   1
#define VM_SESSION_ACTIVE 2

/*
 * Call an engine builtin by name. The session logic is a thin layer over
 * serialize/unserialize/file IO, and re-implementing those in C would fork
 * behaviour that has to stay identical (stream wrappers, the serialize grammar).
 */
static sxi32 VmSessCall(ph7_vm *pVm,const char *zFunc,int nArg,ph7_value **apArg,ph7_value *pResult)
{
	ph7_value sName;
	SyString sStr;
	sxi32 rc;
	PH7_MemObjInit(pVm,&sName);
	SyStringInitFromBuf(&sStr,zFunc,SyStrlen(zFunc));
	PH7_MemObjInitFromString(pVm,&sName,&sStr);
	rc = PH7_VmCallUserFunction(&(*pVm),&sName,nArg,apArg,pResult);
	PH7_MemObjRelease(&sName);
	return rc;
}
static void VmSessStrArg(ph7_vm *pVm,ph7_value *pOut,const char *zVal,sxu32 nVal)
{
	SyString sStr;
	PH7_MemObjInit(pVm,pOut);
	SyStringInitFromBuf(&sStr,zVal,nVal);
	PH7_MemObjInitFromString(pVm,pOut,&sStr);
}
/*
 * php's PS_OPEN_FUNC(files) reading of session.save_path: `[N;[MODE;]]DIR`. Up
 * to two `;`-separated words come off the front -- a third `;` stays part of
 * DIR -- the first a decimal subdirectory DEPTH, the second an octal file MODE
 * (default 0600), each read the strtol way (leading spaces, a sign, digits up
 * to the first other byte). A mode outside 0..07777 is php's refusal to open
 * the store. Answers 0, or -1 for that refusal; *pnBase is where DIR begins.
 */
static sxi64 VmSessStrtol(const char *z,sxu32 n,int iBase)
{
	sxu32 i = 0;
	sxi64 v = 0;
	int bNeg = 0;
	while( i < n && (z[i] == ' ' || z[i] == '\t' || z[i] == '\n' || z[i] == '\r'
	 || z[i] == '\f' || z[i] == '\v') ){
		i++;
	}
	if( i < n && (z[i] == '-' || z[i] == '+') ){
		bNeg = z[i] == '-';
		i++;
	}
	for( ; i < n ; i++ ){
		int d;
		if( z[i] >= '0' && z[i] <= '9' ){
			d = z[i] - '0';
		}else{
			break;
		}
		if( d >= iBase ){
			break;
		}
		if( v < ((sxi64)1 << 50) ){
			v = v * iBase + d;
		}
	}
	return bNeg ? -v : v;
}
static int VmSessPathSpec(ph7_vm *pVm,sxu32 *pnDepth,int *piMode,sxu32 *pnBase)
{
	const char *z = (const char *)SyBlobData(&pVm->sSessPath);
	sxu32 n = SyBlobLength(&pVm->sSessPath);
	sxu32 aStart[3],aLen[3],i,nStart = 0;
	int argc = 0;
	*pnDepth = 0;
	*piMode = 0600;
	*pnBase = 0;
	for( i = 0 ; i < n && argc < 2 ; i++ ){
		if( z[i] == ';' ){
			aStart[argc] = nStart;
			aLen[argc] = i - nStart;
			argc++;
			nStart = i + 1;
		}
	}
	aStart[argc] = nStart;
	aLen[argc] = n - nStart;
	argc++;
	if( argc > 1 ){
		sxi64 iDepth = VmSessStrtol(&z[aStart[0]],aLen[0],10);
		/* php keeps it in a size_t: a negative depth is a huge one */
		*pnDepth = iDepth < 0 || iDepth > 0x7fffffff ? 0x7fffffffu : (sxu32)iDepth;
	}
	if( argc > 2 ){
		sxi64 iMode = VmSessStrtol(&z[aStart[1]],aLen[1],8);
		if( iMode < 0 || iMode > 07777 ){
			return -1;
		}
		*piMode = (int)iMode;
	}
	*pnBase = aStart[argc - 1];
	return 0;
}
/*
 * The directory the files handler stores in: session.save_path's DIR part, or
 * when the directive is empty, sys_get_temp_dir() with any trailing slash
 * removed -- php's mod_files resolves it there and nowhere else, so
 * session_save_path(), ini_get() and a user handler's open() still see "".
 */
static void VmSessDir(ph7_vm *pVm,SyBlob *pOut)
{
	ph7_value sRes;
	SyBlobReset(pOut);
	if( SyBlobLength(&pVm->sSessPath) > 0 ){
		sxu32 nDepth,nBase;
		int iMode;
		VmSessPathSpec(pVm,&nDepth,&iMode,&nBase);
		SyBlobAppend(pOut,(const char *)SyBlobData(&pVm->sSessPath) + nBase,
			SyBlobLength(&pVm->sSessPath) - nBase);
		return;
	}
	PH7_MemObjInit(pVm,&sRes);
	if( VmSessCall(pVm,"sys_get_temp_dir",0,0,&sRes) == SXRET_OK ){
		const char *zTmp = (const char *)SyBlobData(&sRes.sBlob);
		sxu32 nTmp = SyBlobLength(&sRes.sBlob);
		while( nTmp > 0 && zTmp[nTmp-1] == '/' ){ nTmp--; }
		SyBlobAppend(pOut,zTmp,nTmp);
	}
	PH7_MemObjRelease(&sRes);
}
/* php joins the save path and the file name with PHP_DIR_SEPARATOR, which a
 * warning naming the file shows: a backslash on Windows. */
#ifdef __WINNT__
#define VM_SESS_FILE_PREFIX "\\sess_"
#else
#define VM_SESS_FILE_PREFIX "/sess_"
#endif
/*
 * php's ps_files_path_create(): "<dir>/sess_<id>", or with a depth of N
 * "<dir>/<c1>/.../<cN>/sess_<id>" -- one directory per leading character of
 * the id, which php never creates. An id no longer than the depth names no
 * file: pOut is left EMPTY then, and the store's open reports it.
 */
static void VmSessPathFor(ph7_vm *pVm,const char *zId,sxu32 nId,SyBlob *pOut)
{
	sxu32 nDepth = 0,nBase,i;
	int iMode;
	if( SyBlobLength(&pVm->sSessPath) > 0 ){
		VmSessPathSpec(pVm,&nDepth,&iMode,&nBase);
	}
	if( nDepth > 0 && nId <= nDepth ){
		SyBlobReset(pOut);
		return;
	}
	VmSessDir(pVm,pOut);
	for( i = 0 ; i < nDepth ; i++ ){
		SyBlobAppend(pOut,VM_SESS_FILE_PREFIX,1);   /* the separator alone */
		SyBlobAppend(pOut,&zId[i],1);
	}
	SyBlobAppend(pOut,VM_SESS_FILE_PREFIX,sizeof(VM_SESS_FILE_PREFIX)-1);
	SyBlobAppend(pOut,zId,nId);
}
/* "<save_path>/sess_<id>" for the session's own id */
static void VmSessFile(ph7_vm *pVm,SyBlob *pOut)
{
	VmSessPathFor(pVm,(const char *)SyBlobData(&pVm->sSessId),SyBlobLength(&pVm->sSessId),pOut);
}
/* php's PS_MAX_SID_LENGTH: the longest id it will read or make. */
#define VM_SESS_MAX_ID 256

/*
 * A fresh id: 32 characters over php's 4-bits-per-character alphabet, which is
 * lowercase hex. The two directives that would widen either number,
 * session.sid_length and session.sid_bits_per_character, are DEPRECATED in php 8.4
 * — the scope policy does not carry php's deprecated surface, so php's defaults are the only
 * shape here and an id made by either engine reads the same way to the other.
 */
static void VmSessGenId(ph7_vm *pVm,SyBlob *pOut)
{
	static const char zAlpha[] = "0123456789abcdef";
	unsigned char zRaw[32];
	int i;
	SyBlobReset(pOut);
	SyRandomness(&pVm->sPrng,zRaw,sizeof(zRaw));
	for( i = 0 ; i < 32 ; i++ ){
		char c = zAlpha[zRaw[i] & 15];
		SyBlobAppend(pOut,&c,1);
	}
}
/*
 * php's php_session_valid_key(): an id is 1..256 bytes of A-Z, a-z, 0-9, "-", ",".
 * The id names a FILE in the save path, which is why the set is this small.
 */
static int VmSessIdValid(const char *z,sxu32 n)
{
	sxu32 i;
	if( n < 1 || n > VM_SESS_MAX_ID ){
		return 0;
	}
	for( i = 0 ; i < n ; i++ ){
		char c = z[i];
		if( !((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z')
		   || (c >= 'A' && c <= 'Z') || c == ',' || c == '-') ){
			return 0;
		}
	}
	return 1;
}
/*
 * The bytes php drops an id for WITHOUT a word, before it ever validates it: the
 * ones that would break the Set-Cookie header or a log line it lands in. An id
 * carrying one is thrown away and a fresh one made, where any other invalid
 * character is reported and refuses the start outright.
 */
static int VmSessIdDangerous(const char *z,sxu32 n)
{
	sxu32 i;
	for( i = 0 ; i < n ; i++ ){
		if( SyByteFind("\r\n\t <>'\"\\",sizeof("\r\n\t <>'\"\\")-1,z[i],0) == SXRET_OK ){
			return 1;
		}
	}
	return 0;
}
/*
 * Read the session file into pOut, answering FALSE when there is none.
 *
 * The existence check is not an optimization: file_get_contents() warns on a
 * missing path, and a first-ever session_start() has no file yet -- the PHP chunk
 * guarded the read with file_exists() for exactly this reason.
 */
static int VmSessReadFile(ph7_vm *pVm,SyBlob *pFile,ph7_value *pOut)
{
	ph7_value sPath,sExists;
	ph7_value *apA[1];
	int bOk;
	VmSessStrArg(pVm,&sPath,(const char *)SyBlobData(pFile),SyBlobLength(pFile));
	PH7_MemObjInit(pVm,&sExists);
	apA[0] = &sPath;
	VmSessCall(pVm,"file_exists",1,apA,&sExists);
	/* PH7_MemObjToBool converts IN PLACE and answers a STATUS, not the boolean --
	 * the value lands in x.iVal. Reading its return as the answer makes every
	 * existence check false, which silently empties the session on every reload. */
	PH7_MemObjToBool(&sExists);
	bOk = sExists.x.iVal != 0;
	PH7_MemObjRelease(&sExists);
	if( bOk ){
		VmSessCall(pVm,"file_get_contents",1,apA,pOut);
		bOk = (pOut->iFlags & MEMOBJ_STRING) != 0;
	}
	PH7_MemObjRelease(&sPath);
	return bOk;
}
/*
 * Delete the session file if it is there. Same reason the read is guarded:
 * unlink() warns on a missing path, and destroying a session that was never
 * written (or regenerating an id before the first write) is normal.
 */
static void VmSessUnlinkIfExists(ph7_vm *pVm,SyBlob *pFile)
{
	ph7_value sPath,sExists;
	ph7_value *apA[1];
	VmSessStrArg(pVm,&sPath,(const char *)SyBlobData(pFile),SyBlobLength(pFile));
	PH7_MemObjInit(pVm,&sExists);
	apA[0] = &sPath;
	VmSessCall(pVm,"file_exists",1,apA,&sExists);
	PH7_MemObjToBool(&sExists);
	if( sExists.x.iVal ){
		VmSessCall(pVm,"unlink",1,apA,0);
	}
	PH7_MemObjRelease(&sExists);
	PH7_MemObjRelease(&sPath);
}
/* Let go of the array an `unset($_SESSION)` left only the session holding. */
static void VmSessDropHeld(ph7_vm *pVm)
{
	if( pVm->nSessHeldIdx != SXU32_HIGH ){
		sxu32 nIdx = pVm->nSessHeldIdx;
		pVm->nSessHeldIdx = SXU32_HIGH;
		VmUnpinMemObjSlot(&(*pVm),nIdx);
	}
}
/*
 * The session's data: $_SESSION -- or, after `unset($_SESSION)` on an active
 * session, the array the session still holds (PH7_VmSuperUnset), which is what
 * php saves. NULL when the superglobal is somehow absent.
 */
static ph7_value * VmSessArray(ph7_vm *pVm)
{
	if( pVm->nSessHeldIdx != SXU32_HIGH ){
		if( pVm->iSessStatus == VM_SESSION_ACTIVE ){
			return (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pVm->nSessHeldIdx);
		}
		VmSessDropHeld(pVm);
	}
	return PH7_VmExtractSuper(&(*pVm),"_SESSION",sizeof("_SESSION")-1);
}
/*
 * php's three session serialize handlers (session.serialize_handler).
 *
 * `php` is a run of `key|<serialized value>`, `php_binary` the same with a
 * one-byte key LENGTH in place of the delimiter, and `php_serialize` one
 * serialize() of the whole array. The first two therefore cannot spell every
 * $_SESSION key, and php drops what they cannot spell rather than writing a
 * payload it could not read back.
 */
#define VM_SESS_SER_PHP       0
#define VM_SESS_SER_BINARY    1
#define VM_SESS_SER_SERIALIZE 2
/* php's PS_BIN_MAX: php_binary holds the key length in ONE byte with 0x80 taken
 * as its PS_BIN_UNDEF marker, so 127 bytes is the longest key it can name. */
#define VM_SESS_BIN_MAX       127

/*
 * Which serializer is configured, or -1 for a name php has no handler for.
 * ini_set() refuses an unknown one, so only the php.ini/-d path can arm it -- and
 * session_start() is where php reports it and refuses to start.
 */
static int VmSessSerializerOrErr(ph7_vm *pVm)
{
	SyBlob sVal;
	const char *zVal;
	sxu32 nVal;
	int iRet = -1;
	SyBlobInit(&sVal,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"session.serialize_handler",&sVal);
	zVal = (const char *)SyBlobData(&sVal);
	nVal = SyBlobLength(&sVal);
	if( nVal == sizeof("php")-1 && SyMemcmp(zVal,"php",nVal) == 0 ){
		iRet = VM_SESS_SER_PHP;
	}else if( nVal == sizeof("php_binary")-1 && SyMemcmp(zVal,"php_binary",nVal) == 0 ){
		iRet = VM_SESS_SER_BINARY;
	}else if( nVal == sizeof("php_serialize")-1 && SyMemcmp(zVal,"php_serialize",nVal) == 0 ){
		iRet = VM_SESS_SER_SERIALIZE;
	}
	SyBlobRelease(&sVal);
	return iRet;
}
/*
 * Whether session.save_handler names a store this build has: `files`, and the
 * `user` one session_set_save_handler() installs. php resolves it (PS(mod)) when
 * the request starts; an unknown name leaves the module DISABLED.
 */
static int VmSessModuleKnown(ph7_vm *pVm)
{
	SyBlob sVal;
	const char *zVal;
	sxu32 nVal;
	int bKnown;
	SyBlobInit(&sVal,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"session.save_handler",&sVal);
	zVal = (const char *)SyBlobData(&sVal);
	nVal = SyBlobLength(&sVal);
	/* php's module lookup ignores case */
	bKnown = (nVal == sizeof("files")-1 && SyStrnicmp(zVal,"files",nVal) == 0)
	      || (nVal == sizeof("user")-1 && SyStrnicmp(zVal,"user",nVal) == 0);
	SyBlobRelease(&sVal);
	return bKnown;
}
/* php's php_session_disabled: no store, or no serializer, by that name */
static int VmSessDisabled(ph7_vm *pVm)
{
	return !VmSessModuleKnown(pVm) || VmSessSerializerOrErr(pVm) < 0;
}
static int VmSessSerializer(ph7_vm *pVm)
{
	int iRet = VmSessSerializerOrErr(pVm);
	return iRet < 0 ? VM_SESS_SER_PHP : iRet;
}
/* serialize() one value through the engine's own builtin. */
static void VmSessSerializeValue(ph7_vm *pVm,ph7_value *pVal,SyBlob *pOut)
{
	ph7_value sSer;
	ph7_value *apArg[1];
	PH7_MemObjInit(pVm,&sSer);
	apArg[0] = pVal;
	VmSessCall(pVm,"serialize",1,apArg,&sSer);
	SyBlobAppend(pOut,SyBlobData(&sSer.sBlob),SyBlobLength(&sSer.sBlob));
	PH7_MemObjRelease(&sSer);
}
/*
 * Serialize $_SESSION into pOut with the configured handler. Answers 0 when php
 * refuses the payload outright -- the `php` handler's key carrying its own
 * delimiter -- having raised the diagnostic under zWho, which is the whole prefix
 * php puts on it: "session_encode()", "session_write_close()" or, from the
 * request-shutdown writer, "PHP Request Shutdown".
 */
static int VmSessEncode(ph7_vm *pVm,SyBlob *pOut,const char *zWho)
{
	ph7_value *pSess = VmSessArray(pVm);
	ph7_hashmap *pMap;
	ph7_hashmap_node *pNode;
	int iSer = VmSessSerializer(pVm);
	sxu32 n;
	SyBlobReset(pOut);
	if( pSess == 0 || (pSess->iFlags & MEMOBJ_HASHMAP) == 0 ){
		return 1;
	}
	if( iSer == VM_SESS_SER_SERIALIZE ){
		/* One serialize() of the array itself, so a numeric key and a key holding
		 * a '|' both simply round-trip. */
		VmSessSerializeValue(pVm,pSess,pOut);
		return 1;
	}
	pMap = (ph7_hashmap *)pSess->x.pOther;
	/* php's PS_ENCODE_LOOP: the KEYS come from a copy of the array the walk
	 * started on -- a value's __serialize() or __sleep() that replaces or writes
	 * $_SESSION separates from it, and a numeric key in it is still warned about --
	 * while each VALUE is looked up by its key in the live $_SESSION, so a
	 * variable that code unset (or a whole array it replaced) is not written. */
	pMap->iRef++;
	pNode = PH7_HashmapFirst(pMap);
	/* one back-reference numbering across every variable, as php's var_hash */
	PH7_VmSerShareBegin(pVm);
	for( n = 0 ; n < pMap->nEntry && pNode ; n++, pNode = pNode->pPrev ){
		ph7_value *pVal;
		const char *zKey;
		sxu32 nKey,nValIdx;
		int bRef;
		char zMsg[256];
		if( pNode->iType == HASHMAP_INT_NODE ){
			/* Both formats key by NAME; an integer key has no spelling in either. */
			SyBufferFormat(zMsg,sizeof(zMsg),"%s: Skipping numeric key %qd",zWho,pNode->xKey.iKey);
			/* raised by the shutdown write, it has no frame: `in Unknown on line 0` */
			pVm->bNoFrameLoc = pVm->bSessAtExit;
			PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
			pVm->bNoFrameLoc = 0;
			continue;
		}
		zKey = (const char *)SyBlobData(&pNode->xKey.sKey);
		nKey = SyBlobLength(&pNode->xKey.sKey);
		{
			/* php_get_session_var(): the live variable, or none */
			ph7_value *pLive = VmSessArray(pVm);
			ph7_hashmap_node *pLiveNode = 0;
			if( pLive == 0 || (pLive->iFlags & MEMOBJ_HASHMAP) == 0 ){
				continue;
			}
			/* by the RAW name, as zend_hash_find() looks: a numeric-looking one a
			 * decode put there is a string key no integer lookup reaches */
			if( HashmapLookupBlobKey((ph7_hashmap *)pLive->x.pOther,(const void *)zKey,nKey,&pLiveNode) != SXRET_OK ){
				pLiveNode = 0;
			}
			if( pLiveNode == 0 ){
				continue;
			}
			pVal = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pLiveNode->nValIdx);
			if( pVal == 0 ){
				continue;
			}
			bRef = PH7_HashmapNodeIsRef(pLiveNode);
			nValIdx = pLiveNode->nValIdx;
		}
		if( iSer == VM_SESS_SER_BINARY ){
			if( nKey > VM_SESS_BIN_MAX ){
				continue;   /* no length byte can name it; php drops it in silence */
			}
		}else if( SyByteFind(zKey,nKey,'|',0) == SXRET_OK ){
			/* The delimiter inside a key would make the payload unreadable, so php
			 * writes NOTHING rather than a file it cannot parse back. */
			SyBufferFormat(zMsg,sizeof(zMsg),
				"%s: Failed to write session data. Data contains invalid key \"%.*s\"",
				zWho,(int)nKey,zKey);
			pVm->bNoFrameLoc = pVm->bSessAtExit;
			PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
			pVm->bNoFrameLoc = 0;
			SyBlobReset(pOut);
			PH7_VmSerShareEnd(pVm);
			PH7_HashmapUnref(pMap);
			return 0;
		}
		if( iSer == VM_SESS_SER_BINARY ){
			char c = (char)nKey;
			SyBlobAppend(pOut,&c,1);
			SyBlobAppend(pOut,zKey,nKey);
		}else{
			SyBlobAppend(pOut,zKey,nKey);
			SyBlobAppend(pOut,"|",1);
		}
		PH7_VmSerShareNext(pVm,bRef,nValIdx);
		VmSessSerializeValue(pVm,pVal,pOut);
	}
	PH7_VmSerShareEnd(pVm);
	PH7_HashmapUnref(pMap);
	return 1;
}
/*
 * php's php_session_normalize_vars(): a walk of the session variables that reports
 * the ones its store cannot NAME and touches nothing else. It is not the encoder —
 * a value the serializer would refuse is not looked at here, and neither is a key
 * carrying the delimiter — and it is why session_decode() reports a numeric key
 * before it has written anything.
 */
static void VmSessNormalizeVars(ph7_vm *pVm,const char *zWho)
{
	ph7_value *pSess = VmSessArray(pVm);
	ph7_hashmap *pMap;
	ph7_hashmap_node *pNode;
	sxu32 n;
	if( pSess == 0 || (pSess->iFlags & MEMOBJ_HASHMAP) == 0
	 || VmSessSerializer(pVm) == VM_SESS_SER_SERIALIZE ){
		return;
	}
	pMap = (ph7_hashmap *)pSess->x.pOther;
	pNode = PH7_HashmapFirst(pMap);
	for( n = 0 ; n < pMap->nEntry && pNode ; n++, pNode = pNode->pPrev ){
		char zMsg[128];
		if( pNode->iType != HASHMAP_INT_NODE ){
			continue;
		}
		SyBufferFormat(zMsg,sizeof(zMsg),"%s: Skipping numeric key %qd",zWho,pNode->xKey.iKey);
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
	}
}
/* Give pDest a fresh empty array. */
static void VmSessEmptyArray(ph7_vm *pVm,ph7_value *pDest)
{
	PH7_MemObjRelease(pDest);
	pDest->x.pOther = PH7_NewHashmap(pVm,0,0);
	if( pDest->x.pOther ){
		MemObjSetType(pDest,MEMOBJ_HASHMAP);
	}
}
/*
 * Read a payload back into pDest. The `php` and `php_binary` handlers MERGE their
 * names into whatever is already there (which is what makes session_decode() an
 * overlay), while `php_serialize` REPLACES the whole variable -- so php really
 * does leave $_SESSION an int for `session_decode('i:5;')`.
 *
 * Answers 1 when php reports the payload decoded, 0 when it does not, and -1 when
 * a __wakeup()/__unserialize() threw: the exception is the diagnostic then, and
 * the caller propagates it instead of reporting a decode failure.
 */
static int VmSessDecodeInto(ph7_context *pCtx,const char *zSrc,sxu32 nLen,ph7_value *pDest)
{
	ph7_vm *pVm = pCtx->pVm;
	int iSer = VmSessSerializer(pVm);
	sxu32 nPos = 0;
	if( iSer == VM_SESS_SER_SERIALIZE ){
		ph7_value sVal;
		int nRead = 0;
		sxi32 rc;
		PH7_MemObjInit(pVm,&sVal);
		rc = nLen > 0
			? PH7_VmUnserializeOne(pCtx,zSrc,(int)nLen,&nRead,&sVal)
			: SXERR_SYNTAX;
		if( rc == PH7_EXCEPTION ){
			PH7_MemObjRelease(&sVal);
			return -1;
		}
		if( rc == SXRET_OK && (sVal.iFlags & MEMOBJ_NULL) == 0 ){
			PH7_MemObjRelease(pDest);
			PH7_MemObjStore(&sVal,pDest);
		}else{
			/* A payload that did not decode, and php's serialized NULL, both leave
			 * the variable an empty array; only the EMPTY payload is still a
			 * success, php's `result || !vallen`. */
			VmSessEmptyArray(pVm,pDest);
		}
		PH7_MemObjRelease(&sVal);
		return rc == SXRET_OK || nLen == 0;
	}
	if( (pDest->iFlags & MEMOBJ_HASHMAP) == 0 ){
		VmSessEmptyArray(pVm,pDest);
		if( (pDest->iFlags & MEMOBJ_HASHMAP) == 0 ){
			return 0;
		}
	}
	/* one back-reference numbering across every variable, as php's var_hash:
	 * a later variable's R:n / r:n may name an earlier one */
	PH7_VmUnserShareBegin(pVm);
	while( nPos < nLen ){
		const char *zKey;
		sxu32 nKey;
		int nRead = 0;
		sxi32 rc;
		if( iSer == VM_SESS_SER_BINARY ){
			/* The length byte, with php's PS_BIN_UNDEF bit masked off. */
			nKey = (sxu32)(((const unsigned char *)zSrc)[nPos] & 0x7f);
			if( nPos + 1 + nKey > nLen ){
				PH7_VmUnserShareEnd(pVm);
				return 0;
			}
			zKey = &zSrc[nPos + 1];
			nPos += 1 + nKey;
		}else{
			sxu32 nBar = nPos;
			while( nBar < nLen && zSrc[nBar] != '|' ){ nBar++; }
			if( nBar >= nLen ){
				PH7_VmUnserShareEnd(pVm);
				return 0;   /* a trailing run with no delimiter is a failed decode */
			}
			zKey = &zSrc[nPos];
			nKey = nBar - nPos;
			nPos = nBar + 1;
		}
		rc = nPos < nLen
			? PH7_VmUnserializeEntry(pCtx,&zSrc[nPos],(int)(nLen - nPos),&nRead,pDest,zKey,nKey)
			: SXERR_SYNTAX;
		if( rc != SXRET_OK || nRead <= 0 ){
			/* nRead cannot be 0 for a value that parsed, but the loop's only
			 * guarantee of progress is this step -- and the bytes are a STORE, i.e.
			 * whatever was last written to the save path. */
			PH7_VmUnserShareEnd(pVm);
			return rc == PH7_EXCEPTION ? -1 : 0;
		}
		nPos += (sxu32)nRead;
	}
	PH7_VmUnserShareEnd(pVm);
	return 1;
}
/*
 * session_set_save_handler(): the store a program brings of its own.
 *
 * php reaches a store through six operations -- open, close, read, write,
 * destroy, gc -- plus three optional ones: create_sid, validateId and
 * updateTimestamp. The built-in `files` store implements them in C above; a
 * userland handler replaces it wholesale, which is how a session lands in a
 * database, in redis, or anywhere the process can reach.
 *
 * The handler is kept as the INSTANCE and each operation is dispatched as the
 * array callable `[$handler, 'read']`, so the engine's own dispatcher resolves it
 * like any other method call — visibility, inheritance and `parent::` included.
 */
#define VM_SESS_OP_OPEN     0
#define VM_SESS_OP_CLOSE    1
#define VM_SESS_OP_READ     2
#define VM_SESS_OP_WRITE    3
#define VM_SESS_OP_DESTROY  4
#define VM_SESS_OP_GC       5
#define VM_SESS_OP_CREATE   6
#define VM_SESS_OP_VALIDATE 7
#define VM_SESS_OP_UPDATE   8

static const char * const azSessOp[] = {
	"open","close","read","write","destroy","gc","create_sid","validateId","updateTimestamp"
};
/* TRUE when a userland handler is installed. */
static int VmSessHasUser(ph7_vm *pVm)
{
	return (pVm->sSessHandler.iFlags & MEMOBJ_OBJ) != 0;
}
/*
 * Call one store operation. Answers 0 when the handler does not offer it (php
 * treats the three optional ones as absent then), 1 when it ran, -1 on a throw.
 */
static int VmSessUserCall(ph7_vm *pVm,int iOp,int nArg,ph7_value **apArg,ph7_value *pResult)
{
	ph7_value sCallable;
	sxi32 rc;
	int iRet = 1;
	ph7_class_instance *pThis = (ph7_class_instance *)pVm->sSessHandler.x.pOther;
	ph7_value sName;
	PH7_MemObjInit(pVm,&sCallable);
	if( (pVm->sSessHandler.iFlags & MEMOBJ_OBJ) == 0 || pThis == 0
	 || PH7_ClassExtractMethod(pThis->pClass,azSessOp[iOp],
		(sxu32)SyStrlen(azSessOp[iOp])) == 0 ){
		/* The three optional operations are simply absent when the handler does
		 * not implement their interface. */
		PH7_MemObjRelease(&sCallable);
		return 0;
	}
	sCallable.x.pOther = PH7_NewHashmap(pVm,0,0);
	if( sCallable.x.pOther == 0 ){
		PH7_MemObjRelease(&sCallable);
		return 0;
	}
	MemObjSetType(&sCallable,MEMOBJ_HASHMAP);
	PH7_HashmapInsert((ph7_hashmap *)sCallable.x.pOther,0,&pVm->sSessHandler);
	VmSessStrArg(pVm,&sName,azSessOp[iOp],(sxu32)SyStrlen(azSessOp[iOp]));
	PH7_HashmapInsert((ph7_hashmap *)sCallable.x.pOther,0,&sName);
	PH7_MemObjRelease(&sName);
	rc = PH7_VmCallUserFunction(pVm,&sCallable,nArg,apArg,pResult);
	if( rc == PH7_EXCEPTION || rc == PH7_ABORT ){
		iRet = -1;
	}else if( rc != SXRET_OK ){
		iRet = 0;
	}
	PH7_MemObjRelease(&sCallable);
	return iRet;
}
/* open($path, $name) — php calls it once per start (and again on a reset),
 * before the read. Answers 0 when the handler said false, which php reports as
 * a storage module that would not initialize -- after its abort has called
 * close() all the same. */
static int VmSessUserOpen(ph7_vm *pVm)
{
	ph7_value sPath,sName,sRes;
	ph7_value *apA[2];
	int bOk;
	if( pVm->bSessOpened || !VmSessHasUser(pVm) ){
		return 1;
	}
	pVm->bSessOpened = 1;
	VmSessStrArg(pVm,&sPath,(const char *)SyBlobData(&pVm->sSessPath),
		SyBlobLength(&pVm->sSessPath));
	VmSessStrArg(pVm,&sName,(const char *)SyBlobData(&pVm->sSessName),
		SyBlobLength(&pVm->sSessName));
	PH7_MemObjInit(pVm,&sRes);
	apA[0] = &sPath;
	apA[1] = &sName;
	VmSessUserCall(pVm,VM_SESS_OP_OPEN,2,apA,&sRes);
	bOk = !((sRes.iFlags & MEMOBJ_BOOL) && sRes.x.iVal == 0);
	PH7_MemObjRelease(&sRes);
	PH7_MemObjRelease(&sName);
	PH7_MemObjRelease(&sPath);
	return bOk;
}
/* php's warning for a store that would not open (bRead 0) or read (1). */
static void VmSessStoreFailed(ph7_vm *pVm,const char *zFunc,int bRead)
{
	char zMsg[512];
	SyBufferFormat(zMsg,sizeof(zMsg),"%s(): Failed to %s: user (path: %.*s)",zFunc,
		bRead ? "read session data" : "initialize storage module",
		(int)SyBlobLength(&pVm->sSessPath),(const char *)SyBlobData(&pVm->sSessPath));
	PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
}
/* Release the store: a userland handler's close(), once per open(). */
static void VmSessCloseStore(ph7_vm *pVm)
{
	ph7_value sRes;
	if( !VmSessHasUser(pVm) || !pVm->bSessOpened ){
		return;
	}
	pVm->bSessOpened = 0;
	PH7_MemObjInit(pVm,&sRes);
	VmSessUserCall(pVm,VM_SESS_OP_CLOSE,0,0,&sRes);
	PH7_MemObjRelease(&sRes);
}
/* One id-shaped call: read($id) / destroy($id). */
static int VmSessUserId(ph7_vm *pVm,int iOp,ph7_value *pResult)
{
	ph7_value sId;
	ph7_value *apA[1];
	int iRet;
	VmSessStrArg(pVm,&sId,(const char *)SyBlobData(&pVm->sSessId),
		SyBlobLength(&pVm->sSessId));
	apA[0] = &sId;
	iRet = VmSessUserCall(pVm,iOp,1,apA,pResult);
	PH7_MemObjRelease(&sId);
	return iRet;
}
/*
 * php's answer to a store it cannot read: the whole session goes — file, id and
 * variables — rather than the script running on half of one. A corrupt payload and
 * an attacker-supplied one look the same from here, which is why it is not a
 * partial load. zFunc names the caller php blames.
 */
static void VmSessDestroyBadStore(ph7_vm *pVm,SyBlob *pFile,const char *zFunc)
{
	ph7_value *pSess = VmSessArray(pVm);
	char zMsg[128];
	VmSessUnlinkIfExists(pVm,pFile);
	pVm->iSessStatus = VM_SESSION_NONE;
	SyBlobReset(&pVm->sSessId);
	if( pSess ){
		VmSessEmptyArray(pVm,pSess);
	}
	if( zFunc == 0 ){
		/* php_session_cancel_decode() from the zend_catch of a fatal error's
		 * bailout: no function is running any more, so php names none and no
		 * place -- `Unknown: ... in Unknown on line 0` */
		pVm->bNoFrameLoc = 1;
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,
			"Unknown: Failed to decode session object. Session has been destroyed");
		pVm->bNoFrameLoc = 0;
		return;
	}
	SyBufferFormat(zMsg,sizeof(zMsg),
		"%s(): Failed to decode session object. Session has been destroyed",zFunc);
	PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
}
/*
 * Call a builtin with its diagnostics DROPPED. The store layer reports its own
 * failures in php's words ("open(%s, O_RDWR) failed: ..."), and php's files
 * handler makes plain system calls that raise nothing, so the wrapper's "Failed
 * to open stream" underneath must not be observable at all -- not even to a user
 * error handler, which php's `@` would still have called.
 */
static sxi32 VmSessCallQuiet(ph7_vm *pVm,const char *zFunc,int nArg,ph7_value **apArg,
	ph7_value *pResult)
{
	sxi32 rc;
	pVm->nSpeculative++;
	rc = VmSessCall(pVm,zFunc,nArg,apArg,pResult);
	pVm->nSpeculative--;
	return rc;
}
/* TRUE when calling zFunc(zPath) answers true. */
static int VmSessPathIs(ph7_vm *pVm,const char *zFunc,SyBlob *pPath)
{
	ph7_value sPath,sRes;
	ph7_value *apA[1];
	int bOk;
	VmSessStrArg(pVm,&sPath,(const char *)SyBlobData(pPath),SyBlobLength(pPath));
	PH7_MemObjInit(pVm,&sRes);
	apA[0] = &sPath;
	VmSessCallQuiet(pVm,zFunc,1,apA,&sRes);
	PH7_MemObjToBool(&sRes);
	bOk = sRes.x.iVal != 0;
	PH7_MemObjRelease(&sRes);
	PH7_MemObjRelease(&sPath);
	return bOk;
}
/*
 * php OPENS the store at session_start(), O_CREAT|O_RDWR 0600 -- so the file
 * exists, empty, from the moment the session starts rather than from the first
 * write, and a save path it cannot open is a REFUSED start. PHL created nothing
 * and read a missing file as an empty session, so a mistyped session.save_path
 * silently handed every request a blank session and threw its writes away.
 *
 * Answers 1 when the store is usable; 0 when php would have refused, having
 * raised both of its diagnostics under zFunc.
 */
static void VmSessPutFileQuiet(ph7_vm *pVm,SyBlob *pFile,const char *zData,sxu32 nData,
	int bQuiet);
static int VmSessOpenStore(ph7_vm *pVm,SyBlob *pFile,const char *zFunc)
{
	char zMsg[512];
	int iErr,iMode = 0600;
	const char *zWhy;
	if( SyBlobLength(&pVm->sSessPath) > 0 ){
		sxu32 nDepth,nBase;
		if( VmSessPathSpec(pVm,&nDepth,&iMode,&nBase) < 0 ){
			/* php's open refuses the mode, in a warning that names no function */
			PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,"The second parameter in session.save_path is invalid");
			SyBufferFormat(zMsg,sizeof(zMsg),
				"%s(): Failed to initialize storage module: files (path: %.*s)",zFunc,
				(int)SyBlobLength(&pVm->sSessPath),(const char *)SyBlobData(&pVm->sSessPath));
			PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
			return 0;
		}
	}
	if( SyBlobLength(pFile) == 0 ){
		/* an id no longer than the save path's depth names no file */
		SyBufferFormat(zMsg,sizeof(zMsg),
			"%s(): Failed to create session data file path. Too short session ID, invalid"
			" save_path or path length exceeds %d characters",zFunc,(int)(PHL_DIR_RECORD - 1));
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
		SyBufferFormat(zMsg,sizeof(zMsg),
			"%s(): Failed to read session data: files (path: %.*s)",zFunc,
			(int)SyBlobLength(&pVm->sSessPath),(const char *)SyBlobData(&pVm->sSessPath));
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
		return 0;
	}
	if( VmSessPathIs(pVm,"file_exists",pFile) ){
		return 1;
	}
	VmSessPutFileQuiet(pVm,pFile,"",0,1);
	if( VmSessPathIs(pVm,"file_exists",pFile) ){
		/* php's store is readable by its own user and nobody else -- or as
		 * the save path's MODE says. */
		ph7_value sPath,sMode;
		ph7_value *apA[2];
		VmSessStrArg(pVm,&sPath,(const char *)SyBlobData(pFile),SyBlobLength(pFile));
		PH7_MemObjInit(pVm,&sMode);
		PH7_MemObjInitFromInt(pVm,&sMode,iMode);
		apA[0] = &sPath;
		apA[1] = &sMode;
		VmSessCallQuiet(pVm,"chmod",2,apA,0);
		PH7_MemObjRelease(&sMode);
		PH7_MemObjRelease(&sPath);
		return 1;
	}
	{
		SyBlob sDir;
		SyBlobInit(&sDir,&pVm->sAllocator);
		VmSessDir(pVm,&sDir);
		iErr = VmSessPathIs(pVm,"is_dir",&sDir)
			? 13  /* EACCES: the directory is there and will not take the file */
			: 2;  /* ENOENT */
		SyBlobRelease(&sDir);
	}
	zWhy = VfsStrerror(iErr);
	SyBufferFormat(zMsg,sizeof(zMsg),"%s(): open(%.*s, O_RDWR) failed: %s (%d)",
		zFunc,(int)SyBlobLength(pFile),(const char *)SyBlobData(pFile),zWhy,iErr);
	PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
	SyBufferFormat(zMsg,sizeof(zMsg),
		"%s(): Failed to read session data: files (path: %.*s)",zFunc,
		(int)SyBlobLength(&pVm->sSessPath),(const char *)SyBlobData(&pVm->sSessPath));
	PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
	return 0;
}
/*
 * php's garbage collection, the FILES half: every store in the save path whose last
 * change is older than the given lifetime goes, and the count is the answer. Only the
 * `sess_` prefix is touched -- the save path is an ordinary directory and may hold
 * anything else.
 *
 * Split from the dispatcher below because SessionHandler::gc() -- php's built-in
 * files store, exposed as a class precisely so a program can put itself in front of
 * it -- must reach THIS and not the dispatcher. It used to call the dispatcher, which
 * saw the user handler installed and called that handler's gc()... whose parent::gc()
 * is SessionHandler::gc(). `session_set_save_handler(new SessionHandler())` plus any
 * collection at all was an unbounded recursion, and the collection did not have to be
 * asked for: php's DEFAULT gc_probability runs it from one session_start() in a
 * hundred, so the documented decorator idiom had a 1%-per-request fatal in it. Every
 * other SessionHandler method already called the file-level primitive directly.
 */
static sxi64 VmSessGcFiles(ph7_vm *pVm,sxi64 iMaxLife)
{
	ph7_value sDir,sList;
	ph7_value *apA[1];
	ph7_hashmap *pMap;
	ph7_hashmap_node *pNode;
	sxi64 iCut = (sxi64)time(0) - iMaxLife;
	sxi64 nGone = 0;
	sxu32 n;
	if( SyBlobLength(&pVm->sSessPath) > 0 ){
		sxu32 nDepth,nBase;
		int iMode;
		VmSessPathSpec(pVm,&nDepth,&iMode,&nBase);
		if( nDepth > 0 ){
			/* php leaves a store spread over subdirectories to an outside
			 * sweeper, and answers the collection as failed */
			return -1;
		}
	}
	{
		SyBlob sPath;
		SyBlobInit(&sPath,&pVm->sAllocator);
		VmSessDir(pVm,&sPath);
		VmSessStrArg(pVm,&sDir,(const char *)SyBlobData(&sPath),SyBlobLength(&sPath));
		SyBlobRelease(&sPath);
	}
	PH7_MemObjInit(pVm,&sList);
	apA[0] = &sDir;
	VmSessCallQuiet(pVm,"scandir",1,apA,&sList);
	PH7_MemObjRelease(&sDir);
	if( (sList.iFlags & MEMOBJ_HASHMAP) == 0 ){
		PH7_MemObjRelease(&sList);
		return 0;
	}
	pMap = (ph7_hashmap *)sList.x.pOther;
	pNode = PH7_HashmapFirst(pMap);
	for( n = 0 ; n < pMap->nEntry && pNode ; n++, pNode = pNode->pPrev ){
		ph7_value *pName = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pNode->nValIdx);
		SyBlob sPath;
		ph7_value sArg,sTime;
		ph7_value *apB[1];
		const char *zName;
		sxu32 nName;
		if( pName == 0 || (pName->iFlags & MEMOBJ_STRING) == 0 ){
			continue;
		}
		zName = (const char *)SyBlobData(&pName->sBlob);
		nName = SyBlobLength(&pName->sBlob);
		if( nName <= sizeof("sess_")-1 || SyMemcmp(zName,"sess_",sizeof("sess_")-1) != 0 ){
			continue;
		}
		SyBlobInit(&sPath,&pVm->sAllocator);
		SyBlobAppend(&sPath,SyBlobData(&pVm->sSessPath),SyBlobLength(&pVm->sSessPath));
		SyBlobAppend(&sPath,"/",1);
		SyBlobAppend(&sPath,zName,nName);
		VmSessStrArg(pVm,&sArg,(const char *)SyBlobData(&sPath),SyBlobLength(&sPath));
		PH7_MemObjInit(pVm,&sTime);
		apB[0] = &sArg;
		VmSessCallQuiet(pVm,"filemtime",1,apB,&sTime);
		if( (sTime.iFlags & MEMOBJ_INT) && sTime.x.iVal < iCut ){
			VmSessCallQuiet(pVm,"unlink",1,apB,0);
			nGone++;
		}
		PH7_MemObjRelease(&sTime);
		PH7_MemObjRelease(&sArg);
		SyBlobRelease(&sPath);
	}
	PH7_MemObjRelease(&sList);
	return nGone;
}
/*
 * Run the collector the SESSION is configured with: the user handler's gc() when one
 * is installed, the files sweep otherwise. session_gc() and the probabilistic sweep
 * come through here.
 */
static sxi64 VmSessGc(ph7_vm *pVm)
{
	sxi64 iMaxLife = PH7_VmIniGetInt(pVm,"session.gc_maxlifetime",1440);
	if( VmSessHasUser(pVm) ){
		ph7_value sLife,sRes;
		ph7_value *apA[1];
		sxi64 nGone = 0;
		PH7_MemObjInit(pVm,&sLife);
		PH7_MemObjInitFromInt(pVm,&sLife,iMaxLife);
		PH7_MemObjInit(pVm,&sRes);
		apA[0] = &sLife;
		if( VmSessUserCall(pVm,VM_SESS_OP_GC,1,apA,&sRes) > 0 ){
			PH7_MemObjToInteger(&sRes);
			nGone = sRes.x.iVal;
		}
		PH7_MemObjRelease(&sRes);
		PH7_MemObjRelease(&sLife);
		return nGone;
	}
	return VmSessGcFiles(pVm,iMaxLife);
}
/*
 * php runs the collector on a session_start() with probability
 * gc_probability/gc_divisor: one request in a hundred pays for everybody by
 * default, and gc_probability of 0 turns it off.
 */
static void VmSessMaybeGc(ph7_vm *pVm)
{
	sxi64 iProb = PH7_VmIniGetInt(pVm,"session.gc_probability",1);
	sxi64 iDiv = PH7_VmIniGetInt(pVm,"session.gc_divisor",100);
	sxu32 nRand = 0;
	if( iProb <= 0 || iDiv <= 0 ){
		return;
	}
	SyRandomness(&pVm->sPrng,&nRand,sizeof(nRand));
	if( (sxi64)((double)iDiv * ((double)nRand / 4294967296.0)) < iProb ){
		VmSessGc(pVm);
	}
}
/*
 * Load the stored copy into $_SESSION, which php always starts EMPTY here — only
 * session_decode() overlays what is already there. Answers 1 when the session is
 * loaded, 0 when the store was destroyed instead, and -1 for a pending exception.
 */
/*
 * php_session_track_init(): $_SESSION becomes a fresh empty array and joins the
 * symbol table last. php does it after the store is opened and before it is
 * read, so a start that fails reading still leaves $_SESSION defined (empty).
 */
static void VmSessTrackInit(ph7_vm *pVm)
{
	ph7_value *pSess = VmSessArray(pVm);
	pVm->bSessVars = 1;
	if( pSess ){
		VmSessEmptyArray(pVm,pSess);
	}
	PH7_VmSuperNamed(pVm,"_SESSION",sizeof("_SESSION")-1);
}
static int VmSessLoad(ph7_context *pCtx,SyBlob *pFile,const char *zFunc)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_value *pSess = VmSessArray(pVm);
	ph7_value sRes;
	int iDec = 1;
	PH7_MemObjInit(pVm,&sRes);
	if( pSess ){
		int bRead;
		VmSessTrackInit(pVm);
		if( VmSessHasUser(pVm) ){
			VmSessUserOpen(pVm);
			bRead = VmSessUserId(pVm,VM_SESS_OP_READ,&sRes) > 0;
			if( bRead && (sRes.iFlags & MEMOBJ_BOOL) && sRes.x.iVal == 0 ){
				/* read() said false: php fails the whole start (after its
				 * track init, so $_SESSION stays, empty). */
				PH7_MemObjRelease(&sRes);
				return 2;
			}
			bRead = bRead && (sRes.iFlags & MEMOBJ_STRING) && SyBlobLength(&sRes.sBlob) > 0;
		}else{
			bRead = VmSessReadFile(pVm,pFile,&sRes);
		}
		/* What the store handed back is what session.lazy_write compares the
		 * eventual write against. */
		SyBlobReset(&pVm->sSessData);
		if( bRead ){
			SyBlobAppend(&pVm->sSessData,SyBlobData(&sRes.sBlob),SyBlobLength(&sRes.sBlob));
		}
		if( bRead ){
			iDec = VmSessDecodeInto(pCtx,(const char *)SyBlobData(&sRes.sBlob),
				SyBlobLength(&sRes.sBlob),pSess);
		}
	}
	PH7_MemObjRelease(&sRes);
	if( iDec == 0 ){
		VmSessDestroyBadStore(pVm,pFile,zFunc);
	}else if( iDec < 0 && pVm->bFatalBailout ){
		/* a fatal error inside the decode (an autoloader's, say) is not a
		 * throw the program sees: php catches its bailout, destroys the
		 * session it was decoding and only then lets the bailout go on, so the
		 * shutdown functions find $_SESSION empty */
		VmSessDestroyBadStore(pVm,pFile,0);
	}
	return iDec;
}
/* int session_status() */
static int vm_builtin_session_status(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	/* A store or serializer name with nothing behind it leaves php's session
	 * module DISABLED — reported from the start, before anything tries to open one. */
	ph7_result_int(pCtx,VmSessDisabled(pVm) ? 0 : pVm->iSessStatus);
	return PH7_OK;
}
/*
 * The three "cannot change while active / after headers" guards php puts on the
 * id, the name and the save path. Answers TRUE (warning already raised) when the
 * write must be refused.
 */
/* php's php_session_session_already_started_error(): the sentence, then WHERE the
 * session was started while that is still recorded -- kept through a write_close
 * or an abort, gone after a destroy. */
static void VmSessStartedError(ph7_vm *pVm,sxi32 iErr,const char *zMsg)
{
	SyBlob sMsg;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	SyBlobAppend(&sMsg,zMsg,(sxu32)SyStrlen(zMsg));
	PH7_VmAppendWhere(pVm,&sMsg,1);
	SyBlobNullAppend(&sMsg);
	PH7_VmThrowError(pVm,0,iErr,(const char *)SyBlobData(&sMsg));
	SyBlobRelease(&sMsg);
}
static int VmSessLocked(ph7_context *pCtx,const char *zFunc,const char *zWhat,int bHeaders)
{
	ph7_vm *pVm = pCtx->pVm;
	char zMsg[192];
	int bActive = (pVm->iSessStatus == VM_SESSION_ACTIVE);
	if( bActive || (bHeaders && pVm->bHeadersSent) ){
		/* php names WHERE, every time: the session_start() that opened the
		 * session, or the output that began the response. */
		SyBlob sMsg;
		SyBufferFormat(zMsg,sizeof(zMsg),
			bActive ? "%s(): %s cannot be changed when a session is active"
			        : "%s(): %s cannot be changed after headers have already been sent",
			zFunc,zWhat);
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobAppend(&sMsg,zMsg,(sxu32)SyStrlen(zMsg));
		PH7_VmAppendWhere(pVm,&sMsg,bActive);
		SyBlobNullAppend(&sMsg);
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,(const char *)SyBlobData(&sMsg));
		SyBlobRelease(&sMsg);
		return 1;
	}
	return 0;
}
/*
 * session_id() / session_name() / session_save_path(): read the current value,
 * or set it and answer the previous one. One body, three directives.
 */
static int VmSessAccessor(ph7_context *pCtx,int nArg,ph7_value **apArg,
	SyBlob *pSlot,const char *zFunc,const char *zWhat,int bRtrimSlash)
{
	ph7_vm *pVm = pCtx->pVm;
	SyBlob sOld;
	SyBlobInit(&sOld,&pVm->sAllocator);
	SyBlobAppend(&sOld,SyBlobData(pSlot),SyBlobLength(pSlot));
	if( nArg < 1 || ph7_value_is_null(apArg[0]) ){
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOld),(int)SyBlobLength(&sOld));
		SyBlobRelease(&sOld);
		return PH7_OK;
	}
	/* After output php refuses all three, but the id only when a cookie
	 * would carry it. */
	if( VmSessLocked(pCtx,zFunc,zWhat,pSlot != &pVm->sSessId
	 || PH7_VmIniGetBool(pVm,"session.use_cookies",1)) ){
		SyBlobRelease(&sOld);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	{
		int nNew = 0;
		const char *zNew = ph7_value_to_string(apArg[0],&nNew);
		sxu32 nLen = (sxu32)nNew;
		if( bRtrimSlash ){
			while( nLen > 0 && zNew[nLen-1] == '/' ){ nLen--; }
		}
		if( pSlot == &pVm->sSessName ){
			/* php alters the session.name DIRECTIVE, so its validator speaks
			 * (and keeps the old name) for one the cookie cannot carry */
			PH7_VmIniSet(pVm,"session.name",sizeof("session.name")-1,zNew,nLen,"session_name()");
		}else{
			SyBlobReset(pSlot);
			SyBlobAppend(pSlot,zNew,nLen);
		}
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOld),(int)SyBlobLength(&sOld));
	SyBlobRelease(&sOld);
	return PH7_OK;
}
static int vm_builtin_session_id(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return VmSessAccessor(pCtx,nArg,apArg,&pCtx->pVm->sSessId,
		"session_id","Session ID",0);
}
static int vm_builtin_session_name(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return VmSessAccessor(pCtx,nArg,apArg,&pCtx->pVm->sSessName,
		"session_name","Session name",0);
}
static int vm_builtin_session_save_path(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return VmSessAccessor(pCtx,nArg,apArg,&pCtx->pVm->sSessPath,
		"session_save_path","Session save path",1);
}
/*
 * session_start()'s $options array -- declared in aBuiltinSig[] and read by
 * NOTHING, so `session_start(['name' => 'MYSID', 'cookie_lifetime' => 3600])`,
 * php's documented way to configure a session at the one point it can still be
 * configured, was accepted and dropped in silence.
 *
 * Each key is a session.<key> directive applied for this request; the one that is
 * not is `read_and_close`, which asks for the session to be closed again the
 * moment it has been read. A key the directive table refuses is reported and the
 * session still starts; a key that is not a STRING, or a value that is not a
 * scalar, is a hard error before anything is opened.
 */
static void VmSessWrite(ph7_vm *pVm,const char *zWho);
static void VmSessSendCacheHeaders(ph7_vm *pVm);
struct VmSessStartOpts {
	ph7_vm *pVm;
	int bReadClose;
	int iFail;          /* 1 = non-string key, 2 = non-scalar value, 3 = a read_and_close
	                     * string that is no integer (zBadType holds it) */
	char zBadKey[64];
	char zBadType[256];
};
static int VmSessStartOptWalker(ph7_value *pKey,ph7_value *pVal,void *pUserData)
{
	struct VmSessStartOpts *pOpt = (struct VmSessStartOpts *)pUserData;
	char zName[128];
	const char *zKey;
	int nKey = 0, nVal = 0;
	const char *zVal;
	if( !ph7_value_is_string(pKey) ){
		pOpt->iFail = 1;
		return SXERR_ABORT;
	}
	zKey = ph7_value_to_string(pKey,&nKey);
	if( nKey > (int)sizeof(pOpt->zBadKey)-1 ){
		nKey = (int)sizeof(pOpt->zBadKey)-1;
	}
	SyMemcpy(zKey,pOpt->zBadKey,(sxu32)nKey);
	pOpt->zBadKey[nKey] = 0;
	if( ph7_value_is_float(pVal)   /* (ph7_value_is_int() also takes an integral float) */
	 || (!ph7_value_is_string(pVal) && !ph7_value_is_int(pVal) && !ph7_value_is_bool(pVal)) ){
		/* php's zend_zval_value_name(): an object by its class */
		char zGiven[64];
		const char *zType = VmValueGivenName(pVal,zGiven,(sxu32)sizeof(zGiven));
		sxu32 nType = (sxu32)SyStrlen(zType);
		if( nType > sizeof(pOpt->zBadType)-1 ){
			nType = sizeof(pOpt->zBadType)-1;
		}
		SyMemcpy(zType,pOpt->zBadType,nType);
		pOpt->zBadType[nType] = 0;
		pOpt->iFail = 2;
		return SXERR_ABORT;
	}
	if( nKey == (int)sizeof("read_and_close")-1
	 && SyMemcmp(pOpt->zBadKey,"read_and_close",(sxu32)nKey) == 0 ){
		/* php reads it as an INTEGER and closes for one above zero: an int or a
		 * bool converts, a string must be an integer numeric string (spaces
		 * around allowed) or it is a TypeError quoting it */
		sxi64 iVal = 0;
		if( ph7_value_is_string(pVal) ){
			int nStr = 0;
			const char *zStr = ph7_value_to_string(pVal,&nStr);
			int i = 0,j,nDig = 0,bNeg = 0;
			sxu64 uVal = 0;
			int bOk = 1;
			while( i < nStr && (zStr[i] == ' ' || zStr[i] == '\t' || zStr[i] == '\n'
			 || zStr[i] == '\r' || zStr[i] == '\v' || zStr[i] == '\f') ){
				i++;
			}
			if( i < nStr && (zStr[i] == '-' || zStr[i] == '+') ){
				bNeg = zStr[i] == '-';
				i++;
			}
			for( j = i ; j < nStr && zStr[j] >= '0' && zStr[j] <= '9' ; j++ ){
				nDig++;
				if( uVal > (sxu64)0x7fffffffffffffffULL / 10 ){
					bOk = 0;   /* past PHP_INT_MAX: a float string */
				}
				uVal = uVal * 10 + (sxu64)(zStr[j] - '0');
			}
			while( j < nStr && (zStr[j] == ' ' || zStr[j] == '\t' || zStr[j] == '\n'
			 || zStr[j] == '\r' || zStr[j] == '\v' || zStr[j] == '\f') ){
				j++;
			}
			if( nDig == 0 || j != nStr || !bOk || uVal > (sxu64)0x7fffffffffffffffULL + (bNeg ? 1 : 0) ){
				sxu32 nCopy = (sxu32)nStr;
				if( nCopy > sizeof(pOpt->zBadType)-1 ){
					nCopy = sizeof(pOpt->zBadType)-1;
				}
				SyMemcpy(zStr,pOpt->zBadType,nCopy);
				pOpt->zBadType[nCopy] = 0;
				pOpt->iFail = 3;
				return SXERR_ABORT;
			}
			iVal = bNeg ? -(sxi64)uVal : (sxi64)uVal;
		}else{
			iVal = ph7_value_to_int64(pVal);
		}
		pOpt->bReadClose = iVal > 0;
		return PH7_OK;
	}
	/* php stringifies the value the way ini_set() does, a bool becoming "1"/"". */
	if( ph7_value_is_bool(pVal) ){
		zVal = ph7_value_to_bool(pVal) ? "1" : "";
		nVal = (int)SyStrlen(zVal);
	}else{
		zVal = ph7_value_to_string(pVal,&nVal);
	}
	SyBufferFormat(zName,sizeof(zName),"session.%s",pOpt->zBadKey);
	if( PH7_VmIniSessionLocked(pOpt->pVm,zName,(sxu32)SyStrlen(zName),"session_start")
	 || !PH7_VmIniSet(pOpt->pVm,zName,(sxu32)SyStrlen(zName),zVal,(sxu32)nVal,
		"session_start()") ){
		char zMsg[160];
		SyBufferFormat(zMsg,sizeof(zMsg),
			"session_start(): Setting option \"%s\" failed",pOpt->zBadKey);
		PH7_VmThrowError(pOpt->pVm,0,PH7_CTX_WARNING,zMsg);
	}
	return PH7_OK;
}
/*
 * Whether this start owes the client a cookie: php's `use_cookies && send_cookie`,
 * send_cookie being cleared when the id IS the one the client's cookie sent.
 */
static int VmSessCookieOwed(ph7_vm *pVm)
{
	ph7_value *pCookie;
	int bOwed = 1;
	if( !PH7_VmIniGetBool(pVm,"session.use_cookies",1) ){
		return 0;   /* php_session_reset_id sends nothing without use_cookies */
	}
	pCookie = PH7_VmExtractSuper(pVm,"_COOKIE",sizeof("_COOKIE")-1);
	if( pCookie && (pCookie->iFlags & MEMOBJ_HASHMAP) ){
		ph7_value *pVal = ph7_array_fetch(pCookie,(const char *)SyBlobData(&pVm->sSessName),
			(int)SyBlobLength(&pVm->sSessName));
		if( pVal && (pVal->iFlags & MEMOBJ_STRING)
		 && SyBlobLength(&pVal->sBlob) == SyBlobLength(&pVm->sSessId)
		 && SyMemcmp(SyBlobData(&pVal->sBlob),SyBlobData(&pVm->sSessId),SyBlobLength(&pVal->sBlob)) == 0 ){
			bOwed = 0;
		}
	}
	return bOwed;
}
/*
 * The Set-Cookie that carries the id, built out of the seven session.cookie_*
 * directives rather than the name and the id alone -- which is what this used to
 * send, so every session cookie went out with no path, no expiry and no
 * HttpOnly/SameSite whatever the configuration said, and a program that had set
 * `session.cookie_secure` was still handing its id to a plaintext request.
 *
 * php sends it on every start and again whenever the id changes; it is a plain
 * response header, so the CLI has nowhere to put it and simply does not.
 */
static void VmSessSendCookie(ph7_vm *pVm)
{
	SyBlob sPath,sDomain,sSame;
	sxi64 iLife;
	if( !PH7_VmIniGetBool(pVm,"session.use_cookies",1) ){
		return;
	}
	/* Replace, never accumulate: the reply carries ONE id. */
	PH7_VmRemoveCookieByName(pVm,(const char *)SyBlobData(&pVm->sSessName),
		SyBlobLength(&pVm->sSessName));
	SyBlobInit(&sPath,&pVm->sAllocator);
	SyBlobInit(&sDomain,&pVm->sAllocator);
	SyBlobInit(&sSame,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"session.cookie_path",&sPath);
	PH7_VmIniGetStr(pVm,"session.cookie_domain",&sDomain);
	PH7_VmIniGetStr(pVm,"session.cookie_samesite",&sSame);
	iLife = PH7_VmIniGetInt(pVm,"session.cookie_lifetime",0);
	PH7_VmEmitCookie(pVm,
		(const char *)SyBlobData(&pVm->sSessName),SyBlobLength(&pVm->sSessName),
		(const char *)SyBlobData(&pVm->sSessId),SyBlobLength(&pVm->sSessId),1,
		/* A lifetime is a DURATION here and an absolute time on the wire; 0 is
		 * php's "until the browser closes", which sends no expiry at all. */
		iLife > 0 ? (sxi64)time(0) + iLife : 0,
		(const char *)SyBlobData(&sPath),SyBlobLength(&sPath),
		(const char *)SyBlobData(&sDomain),SyBlobLength(&sDomain),
		PH7_VmIniGetBool(pVm,"session.cookie_secure",0),
		PH7_VmIniGetBool(pVm,"session.cookie_httponly",0),
		(const char *)SyBlobData(&sSame),SyBlobLength(&sSame),
		PH7_VmIniGetBool(pVm,"session.cookie_partitioned",0));
	SyBlobRelease(&sPath);
	SyBlobRelease(&sDomain);
	SyBlobRelease(&sSame);
}
/* bool session_start(array $options = []) */
static int vm_builtin_session_start(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	struct VmSessStartOpts sOpt;
	SyBlob sFile;
	int iLoad,bUserId = 0;
	SyZero(&sOpt,sizeof(sOpt));
	sOpt.pVm = pVm;
	if( pVm->iSessStatus == VM_SESSION_ACTIVE ){
		/* php names the session_start() that opened it. */
		SyBlob sMsg;
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobAppend(&sMsg,"session_start(): Ignoring session_start() because a session is already active",
			sizeof("session_start(): Ignoring session_start() because a session is already active")-1);
		PH7_VmAppendWhere(pVm,&sMsg,1);
		SyBlobNullAppend(&sMsg);
		PH7_VmThrowError(pVm,0,PH7_CTX_NOTICE,(const char *)SyBlobData(&sMsg));
		SyBlobRelease(&sMsg);
		ph7_result_bool(pCtx,1);
		return PH7_OK;
	}
	if( pVm->bHeadersSent && PH7_VmIniGetBool(pVm,"session.use_cookies",1) ){
		/* Only a session that would send its cookie is refused up front; one
		 * that would not can still fail below, on its cache limiter. */
		SyBlob sMsg;
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobAppend(&sMsg,"session_start(): Session cannot be started after headers have already been sent",
			sizeof("session_start(): Session cannot be started after headers have already been sent")-1);
		PH7_VmAppendWhere(pVm,&sMsg,0);
		SyBlobNullAppend(&sMsg);
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,(const char *)SyBlobData(&sMsg));
		SyBlobRelease(&sMsg);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php applies $options only once the start is not refused outright. */
	if( nArg > 0 && ph7_value_is_array(apArg[0]) ){
		ph7_array_walk(apArg[0],VmSessStartOptWalker,&sOpt);
		if( sOpt.iFail == 1 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"session_start(): Argument #1 ($options) must be of type array with"
				" keys as string");
		}
		if( sOpt.iFail == 2 ){
			return PH7_VmThrowException(pCtx,"TypeError",
				"session_start(): Option \"%s\" must be of type string|int|bool, %s given",
				sOpt.zBadKey,sOpt.zBadType);
		}
		if( sOpt.iFail == 3 ){
			return PH7_VmThrowException(pCtx,"TypeError",
				"session_start(): Option \"%s\" value must be of type compatible with int, \"%s\" given",
				sOpt.zBadKey,sOpt.zBadType);
		}
	}
	if( !VmSessModuleKnown(pVm) ){
		/* ...and the store php looks up first, the same way. */
		SyBlob sVal;
		char zMsg[192];
		SyBlobInit(&sVal,&pVm->sAllocator);
		PH7_VmIniGetStr(pVm,"session.save_handler",&sVal);
		SyBufferFormat(zMsg,sizeof(zMsg),
			"session_start(): Cannot find session save handler \"%.*s\" - session startup failed",
			(int)SyBlobLength(&sVal),(const char *)SyBlobData(&sVal));
		SyBlobRelease(&sVal);
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( VmSessSerializerOrErr(pVm) < 0 ){
		/* Only php.ini / -d can arm a handler that does not exist; php reports it
		 * here and starts nothing at all. */
		SyBlob sVal;
		char zMsg[192];
		SyBlobInit(&sVal,&pVm->sAllocator);
		PH7_VmIniGetStr(pVm,"session.serialize_handler",&sVal);
		SyBufferFormat(zMsg,sizeof(zMsg),
			"session_start(): Cannot find session serialization handler \"%.*s\""
			" - session startup failed",
			(int)SyBlobLength(&sVal),(const char *)SyBlobData(&sVal));
		SyBlobRelease(&sVal);
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( SyBlobLength(&pVm->sSessId) > 0
	 && VmSessIdDangerous((const char *)SyBlobData(&pVm->sSessId),SyBlobLength(&pVm->sSessId)) ){
		/* A byte that would break the header this id is about to be written into:
		 * php throws the id away without a word and makes a fresh one. */
		SyBlobReset(&pVm->sSessId);
	}
	if( SyBlobLength(&pVm->sSessId) == 0 ){
		/* Adopt the id the client sent, when it is one php would accept. An id a
		 * REQUEST supplied is simply not adopted when it is not — the visitor does
		 * not get to end the request — where the one a script SET is reported below. */
		ph7_value *pCookie = PH7_VmExtractSuper(pVm,"_COOKIE",sizeof("_COOKIE")-1);
		if( pCookie && (pCookie->iFlags & MEMOBJ_HASHMAP) ){
			ph7_value sKey,sVal;
			ph7_hashmap_node *pNode = 0;
			VmSessStrArg(pVm,&sKey,(const char *)SyBlobData(&pVm->sSessName),
				SyBlobLength(&pVm->sSessName));
			PH7_MemObjInit(pVm,&sVal);
			if( PH7_HashmapLookup((ph7_hashmap *)pCookie->x.pOther,&sKey,&pNode) == SXRET_OK
			 && pNode ){
				PH7_HashmapExtractNodeValue(pNode,&sVal,FALSE);
			}
			if( (sVal.iFlags & MEMOBJ_STRING)
			 && VmSessIdValid((const char *)SyBlobData(&sVal.sBlob),SyBlobLength(&sVal.sBlob)) ){
				SyBlobReset(&pVm->sSessId);
				SyBlobAppend(&pVm->sSessId,SyBlobData(&sVal.sBlob),SyBlobLength(&sVal.sBlob));
			}
			PH7_MemObjRelease(&sVal);
			PH7_MemObjRelease(&sKey);
		}
	}
	if( SyBlobLength(&pVm->sSessId) > 0
	 && !VmSessIdValid((const char *)SyBlobData(&pVm->sSessId),SyBlobLength(&pVm->sSessId)) ){
		/* The id names a FILE under the save path, so php refuses to open anything at
		 * all for one outside its alphabet — and reports the store's own failure with
		 * it, since that is the read that never happened. */
		char zMsg[224];
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,
			"session_start(): Session ID is too long or contains illegal characters."
			" Only the A-Z, a-z, 0-9, \"-\", and \",\" characters are allowed");
		VmSessTrackInit(pVm);
		SyBufferFormat(zMsg,sizeof(zMsg),
			"session_start(): Failed to read session data: files (path: %.*s)",
			(int)SyBlobLength(&pVm->sSessPath),(const char *)SyBlobData(&pVm->sSessPath));
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
		SyBlobReset(&pVm->sSessId);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's php_session_initialize() marks the session active BEFORE it asks the
	 * store anything, so a handler's open(), read(), validateId() and
	 * create_sid() run inside an active session (session_status() says so, and
	 * SessionHandler's own methods depend on it); every failure below takes it
	 * back. The array an earlier session still held after `unset($_SESSION)`
	 * is let go first: this one's is $_SESSION again. */
	VmSessDropHeld(pVm);
	pVm->iSessStatus = VM_SESSION_ACTIVE;
	if( VmSessHasUser(pVm) && !VmSessUserOpen(pVm) ){
		/* php opens the store first of all, and stops right there: its abort
		 * closes the store while the session is still active. */
		VmSessCloseStore(pVm);
		pVm->iSessStatus = VM_SESSION_NONE;
		VmSessStoreFailed(pVm,"session_start",0);
		SyBlobReset(&pVm->sSessId);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( SyBlobLength(&pVm->sSessId) > 0
	 && PH7_VmIniGetBool(pVm,"session.use_strict_mode",0) ){
		/* session.use_strict_mode: php refuses an id no STORE has ever seen and
		 * makes a new one, so a visitor cannot choose their own session id and
		 * hand the link to somebody else (session fixation). A userland handler
		 * answers through validateId(); the files store answers by whether the
		 * store is there. */
		int bKnown;
		if( VmSessHasUser(pVm) ){
			ph7_value sRes;
			VmSessUserOpen(pVm);
			PH7_MemObjInit(pVm,&sRes);
			if( VmSessUserId(pVm,VM_SESS_OP_VALIDATE,&sRes) > 0 ){
				PH7_MemObjToBool(&sRes);
				bKnown = sRes.x.iVal != 0;
			}else{
				bKnown = 1;   /* no validateId(): php has nothing to refuse with */
			}
			PH7_MemObjRelease(&sRes);
		}else{
			SyBlob sProbe;
			SyBlobInit(&sProbe,&pVm->sAllocator);
			VmSessFile(pVm,&sProbe);
			bKnown = VmSessPathIs(pVm,"file_exists",&sProbe);
			SyBlobRelease(&sProbe);
		}
		if( !bKnown ){
			SyBlobReset(&pVm->sSessId);
		}
	}
	if( SyBlobLength(&pVm->sSessId) == 0 && VmSessHasUser(pVm) ){
		/* A handler implementing SessionIdInterface makes the id: a store that
		 * knows how to key itself is the one that should choose the key. */
		ph7_value sRes;
		int iRan;
		VmSessUserOpen(pVm);
		PH7_MemObjInit(pVm,&sRes);
		iRan = VmSessUserCall(pVm,VM_SESS_OP_CREATE,0,0,&sRes);
		if( iRan != 0 && (iRan < 0 || (sRes.iFlags & MEMOBJ_STRING) == 0) ){
			/* php takes whatever string comes back -- the empty one too. Anything
			 * else is its Error, and a throw from create_sid() stands as it is;
			 * either way the start is aborted with the throw pending, so the
			 * abort's close() never reaches the handler. */
			PH7_MemObjRelease(&sRes);
			pVm->bSessOpened = 0;
			pVm->iSessStatus = VM_SESSION_NONE;
			SyBlobReset(&pVm->sSessId);
			if( iRan < 0 ){
				return PH7_EXCEPTION;
			}
			return PH7_VmThrowException(pCtx,"Error","Session id must be a string");
		}
		if( iRan > 0 ){
			SyBlobReset(&pVm->sSessId);
			SyBlobAppend(&pVm->sSessId,SyBlobData(&sRes.sBlob),SyBlobLength(&sRes.sBlob));
			bUserId = 1;
		}
		PH7_MemObjRelease(&sRes);
	}
	if( SyBlobLength(&pVm->sSessId) == 0 && !bUserId ){
		VmSessGenId(pVm,&pVm->sSessId);
	}
	SyBlobInit(&sFile,&pVm->sAllocator);
	VmSessFile(pVm,&sFile);
	if( pVm->bHeadersSent && VmSessCookieOwed(pVm) ){
		/* php sends the cookie between opening the store and reading it
		 * (php_session_reset_id): headers this start's own warnings already sent
		 * leave it unsendable, and the session is aborted -- a user handler is
		 * opened, the warning raised, then closed; the files store, whose open
		 * creates nothing, is never touched. No read either way. */
		SyBlob sMsg;
		int bUser = VmSessHasUser(pVm);
		if( bUser ){
			VmSessUserOpen(pVm);
		}
		SyBlobRelease(&sFile);
		SyBlobReset(&pVm->sSessId);
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobAppend(&sMsg,"session_start(): Session cookie cannot be sent after headers have already been sent",
			sizeof("session_start(): Session cookie cannot be sent after headers have already been sent")-1);
		PH7_VmAppendWhere(pVm,&sMsg,0);
		SyBlobNullAppend(&sMsg);
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,(const char *)SyBlobData(&sMsg));
		SyBlobRelease(&sMsg);
		if( bUser ){
			VmSessCloseStore(pVm);
		}
		pVm->iSessStatus = VM_SESSION_NONE;
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( !VmSessHasUser(pVm) && !VmSessOpenStore(pVm,&sFile,"session_start") ){
		/* php's files store fails this in its READ, after the track init. */
		pVm->iSessStatus = VM_SESSION_NONE;
		VmSessTrackInit(pVm);
		SyBlobRelease(&sFile);
		SyBlobReset(&pVm->sSessId);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	iLoad = VmSessLoad(pCtx,&sFile,"session_start");
	SyBlobRelease(&sFile);
	if( iLoad < 0 || iLoad == 0 ){
		pVm->iSessStatus = VM_SESSION_NONE;
	}
	if( iLoad < 0 ){
		return PH7_EXCEPTION;
	}
	if( iLoad == 2 ){
		/* php aborts (close(), the session still active), then warns, and
		 * the id goes. */
		VmSessCloseStore(pVm);
		pVm->iSessStatus = VM_SESSION_NONE;
		VmSessStoreFailed(pVm,"session_start",1);
		SyBlobReset(&pVm->sSessId);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( iLoad == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php collects HERE -- after the store is open and this session has been read,
	 * which is the only order in which a handler's gc() can use the connection its
	 * own open() made. PHL swept before either, so a user handler was asked to
	 * collect a store it had not been told to open yet: its log read gc,open,read
	 * where php's reads open,read,gc. */
	VmSessMaybeGc(pVm);
	VmSessDropHeld(pVm);   /* a new session's array is $_SESSION again */
	pVm->iSessStatus = VM_SESSION_ACTIVE;
	pVm->bSessVars = 1;
	if( pVm->bHeadersSent ){
		/* php_session_cache_limiter(): a limiter that can no longer be sent
		 * aborts the session just read, and the start fails. */
		SyBlob sLimiter;
		sxu32 nLimiter;
		SyBlobInit(&sLimiter,&pVm->sAllocator);
		PH7_VmIniGetStr(pVm,"session.cache_limiter",&sLimiter);
		nLimiter = SyBlobLength(&sLimiter);
		SyBlobRelease(&sLimiter);
		if( nLimiter > 0 ){
			ph7_value *pSess = VmSessArray(pVm);
			SyBlob sMsg;
			VmSessCloseStore(pVm);
			pVm->iSessStatus = VM_SESSION_NONE;
			SyBlobReset(&pVm->sSessId);
			if( pSess ){
				/* A failed start leaves $_SESSION empty in php. */
				VmSessEmptyArray(pVm,pSess);
			}
			SyBlobInit(&sMsg,&pVm->sAllocator);
			SyBlobAppend(&sMsg,"session_start(): Session cache limiter cannot be sent after headers have already been sent",
				sizeof("session_start(): Session cache limiter cannot be sent after headers have already been sent")-1);
			PH7_VmAppendWhere(pVm,&sMsg,0);
			SyBlobNullAppend(&sMsg);
			PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,(const char *)SyBlobData(&sMsg));
			SyBlobRelease(&sMsg);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	/* Remember WHERE, for the refusals a later write to a session directive
	 * meets. */
	PH7_VmSetSessionOrigin(pVm);
	VmSessSendCookie(pVm);
	VmSessSendCacheHeaders(pVm);
	if( sOpt.bReadClose ){
		/* php's `read_and_close`: the store is read and released again before the
		 * script runs, so a request that only READS the session does not hold its
		 * lock for the rest of its life. */
		VmSessWrite(pVm,"session_start()");
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * Write the open session back to its file and close it. Shared by the builtin and
 * by the request-shutdown writer, which is why it takes only the VM: at shutdown
 * there is no calling frame to report against.
 */
static void VmSessPutFileQuiet(ph7_vm *pVm,SyBlob *pFile,const char *zData,sxu32 nData,
	int bQuiet)
{
	ph7_value sPath,sPayload;
	ph7_value *apA[2];
	VmSessStrArg(pVm,&sPath,(const char *)SyBlobData(pFile),SyBlobLength(pFile));
	VmSessStrArg(pVm,&sPayload,zData,nData);
	apA[0] = &sPath;
	apA[1] = &sPayload;
	if( bQuiet ){
		VmSessCallQuiet(pVm,"file_put_contents",2,apA,0);
	}else{
		VmSessCall(pVm,"file_put_contents",2,apA,0);
	}
	PH7_MemObjRelease(&sPath);
	PH7_MemObjRelease(&sPayload);
}
static void VmSessPutFile(ph7_vm *pVm,SyBlob *pFile,const char *zData,sxu32 nData)
{
	VmSessPutFileQuiet(pVm,pFile,zData,nData,0);
}
/* Encode the open session and write it to the file the CURRENT id names. */
static int VmSessSave(ph7_vm *pVm,const char *zWho)
{
	int rcSave = 0;
	SyBlob sFile,sData;
	SyBlobInit(&sFile,&pVm->sAllocator);
	SyBlobInit(&sData,&pVm->sAllocator);
	VmSessFile(pVm,&sFile);
	/* An encode php refused still gets written — as the EMPTY payload, which is
	 * what its store is handed when the serializer answers nothing. The stale copy
	 * does not survive either way. */
	VmSessEncode(pVm,&sData,zWho);
	if( VmSessHasUser(pVm) ){
		ph7_value sId,sPayload,sRes;
		ph7_value *apA[2];
		int iOp = VM_SESS_OP_WRITE,iRan = 0;
		if( PH7_VmIniGetBool(pVm,"session.lazy_write",1)
		 && SyBlobLength(&pVm->sSessData) > 0
		 && SyBlobLength(&sData) == SyBlobLength(&pVm->sSessData)
		 && SyMemcmp(SyBlobData(&sData),SyBlobData(&pVm->sSessData),
			SyBlobLength(&sData)) == 0 ){
			/* session.lazy_write, php's default: a session whose data did not
			 * change is not written again — the store is only told the session was
			 * USED, so its expiry moves without the payload going over the wire.
			 * A handler that does not implement the interface still gets write().
			 *
			 * "Did not change" is a comparison against what the READ returned, so
			 * there has to have BEEN one: php keeps the read's value and skips this
			 * branch entirely when the store had nothing (its read reports failure
			 * for an absent session). Comparing lengths alone made a BRAND-NEW id
			 * whose $_SESSION stayed empty look unchanged — both payloads empty — so
			 * the one call that would have created the store never happened, and a
			 * handler that implements write() but not the optional updateTimestamp()
			 * was never told about the session at all. */
			iOp = VM_SESS_OP_UPDATE;
		}
		VmSessStrArg(pVm,&sId,(const char *)SyBlobData(&pVm->sSessId),
			SyBlobLength(&pVm->sSessId));
		VmSessStrArg(pVm,&sPayload,(const char *)SyBlobData(&sData),SyBlobLength(&sData));
		PH7_MemObjInit(pVm,&sRes);
		apA[0] = &sId;
		apA[1] = &sPayload;
		if( iOp == VM_SESS_OP_UPDATE ){
			iRan = VmSessUserCall(pVm,VM_SESS_OP_UPDATE,2,apA,&sRes);
			if( iRan == 0 ){
				iOp = VM_SESS_OP_WRITE;
			}
		}
		if( iOp == VM_SESS_OP_WRITE ){
			iRan = VmSessUserCall(pVm,VM_SESS_OP_WRITE,2,apA,&sRes);
		}
		if( iRan < 0 ){
			rcSave = -1;   /* the handler threw or exited */
		}
		if( iRan > 0 && (sRes.iFlags & MEMOBJ_BOOL) && sRes.x.iVal == 0 ){
			/* php_session_save_current_state(): a store that answered false
			 * is reported, naming the handler's class and the call */
			ph7_class_instance *pThis = (ph7_class_instance *)pVm->sSessHandler.x.pOther;
			char zMsg[640];
			SyBufferFormat(zMsg,sizeof(zMsg),
				"%s: Failed to write session data using user defined save handler."
				" (session.save_path: %.*s, handler: %z::%s)",zWho,
				(int)SyBlobLength(&pVm->sSessPath),(const char *)SyBlobData(&pVm->sSessPath),
				&pThis->pClass->sDisp,azSessOp[iOp]);
			/* raised by the shutdown write, it has no frame to name: php
			 * reports it `in Unknown on line 0` */
			pVm->bNoFrameLoc = pVm->bSessAtExit;
			PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
			pVm->bNoFrameLoc = 0;
		}
		PH7_MemObjRelease(&sRes);
		PH7_MemObjRelease(&sPayload);
		PH7_MemObjRelease(&sId);
	}else{
		VmSessPutFile(pVm,&sFile,(const char *)SyBlobData(&sData),SyBlobLength(&sData));
	}
	SyBlobRelease(&sFile);
	SyBlobRelease(&sData);
	return rcSave;
}
static void VmSessWrite(ph7_vm *pVm,const char *zWho)
{
	if( VmSessSave(pVm,zWho) < 0 ){
		/* a write() that threw or exited leaves that unwind pending, and php
		 * calls nothing more under it: the handler's close() never runs */
		pVm->bSessOpened = 0;
	}
	VmSessCloseStore(pVm);
	pVm->iSessStatus = VM_SESSION_NONE;
}
/* bool session_write_close() / session_commit() */
static int vm_builtin_session_write_close(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pVm->iSessStatus != VM_SESSION_ACTIVE ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	VmSessWrite(pVm,"session_write_close()");
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * php writes an open session back at REQUEST SHUTDOWN — from the session module's
 * own RSHUTDOWN, which runs after the script's register_shutdown_function()
 * callbacks and after the output buffers are flushed. Registering the writer as a
 * shutdown callback (what this did) put it FIRST in that list, so a `$_SESSION`
 * entry written from inside a shutdown callback — the flash-message / last-seen
 * idiom — was silently dropped.
 */
PH7_PRIVATE void PH7_VmSessionShutdown(ph7_vm *pVm)
{
	if( pVm->iSessStatus == VM_SESSION_ACTIVE ){
		/* php names this caller "PHP Request Shutdown" — there is no frame to
		 * report against, so a serializer diagnostic raised here says so --
		 * unless session_register_shutdown() queued session_write_close() to
		 * do the writing, which then names itself. */
		pVm->bSessAtExit = 1;
		VmSessWrite(pVm,pVm->bSessCloseAtExit ? "session_write_close()" : "PHP Request Shutdown");
		pVm->bSessAtExit = 0;
	}
}
/* bool session_abort() — drop the in-memory session without writing it back */
static int vm_builtin_session_abort(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pCtx->pVm->iSessStatus != VM_SESSION_ACTIVE ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Nothing is written, but the store is still RELEASED: abandoning the session
	 * is the end of this request's use of it. */
	VmSessCloseStore(pCtx->pVm);
	pCtx->pVm->iSessStatus = VM_SESSION_NONE;
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/* bool session_reset() — re-read the stored copy over the in-memory one */
static int vm_builtin_session_reset(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	SyBlob sFile;
	int iLoad;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pVm->iSessStatus != VM_SESSION_ACTIVE ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sFile,&pVm->sAllocator);
	VmSessFile(pVm,&sFile);
	/* php re-runs the whole initialization: a user store is opened again. */
	pVm->bSessOpened = 0;
	iLoad = VmSessLoad(pCtx,&sFile,"session_reset");
	SyBlobRelease(&sFile);
	if( iLoad < 0 ){
		return PH7_EXCEPTION;
	}
	if( iLoad == 2 ){
		/* A read that fails aborts the session php was resetting; the reset
		 * itself still answers true. */
		VmSessCloseStore(pVm);
		pVm->iSessStatus = VM_SESSION_NONE;
		VmSessStoreFailed(pVm,"session_reset",1);
		ph7_result_bool(pCtx,1);
		return PH7_OK;
	}
	/* php answers TRUE even when the store it just read was the one it had to
	 * destroy: the reset itself did happen. Its initialization ends by recording
	 * where the session was (re)started, which later refusals name. */
	PH7_VmSetSessionOrigin(pVm);
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/* bool session_unset() — empty $_SESSION, keep the session open */
static int vm_builtin_session_unset(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_value *pSess;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pVm->iSessStatus != VM_SESSION_ACTIVE ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pSess = VmSessArray(pVm);
	if( pSess ){
		PH7_MemObjRelease(pSess);
		pSess->x.pOther = PH7_NewHashmap(pVm,0,0);
		if( pSess->x.pOther ){
			MemObjSetType(pSess,MEMOBJ_HASHMAP);
		}
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/* bool session_destroy() */
static int vm_builtin_session_destroy(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	SyBlob sFile;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pVm->iSessStatus != VM_SESSION_ACTIVE ){
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,
			"session_destroy(): Trying to destroy uninitialized session");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( VmSessHasUser(pVm) ){
		ph7_value sRes;
		PH7_MemObjInit(pVm,&sRes);
		VmSessUserId(pVm,VM_SESS_OP_DESTROY,&sRes);
		PH7_MemObjRelease(&sRes);
		/* The store is released as well: destroying is the end of this session's
		 * use of it, exactly as closing is. */
		VmSessCloseStore(pVm);
	}else{
		SyBlobInit(&sFile,&pVm->sAllocator);
		VmSessFile(pVm,&sFile);
		VmSessUnlinkIfExists(pVm,&sFile);
		SyBlobRelease(&sFile);
	}
	pVm->iSessStatus = VM_SESSION_NONE;
	pVm->bSessVars = 0;   /* php_rshutdown_session_globals() */
	SyBlobReset(&pVm->sSessId);
	SyBlobReset(&pVm->sSessStartFile);   /* ...which forgets where it was started */
	pVm->nSessStartLine = 0;
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/* bool session_regenerate_id(bool $delete_old_session = false) */
static int vm_builtin_session_regenerate_id(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	SyBlob sFile;
	if( pVm->iSessStatus != VM_SESSION_ACTIVE ){
		VmSessStartedError(pVm,PH7_CTX_WARNING,
			"session_regenerate_id(): Session ID cannot be regenerated when there is no active session");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sFile,&pVm->sAllocator);
	if( nArg > 0 && ph7_value_to_bool(apArg[0]) ){
		VmSessFile(pVm,&sFile);
		VmSessUnlinkIfExists(pVm,&sFile);
	}else{
		/* The old id keeps what the session holds NOW. A regenerating request is the
		 * one whose reply may not arrive, so php leaves the previous id readable
		 * rather than a session that exists under neither id. */
		VmSessSave(pVm,"session_regenerate_id()");
	}
	VmSessGenId(pVm,&pVm->sSessId);
	/* The new id's store is OPENED, which for the files handler means it exists and
	 * is empty until the session closes over it. */
	VmSessFile(pVm,&sFile);
	VmSessPutFile(pVm,&sFile,"",0);
	SyBlobRelease(&sFile);
	/* The client is told the new id here; without this the browser keeps sending
	 * the old one and the regenerated session is unreachable. */
	VmSessSendCookie(pVm);
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * The seven cookie directives, in the order php's session_get_cookie_params()
 * reports them and with the TYPE each one is reported as: an int lifetime, three
 * bools, three strings.
 */
static const struct {
	const char *zKey;
	const char *zIni;
	int iKind;    /* 0 = string, 1 = int, 2 = bool */
} aSessCookieParam[] = {
	{ "lifetime",    "session.cookie_lifetime",    1 },
	{ "path",        "session.cookie_path",        0 },
	{ "domain",      "session.cookie_domain",      0 },
	{ "secure",      "session.cookie_secure",      2 },
	{ "partitioned", "session.cookie_partitioned", 2 },
	{ "httponly",    "session.cookie_httponly",    2 },
	{ "samesite",    "session.cookie_samesite",    0 },
};
/* array session_get_cookie_params() */
static int vm_builtin_session_get_cookie_params(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_value *pArray,*pVal;
	sxu32 n;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	pArray = ph7_context_new_array(pCtx);
	pVal = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pVal == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	for( n = 0 ; n < SX_ARRAYSIZE(aSessCookieParam) ; n++ ){
		if( aSessCookieParam[n].iKind == 1 ){
			ph7_value_int64(pVal,PH7_VmIniGetInt(pVm,aSessCookieParam[n].zIni,0));
		}else if( aSessCookieParam[n].iKind == 2 ){
			ph7_value_bool(pVal,PH7_VmIniGetBool(pVm,aSessCookieParam[n].zIni,0));
		}else{
			SyBlob sVal;
			SyBlobInit(&sVal,&pVm->sAllocator);
			PH7_VmIniGetStr(pVm,aSessCookieParam[n].zIni,&sVal);
			ph7_value_string_format(pVal,"%.*s",(int)SyBlobLength(&sVal),
				(const char *)SyBlobData(&sVal));
			SyBlobRelease(&sVal);
		}
		ph7_array_add_strkey_elem(pArray,aSessCookieParam[n].zKey,pVal);
		ph7_value_reset_string_cursor(pVal);
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
struct VmSessCookieArgs {
	ph7_vm *pVm;
	int nApplied;
	ph7_value aVal[SX_ARRAYSIZE(aSessCookieParam)];   /* what each known key said ... */
	int aSet[SX_ARRAYSIZE(aSessCookieParam)];         /* ... when it said anything */
};
/* php reads the whole array first -- a key given twice keeps its last value --
 * and writes only afterwards, in its own order (VmSessWriteCookieParams). */
static int VmSessCookieOptWalker(ph7_value *pKey,ph7_value *pVal,void *pUserData)
{
	struct VmSessCookieArgs *pArgs = (struct VmSessCookieArgs *)pUserData;
	const char *zKey;
	int nKey = 0;
	sxu32 n;
	if( ph7_value_is_int(pKey) ){
		PH7_VmThrowError(pArgs->pVm,0,PH7_CTX_WARNING,
			"session_set_cookie_params(): Argument #1 ($lifetime_or_options) cannot contain numeric keys");
		return PH7_OK;
	}
	zKey = ph7_value_to_string(pKey,&nKey);
	for( n = 0 ; n < SX_ARRAYSIZE(aSessCookieParam) ; n++ ){
		if( nKey == (int)SyStrlen(aSessCookieParam[n].zKey)
		 && SyStrnicmp(zKey,aSessCookieParam[n].zKey,(sxu32)nKey) == 0 ){
			PH7_MemObjRelease(&pArgs->aVal[n]);
			if( aSessCookieParam[n].iKind == 2 ){
				ph7_value_bool(&pArgs->aVal[n],ph7_value_to_bool(pVal));
			}else{
				int nVal = 0;
				const char *zVal = ph7_value_to_string(pVal,&nVal);
				ph7_value_string(&pArgs->aVal[n],zVal,nVal);
			}
			pArgs->aSet[n] = 1;
			pArgs->nApplied++;
			return PH7_OK;
		}
	}
	{
		char zMsg[160];
		SyBufferFormat(zMsg,sizeof(zMsg),
			"session_set_cookie_params(): Argument #1 ($lifetime_or_options)"
			" contains an unrecognized key \"%.*s\"",nKey,zKey);
		PH7_VmThrowError(pArgs->pVm,0,PH7_CTX_WARNING,zMsg);
	}
	return PH7_OK;
}
/*
 * php's writes, in its fixed order (lifetime, path, domain, secure, partitioned,
 * httponly, samesite -- the table's), each through the directive's own rule with
 * session_set_cookie_params() named in its warning: the first one refused (a
 * negative lifetime) ends the call with FALSE, leaving the rest unwritten.
 */
static int VmSessWriteCookieParams(struct VmSessCookieArgs *pArgs)
{
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aSessCookieParam) ; n++ ){
		const char *zVal;
		int nVal = 0;
		if( !pArgs->aSet[n] ){
			continue;
		}
		if( aSessCookieParam[n].iKind == 2 ){
			zVal = ph7_value_to_bool(&pArgs->aVal[n]) ? "1" : "0";
			nVal = 1;
		}else{
			zVal = ph7_value_to_string(&pArgs->aVal[n],&nVal);
		}
		if( !PH7_VmIniSet(pArgs->pVm,aSessCookieParam[n].zIni,(sxu32)SyStrlen(aSessCookieParam[n].zIni),
				zVal,(sxu32)nVal,"session_set_cookie_params()") ){
			return 0;
		}
	}
	return 1;
}
static void VmSessCookieArgsRelease(struct VmSessCookieArgs *pArgs)
{
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aSessCookieParam) ; n++ ){
		PH7_MemObjRelease(&pArgs->aVal[n]);
	}
}
/*
 * bool session_set_cookie_params(array|int $lifetime_or_options, ?string $path = null,
 *     ?string $domain = null, ?bool $secure = null, ?bool $httponly = null)
 */
static int vm_builtin_session_set_cookie_params(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"session_set_cookie_params() expects at least 1 argument, 0 given");
	}
	if( !ph7_value_is_array(apArg[0]) && !ph7_value_is_int(apArg[0]) ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"session_set_cookie_params(): Argument #1 ($lifetime_or_options) must be"
			" of type array|int, %s given",PH7_MemObjTypeDump(apArg[0]));
	}
	if( !PH7_VmIniGetBool(pVm,"session.use_cookies",1) ){
		/* php's first refusal: there is no cookie for the parameters to shape */
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,
			"session_set_cookie_params(): Session cookies cannot be used when session.use_cookies is disabled");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Both refusals are about the header the parameters would have gone into: one
	 * already written, or one this session already sent. */
	if( VmSessLocked(pCtx,"session_set_cookie_params","Session cookie parameters",1) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	{
		struct VmSessCookieArgs sArgs;
		sxu32 n;
		int bOk;
		SyZero(&sArgs,sizeof(sArgs));
		sArgs.pVm = pVm;
		for( n = 0 ; n < SX_ARRAYSIZE(aSessCookieParam) ; n++ ){
			PH7_MemObjInit(pVm,&sArgs.aVal[n]);
		}
		if( ph7_value_is_array(apArg[0]) ){
			ph7_array_walk(apArg[0],VmSessCookieOptWalker,&sArgs);
			if( sArgs.nApplied < 1 ){
				VmSessCookieArgsRelease(&sArgs);
				return PH7_VmThrowException(pCtx,"ValueError",
					"session_set_cookie_params(): Argument #1 ($lifetime_or_options) must"
					" contain at least 1 valid key");
			}
		}else{
			/* the positional form: lifetime, then path, domain, secure, httponly
			 * (aSessCookieParam's rows 0, 1, 2, 3 and 5) */
			static const int aPos[] = { 0, 1, 2, 3, 5 };
			sxu32 i;
			ph7_value_int64(&sArgs.aVal[0],ph7_value_to_int64(apArg[0]));
			sArgs.aSet[0] = 1;
			for( i = 1 ; i < SX_ARRAYSIZE(aPos) && (int)i < nArg ; i++ ){
				int iRow = aPos[i];
				if( ph7_value_is_null(apArg[i]) ){
					continue;
				}
				if( aSessCookieParam[iRow].iKind == 2 ){
					ph7_value_bool(&sArgs.aVal[iRow],ph7_value_to_bool(apArg[i]));
				}else{
					int nVal = 0;
					const char *zVal = ph7_value_to_string(apArg[i],&nVal);
					ph7_value_string(&sArgs.aVal[iRow],zVal,nVal);
				}
				sArgs.aSet[iRow] = 1;
			}
		}
		bOk = VmSessWriteCookieParams(&sArgs);
		VmSessCookieArgsRelease(&sArgs);
		ph7_result_bool(pCtx,bOk);
	}
	return PH7_OK;
}
/*
 * php's four cache limiters, and the headers each one puts on a reply that
 * carries a session. A session is per-visitor state, so the default (`nocache`)
 * tells every cache in the path not to keep the page at all; `public` is the
 * opt-out, and the two `private` forms let the BROWSER keep it while no shared
 * cache may. A limiter php does not know (including the empty one, which is how a
 * program turns this off) sends nothing -- php validates nothing here.
 *
 * `Expires: Thu, 19 Nov 1981 08:52:00 GMT` is php's own already-expired constant,
 * and Last-Modified is the mtime of the script that started the session.
 */
static void VmSessSendCacheHeaders(ph7_vm *pVm)
{
	SyBlob sLimiter;
	const char *zLim;
	sxu32 nLim;
	sxi64 iExpire;
	char zBuf[128];
	int nBuf;
	if( !pVm->bHttpContext ){
		return;
	}
	SyBlobInit(&sLimiter,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"session.cache_limiter",&sLimiter);
	zLim = (const char *)SyBlobData(&sLimiter);
	nLim = SyBlobLength(&sLimiter);
	iExpire = PH7_VmIniGetInt(pVm,"session.cache_expire",180) * 60;
	if( nLim == sizeof("nocache")-1 && SyMemcmp(zLim,"nocache",nLim) == 0 ){
		PH7_VmSetResponseHeader(pVm,"Expires","Thu, 19 Nov 1981 08:52:00 GMT",
			sizeof("Thu, 19 Nov 1981 08:52:00 GMT")-1);
		PH7_VmSetResponseHeader(pVm,"Cache-Control","no-store, no-cache, must-revalidate",
			sizeof("no-store, no-cache, must-revalidate")-1);
		PH7_VmSetResponseHeader(pVm,"Pragma","no-cache",sizeof("no-cache")-1);
	}else if( (nLim == sizeof("public")-1 && SyMemcmp(zLim,"public",nLim) == 0)
	       || (nLim == sizeof("private")-1 && SyMemcmp(zLim,"private",nLim) == 0)
	       || (nLim == sizeof("private_no_expire")-1
	        && SyMemcmp(zLim,"private_no_expire",nLim) == 0) ){
		int bPublic = nLim == sizeof("public")-1;
		int bNoExpire = nLim == sizeof("private_no_expire")-1;
		if( bPublic ){
			nBuf = PH7_VmHttpDate((sxi64)time(0) + iExpire,zBuf,(int)sizeof(zBuf));
			if( nBuf > 0 ){
				PH7_VmSetResponseHeader(pVm,"Expires",zBuf,(sxu32)nBuf);
			}
		}else if( !bNoExpire ){
			PH7_VmSetResponseHeader(pVm,"Expires","Thu, 19 Nov 1981 08:52:00 GMT",
				sizeof("Thu, 19 Nov 1981 08:52:00 GMT")-1);
		}
		nBuf = SyBufferFormat(zBuf,sizeof(zBuf),"%s, max-age=%qd",
			bPublic ? "public" : "private",iExpire);
		PH7_VmSetResponseHeader(pVm,"Cache-Control",zBuf,(sxu32)nBuf);
		{
			/* The document's own age: the script that is running. */
			SyString *pFile = (SyString *)SySetPeek(&pVm->aFiles);
			if( pFile && pFile->nByte > 0 ){
				ph7_value sPath,sTime;
				ph7_value *apA[1];
				VmSessStrArg(pVm,&sPath,pFile->zString,pFile->nByte);
				PH7_MemObjInit(pVm,&sTime);
				apA[0] = &sPath;
				VmSessCallQuiet(pVm,"filemtime",1,apA,&sTime);
				if( sTime.iFlags & MEMOBJ_INT ){
					nBuf = PH7_VmHttpDate(sTime.x.iVal,zBuf,(int)sizeof(zBuf));
					if( nBuf > 0 ){
						PH7_VmSetResponseHeader(pVm,"Last-Modified",zBuf,(sxu32)nBuf);
					}
				}
				PH7_MemObjRelease(&sTime);
				PH7_MemObjRelease(&sPath);
			}
		}
	}
	SyBlobRelease(&sLimiter);
}
/* string|false session_cache_limiter(?string $value = null) */
static int vm_builtin_session_cache_limiter(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	SyBlob sOld;
	SyBlobInit(&sOld,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"session.cache_limiter",&sOld);
	if( nArg > 0 && !ph7_value_is_null(apArg[0]) ){
		int nVal = 0;
		const char *zVal;
		if( pVm->iSessStatus == VM_SESSION_ACTIVE ){
			/* The headers went out with the session; there is nothing left to
			 * decide. */
			VmSessStartedError(pVm,PH7_CTX_WARNING,
				"session_cache_limiter(): Session cache limiter cannot be changed"
				" when a session is active");
			SyBlobRelease(&sOld);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		zVal = ph7_value_to_string(apArg[0],&nVal);
		PH7_VmIniSet(pVm,"session.cache_limiter",sizeof("session.cache_limiter")-1,
			zVal,(sxu32)nVal,"session_cache_limiter()");
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOld),(int)SyBlobLength(&sOld));
	SyBlobRelease(&sOld);
	return PH7_OK;
}
/* int|false session_cache_expire(?int $value = null) */
static int vm_builtin_session_cache_expire(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	sxi64 iOld = PH7_VmIniGetInt(pVm,"session.cache_expire",180);
	if( nArg > 0 && !ph7_value_is_null(apArg[0]) ){
		if( pVm->iSessStatus == VM_SESSION_ACTIVE ){
			/* php answers the CURRENT value here rather than false, unlike its
			 * neighbour. */
			VmSessStartedError(pVm,PH7_CTX_WARNING,
				"session_cache_expire(): Session cache expiration cannot be changed"
				" when a session is active");
		}else{
			char zVal[32];
			int nVal = SyBufferFormat(zVal,sizeof(zVal),"%qd",ph7_value_to_int64(apArg[0]));
			PH7_VmIniSet(pVm,"session.cache_expire",sizeof("session.cache_expire")-1,
				zVal,(sxu32)nVal,"session_cache_expire()");
		}
	}
	ph7_result_int64(pCtx,iOld);
	return PH7_OK;
}
/*
 * SessionHandler: php's built-in `files` store, exposed as a class so a program
 * can DECORATE it -- `class Locking extends SessionHandler { public function
 * read($id) { …; return parent::read($id); } }`. Its methods are the same C
 * routines the engine's own store uses, so the two cannot drift.
 */
/*
 * php's PS_SANITY_CHECK: SessionHandler delegates to the store session.save_handler
 * named before the userland one replaced it, and only while a session is active
 * -- outside one, or with no such store, it is an Error. read(), write(),
 * destroy(), gc() and close() also need the parent's open() to have succeeded
 * (PS_SANITY_CHECK_IS_OPEN): a warning and false otherwise. Answers 1 when the
 * call must stop (the result already set or the Error thrown).
 */
static int SessHandlerRefused(ph7_context *pCtx,int bNeedOpen)
{
	ph7_vm *pVm = pCtx->pVm;
	if( pVm->iSessStatus != VM_SESSION_ACTIVE ){
		PH7_VmThrowException(pCtx,"Error","Session is not active");
		return 1;
	}
	if( !pVm->bSessDefaultMod ){
		PH7_VmThrowException(pCtx,"Error","Cannot call default session handler");
		return 1;
	}
	if( bNeedOpen && !pVm->bSessParentOpen ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Parent session handler is not open");
		ph7_result_bool(pCtx,0);
		return 1;
	}
	return 0;
}
/* php's files store opens a session file (ps_files_open, for read() and write())
 * only for an id inside php_session_valid_key()'s alphabet: the id names a FILE
 * under the save path, so `../x` must never reach the filesystem. */
static int SessHandlerBadId(ph7_context *pCtx,ph7_value *pId)
{
	int nId = 0;
	const char *zId = ph7_value_to_string(pId,&nId);
	if( VmSessIdValid(zId,(sxu32)nId) ){
		return 0;
	}
	ph7_context_throw_error(pCtx,PH7_CTX_WARNING,
		"Session ID is too long or contains illegal characters."
		" Only the A-Z, a-z, 0-9, \"-\", and \",\" characters are allowed");
	ph7_result_bool(pCtx,0);
	return 1;
}
static int vm_builtin_SessionHandler_open(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	if( SessHandlerRefused(pCtx,0) ){
		return PH7_OK;
	}
	pVm->bSessParentOpen = 1;
	if( nArg > 0 ){
		int nPath = 0;
		const char *zPath = ph7_value_to_string(apArg[0],&nPath);
		if( nPath > 0 ){
			while( nPath > 0 && zPath[nPath-1] == '/' ){ nPath--; }
			SyBlobReset(&pVm->sSessPath);
			SyBlobAppend(&pVm->sSessPath,zPath,(sxu32)nPath);
		}
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
static int vm_builtin_SessionHandler_close(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( SessHandlerRefused(pCtx,1) ){
		return PH7_OK;
	}
	pCtx->pVm->bSessParentOpen = 0;
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/* Build "<save_path>/sess_<id>" for an id the CALLER named. */
static void VmSessFileFor(ph7_vm *pVm,ph7_value *pId,SyBlob *pOut)
{
	int nId = 0;
	const char *zId = pId ? ph7_value_to_string(pId,&nId) : "";
	VmSessPathFor(pVm,zId,(sxu32)nId,pOut);
}
static int vm_builtin_SessionHandler_read(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	SyBlob sFile;
	ph7_value sData;
	if( SessHandlerRefused(pCtx,1) ){
		return PH7_OK;
	}
	if( nArg < 1 ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	if( SessHandlerBadId(pCtx,apArg[0]) ){
		return PH7_OK;
	}
	SyBlobInit(&sFile,&pVm->sAllocator);
	VmSessFileFor(pVm,apArg[0],&sFile);
	PH7_MemObjInit(pVm,&sData);
	if( VmSessReadFile(pVm,&sFile,&sData) ){
		ph7_result_string(pCtx,(const char *)SyBlobData(&sData.sBlob),
			(int)SyBlobLength(&sData.sBlob));
	}else{
		/* php's files handler answers the EMPTY string for a store that is not
		 * there; false is reserved for a read that failed. */
		ph7_result_string(pCtx,"",0);
	}
	PH7_MemObjRelease(&sData);
	SyBlobRelease(&sFile);
	return PH7_OK;
}
static int vm_builtin_SessionHandler_write(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	SyBlob sFile;
	int nData = 0;
	const char *zData = "";
	if( SessHandlerRefused(pCtx,1) ){
		return PH7_OK;
	}
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 1 ){
		zData = ph7_value_to_string(apArg[1],&nData);
	}
	if( SessHandlerBadId(pCtx,apArg[0]) ){
		return PH7_OK;
	}
	SyBlobInit(&sFile,&pVm->sAllocator);
	VmSessFileFor(pVm,apArg[0],&sFile);
	VmSessPutFile(pVm,&sFile,zData,(sxu32)nData);
	SyBlobRelease(&sFile);
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
static int vm_builtin_SessionHandler_destroy(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	SyBlob sFile;
	if( SessHandlerRefused(pCtx,1) ){
		return PH7_OK;
	}
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sFile,&pVm->sAllocator);
	VmSessFileFor(pVm,apArg[0],&sFile);
	VmSessUnlinkIfExists(pVm,&sFile);
	SyBlobRelease(&sFile);
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
static int vm_builtin_SessionHandler_gc(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	/* The FILES sweep, never the dispatcher: this IS the files handler, and a
	 * program that decorates it is the user handler the dispatcher would call.
	 * php's signature takes the lifetime, so an explicit one wins over the ini. */
	sxi64 iMaxLife = nArg > 0
		? ph7_value_to_int64(apArg[0])
		: PH7_VmIniGetInt(pCtx->pVm,"session.gc_maxlifetime",1440);
	if( SessHandlerRefused(pCtx,1) ){
		return PH7_OK;
	}
	{
		sxi64 nGone = VmSessGcFiles(pCtx->pVm,iMaxLife);
		if( nGone < 0 ){
			ph7_result_bool(pCtx,0);
		}else{
			ph7_result_int64(pCtx,nGone);
		}
	}
	return PH7_OK;
}
static int vm_builtin_SessionHandler_create_sid(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SyBlob sId;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( SessHandlerRefused(pCtx,0) ){
		return PH7_OK;
	}
	SyBlobInit(&sId,&pCtx->pVm->sAllocator);
	VmSessGenId(pCtx->pVm,&sId);
	ph7_result_string(pCtx,(const char *)SyBlobData(&sId),(int)SyBlobLength(&sId));
	SyBlobRelease(&sId);
	return PH7_OK;
}
/*
 * bool session_set_save_handler(SessionHandlerInterface $handler,
 *     bool $register_shutdown = true)
 * bool session_set_save_handler(callable $open, callable $close, callable $read,
 *     callable $write, callable $destroy, callable $gc,
 *     callable $create_sid = ?, callable $validate_sid = ?,
 *     callable $update_timestamp = ?)
 */
static int vm_builtin_session_set_save_handler(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class *pIface;
	ph7_class_instance *pThis;
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"session_set_save_handler() expects at least 1 argument, 0 given");
	}
	/* The handler decides what the store IS, so php will not take one once a
	 * session is open or a header has gone out. */
	if( VmSessLocked(pCtx,"session_set_save_handler","Session save handler",1) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pIface = PH7_VmExtractClass(pVm,"SessionHandlerInterface",
		sizeof("SessionHandlerInterface")-1,0,0);
	pThis = (apArg[0]->iFlags & MEMOBJ_OBJ)
		? (ph7_class_instance *)apArg[0]->x.pOther : 0;
	if( pThis == 0 || pIface == 0 || !PH7_VmInstanceOf(pThis->pClass,pIface) ){
		/* php ALSO takes six-to-nine callables here and DEPRECATES that spelling
		 * (8.4: "Providing individual callbacks instead of an object implementing
		 * SessionHandlerInterface is deprecated"). The scope policy targets php's
		 * non-deprecated surface, so the callables form is refused rather than
		 * carried — with php's own message for a first argument that is not a
		 * handler, which is what each of those callables is. */
		const char *zGiven = "";
		if( pThis && pThis->pClass ){
			zGiven = pThis->pClass->sName.zString;
		}else{
			zGiven = ph7_type_name(apArg[0]);
		}
		return PH7_VmThrowException(pCtx,"TypeError",
			"session_set_save_handler(): Argument #1 ($open) must be of type"
			" SessionHandlerInterface, %s given",zGiven);
	}
	PH7_MemObjRelease(&pVm->sSessHandler);
	PH7_MemObjStore(apArg[0],&pVm->sSessHandler);
	pVm->bSessOpened = 0;
	pVm->bSessDefaultMod = 1;   /* the store before "user" becomes SessionHandler's */
	if( nArg < 2 || ph7_value_to_bool(apArg[1]) ){
		pVm->bSessCloseAtExit = 1;   /* php's default: session_register_shutdown() */
	}
	PH7_VmIniSet(pVm,"session.save_handler",sizeof("session.save_handler")-1,
		"user",sizeof("user")-1,"session_set_save_handler()");
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/* string|false session_module_name(?string $module = null) */
static int vm_builtin_session_module_name(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	SyBlob sOld;
	SyBlobInit(&sOld,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"session.save_handler",&sOld);
	if( !VmSessModuleKnown(pVm) ){
		/* php answers the module it RESOLVED, and an unknown name resolved none */
		SyBlobReset(&sOld);
	}else{
		/* ...by the module's OWN name, whatever case the directive was written in */
		int bUser = SyBlobLength(&sOld) == 4;
		SyBlobReset(&sOld);
		SyBlobAppend(&sOld,bUser ? "user" : "files",bUser ? 4 : 5);
	}
	if( nArg > 0 && !ph7_value_is_null(apArg[0]) ){
		int nVal = 0;
		const char *zVal = ph7_value_to_string(apArg[0],&nVal);
		if( VmSessLocked(pCtx,"session_module_name","Session save handler module",1) ){
			SyBlobRelease(&sOld);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		if( nVal == 4 && SyStrnicmp(zVal,"user",4) == 0 ){
			/* the userland store is session_set_save_handler()'s to install */
			SyBlobRelease(&sOld);
			return PH7_VmThrowException(pCtx,"ValueError",
				"session_module_name(): Argument #1 ($module) cannot be \"user\"");
		}
		if( !(nVal == 5 && SyStrnicmp(zVal,"files",5) == 0) ){
			/* php looks the module up in its registered list (ignoring case); this
			 * build registers the `files` store and the `user` one
			 * session_set_save_handler() installs, which is every module a
			 * CLI-plus-`-S` engine has. */
			char zMsg[192];
			SyBufferFormat(zMsg,sizeof(zMsg),
				"session_module_name(): Session handler module \"%.*s\" cannot be found",
				nVal,zVal);
			PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
			SyBlobRelease(&sOld);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		if( nVal == 5 ){   /* `files`, in any case */
			/* Back to the built-in store: the userland handler is dropped. */
			PH7_MemObjRelease(&pVm->sSessHandler);
			pVm->bSessOpened = 0;
		}
		PH7_VmIniSet(pVm,"session.save_handler",sizeof("session.save_handler")-1,
			zVal,(sxu32)nVal,"session_module_name()");
		pVm->bSessDefaultMod = 1;
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOld),(int)SyBlobLength(&sOld));
	SyBlobRelease(&sOld);
	return PH7_OK;
}
/* int|false session_gc() */

static int vm_builtin_session_gc(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pVm->iSessStatus != VM_SESSION_ACTIVE ){
		/* The collector is the STORE's, and php only reaches a store through an
		 * open session. */
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,
			"session_gc(): Session cannot be garbage collected when there is no active session");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	{
		sxi64 nGone = VmSessGc(pVm);
		if( nGone < 0 ){
			ph7_result_bool(pCtx,0);   /* php: a collection that failed */
		}else{
			ph7_result_int64(pCtx,nGone);
		}
	}
	return PH7_OK;
}
/*
 * void session_register_shutdown()
 *
 * php's own escape hatch for a script that installs a shutdown function which
 * calls exit(): the remaining callbacks are skipped, so php re-registers the
 * session writer as a callback of its OWN to make sure the session is still
 * written. The writer here runs from the VM's request shutdown, past every
 * callback and past a halt, so there is nothing left for this to arrange.
 */
static int vm_builtin_session_register_shutdown(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	pCtx->pVm->bSessCloseAtExit = 1;
	ph7_result_null(pCtx);
	return PH7_OK;
}
/* string|false session_create_id(string $prefix = "") */
static int vm_builtin_session_create_id(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zPfx = "";
	int nPfx = 0;
	SyBlob sId;
	if( nArg > 0 && !ph7_value_is_null(apArg[0]) ){
		zPfx = ph7_value_to_string(apArg[0],&nPfx);
	}
	if( nPfx > VM_SESS_MAX_ID ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"session_create_id(): Argument #1 ($prefix) cannot be longer than %d characters",
			VM_SESS_MAX_ID);
	}
	if( nPfx > 0 && !VmSessIdValid(zPfx,(sxu32)nPfx) ){
		/* The prefix becomes the front of an id, so it lives under the id's own
		 * alphabet — php reports it and answers false rather than making one it
		 * would then refuse to start. */
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,
			"session_create_id(): Prefix cannot contain special characters."
			" Only the A-Z, a-z, 0-9, \"-\", and \",\" characters are allowed");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sId,&pVm->sAllocator);
	VmSessGenId(pVm,&sId);
	ph7_result_string(pCtx,zPfx,nPfx);
	ph7_result_string(pCtx,(const char *)SyBlobData(&sId),(int)SyBlobLength(&sId));
	SyBlobRelease(&sId);
	return PH7_OK;
}
/* string|false session_encode() */
static int vm_builtin_session_encode(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	SyBlob sData;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( !pVm->bSessVars ){
		/* php asks for the session VARIABLES, not an active session: they
		 * outlive session_write_close() and go with session_destroy() */
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,
			"session_encode(): Cannot encode non-existent session");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sData,&pVm->sAllocator);
	if( VmSessEncode(pVm,&sData,"session_encode()") && SyBlobLength(&sData) > 0 ){
		/* (an encoding of nothing is php's NULL: false) */
		ph7_result_string(pCtx,(const char *)SyBlobData(&sData),(int)SyBlobLength(&sData));
	}else{
		ph7_result_bool(pCtx,0);
	}
	SyBlobRelease(&sData);
	return PH7_OK;
}
/* bool session_decode(string $data) */
static int vm_builtin_session_decode(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_value *pSess;
	const char *zData;
	int nData = 0,iDec;
	if( pVm->iSessStatus != VM_SESSION_ACTIVE ){
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,
			"session_decode(): Session data cannot be decoded when there is no active session");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pSess = VmSessArray(pVm);
	if( pSess == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zData = ph7_value_to_string(apArg[0],&nData);
	VmSessNormalizeVars(pVm,"session_decode()");
	/* Unlike session_start(), this one decodes OVER whatever $_SESSION already
	 * holds — for the two keyed handlers; php_serialize replaces the variable. */
	iDec = VmSessDecodeInto(pCtx,zData,(sxu32)nData,pSess);
	if( iDec < 0 ){
		return PH7_EXCEPTION;
	}
	if( iDec == 0 ){
		SyBlob sFile;
		SyBlobInit(&sFile,&pVm->sAllocator);
		VmSessFile(pVm,&sFile);
		VmSessDestroyBadStore(pVm,&sFile,"session_decode");
		SyBlobRelease(&sFile);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * php's three save-handler interfaces, and the class that implements the first
 * two over the built-in `files` store.
 *
 * Every method here declares a return type, and every one of them is php's
 * TENTATIVE kind (the leading `@`) -- which is what lets a handler written
 * before php 8.1 keep answering whatever its store answers. The rows used to
 * declare none at all, on the belief that php's stubs declare none; php's
 * stubs declare all sixteen, and a return-type sweep of both engines reports
 * every one. `read` is the pair's odd one (`string|false`, not `string`), and
 * `gc` answers php's `int|false` -- the count of records it removed.
 */
static sxi32 VmSessInstallClasses(ph7_vm *pVm)
{
	static const PH7_NativeMethodDef aIface[] = {
		{ "open",    PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "string $path, string $name", "@bool", 0 },
		{ "close",   PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "@bool", 0 },
		{ "read",    PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "string $id", "@string|false", 0 },
		{ "write",   PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "string $id, string $data", "@bool", 0 },
		{ "destroy", PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "string $id", "@bool", 0 },
		{ "gc",      PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "int $max_lifetime", "@int|false", 0 },
	};
	static const PH7_NativeMethodDef aIdIface[] = {
		{ "create_sid", PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "@string", 0 },
	};
	static const PH7_NativeMethodDef aStampIface[] = {
		{ "validateId",      PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "string $id", "@bool", 0 },
		{ "updateTimestamp", PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "string $id, string $data", "@bool", 0 },
	};
	static const PH7_NativeMethodDef aHandler[] = {
		{ "open",    PH7_MOD_PUBLIC, "string $path, string $name", "@bool",
		  vm_builtin_SessionHandler_open },
		{ "close",   PH7_MOD_PUBLIC, "", "@bool", vm_builtin_SessionHandler_close },
		{ "read",    PH7_MOD_PUBLIC, "string $id", "@string|false", vm_builtin_SessionHandler_read },
		{ "write",   PH7_MOD_PUBLIC, "string $id, string $data", "@bool",
		  vm_builtin_SessionHandler_write },
		{ "destroy", PH7_MOD_PUBLIC, "string $id", "@bool", vm_builtin_SessionHandler_destroy },
		{ "gc",      PH7_MOD_PUBLIC, "int $max_lifetime", "@int|false", vm_builtin_SessionHandler_gc },
		{ "create_sid", PH7_MOD_PUBLIC, "", "@string", vm_builtin_SessionHandler_create_sid },
	};
	static const PH7_NativeClassSpec aSpec[] = {
		{ "SessionHandlerInterface", 0, 0, PH7_CLASS_INTERFACE,
		  aIface, SX_ARRAYSIZE(aIface), 0, 0, 0, 0, 0, 0, 0 },
		{ "SessionIdInterface", 0, 0, PH7_CLASS_INTERFACE,
		  aIdIface, SX_ARRAYSIZE(aIdIface), 0, 0, 0, 0, 0, 0, 0 },
		{ "SessionUpdateTimestampHandlerInterface", 0, 0, PH7_CLASS_INTERFACE,
		  aStampIface, SX_ARRAYSIZE(aStampIface), 0, 0, 0, 0, 0, 0, 0 },
		{ "SessionHandler", 0, "SessionHandlerInterface,SessionIdInterface", 0,
		  aHandler, SX_ARRAYSIZE(aHandler), 0, 0, 0, 0, 0, 0, 0 },
	};
	return PH7_InstallNativeClasses(&(*pVm),aSpec,SX_ARRAYSIZE(aSpec));
}
PH7_PRIVATE sxi32 PH7_VmInstallSession(ph7_vm *pVm)
{
	static const struct {
		const char *zName;
		ProchHostFunction xFunc;
	} aFunc[] = {
		{ "session_status",        vm_builtin_session_status        },
		{ "session_id",            vm_builtin_session_id            },
		{ "session_name",          vm_builtin_session_name          },
		{ "session_save_path",     vm_builtin_session_save_path     },
		{ "session_start",         vm_builtin_session_start         },
		{ "session_write_close",   vm_builtin_session_write_close   },
		{ "session_commit",        vm_builtin_session_write_close   },
		{ "session_abort",         vm_builtin_session_abort         },
		{ "session_reset",         vm_builtin_session_reset         },
		{ "session_unset",         vm_builtin_session_unset         },
		{ "session_destroy",       vm_builtin_session_destroy       },
		{ "session_regenerate_id", vm_builtin_session_regenerate_id },
		{ "session_encode",        vm_builtin_session_encode        },
		{ "session_decode",        vm_builtin_session_decode        },
		{ "session_create_id",     vm_builtin_session_create_id     },
		{ "session_gc",            vm_builtin_session_gc            },
		{ "session_module_name",   vm_builtin_session_module_name   },
		{ "session_set_save_handler", vm_builtin_session_set_save_handler },
		{ "session_cache_limiter", vm_builtin_session_cache_limiter },
		{ "session_cache_expire",  vm_builtin_session_cache_expire  },
		{ "session_register_shutdown", vm_builtin_session_register_shutdown },
		{ "session_get_cookie_params", vm_builtin_session_get_cookie_params },
		{ "session_set_cookie_params", vm_builtin_session_set_cookie_params },
	};
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aFunc) ; n++ ){
		ph7_create_function(&(*pVm),aFunc[n].zName,aFunc[n].xFunc,0);
	}
	return VmSessInstallClasses(pVm);
}

/*
 * session.auto_start: php starts the session from its request startup, before
 * the script is compiled, and records no place it was started from -- which is
 * why its refusals for an active session then say "(session started
 * automatically)".
 */
PH7_PRIVATE void PH7_VmSessionAutoStart(ph7_vm *pVm)
{
	ph7_value sRes;
	if( !PH7_VmIniGetBool(pVm,"session.auto_start",0) || pVm->iSessStatus == VM_SESSION_ACTIVE ){
		return;
	}
	if( VmSessDisabled(pVm) ){
		return; /* php's request startup leaves a disabled module alone, silently */
	}
	/* No frame runs under php's request startup: what the start reports is
	 * `PHP Request Startup: ...` in `Unknown on line 0`. */
	pVm->bNoFrameLoc = 1;
	pVm->bReqStartup = 1;
	PH7_MemObjInit(pVm,&sRes);
	VmSessCall(pVm,"session_start",0,0,&sRes);
	PH7_MemObjRelease(&sRes);
	pVm->bReqStartup = 0;
	pVm->bNoFrameLoc = 0;
	SyBlobReset(&pVm->sSessStartFile);
	pVm->nSessStartLine = 0;
}

#endif /* PH7_DISABLE_DISK_IO */
#endif /* PH7_DISABLE_BUILTIN_FUNC */

#if defined(PH7_DISABLE_BUILTIN_FUNC) || defined(PH7_DISABLE_DISK_IO)
/* Tiny build: no sessions (builtin funcs / disk IO disabled) */
PH7_PRIVATE sxi32 PH7_VmInstallSession(ph7_vm *pVm){ (void)pVm; return SXRET_OK; }
PH7_PRIVATE void PH7_VmSessionShutdown(ph7_vm *pVm){ (void)pVm; }
PH7_PRIVATE void PH7_VmSessionAutoStart(ph7_vm *pVm){ (void)pVm; }
#endif

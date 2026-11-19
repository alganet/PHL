/**
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifdef PH7_ENABLE_LIBXML
#include "ph7int.h"
#include <math.h>   /* trunc: lexbor's An+B test (CssNthHolds) */
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <libxml/c14n.h>
#include <libxml/xmlsave.h>
#include <libxml/xpath.h>
#include <libxml/xpathInternals.h>
#include <libxml/xmlschemas.h>
#include <libxml/relaxng.h>
#include <libxml/valid.h>
#include <libxml/xinclude.h>
#include <libxml/uri.h>
#include <libxml/encoding.h>
#include <libxml/HTMLparser.h>
#include <libxml/HTMLtree.h>
#include <libxml/chvalid.h>

/* vm_dom_html5.c: the HTML5 tokenizer and tree constructor behind the two
 * `Dom\HTMLDocument` parsing producers. */
PH7_PRIVATE xmlDocPtr PH7_Html5Parse(SyMemBackend *pAlloc,const char *zSrc,int nSrc,
	int iFlags,const char *zEnc,
	void (*xErr)(void *,const char *,const char *,sxu32,sxu32,sxu32),void *pErrUser,
	int *pbQuirks);
PH7_PRIVATE xmlDocPtr PH7_Html5ParseFragment(SyMemBackend *pAlloc,const char *zSrc,int nSrc,
	const char *zCtxName,const char *zCtxHref,int bQuirks,xmlNodePtr *ppFloor);
PH7_PRIVATE void PH7_Html5RegisterIds(xmlDocPtr pDoc,xmlNodePtr pRoot);
/* `Dom\HTML_NO_DEFAULT_NS` is php's own bit, not one of libxml's, so there is
 * no libxml symbol to bind it to; vm_libxml.c states the same number. */
#define DOM_HTML_NO_DEFAULT_NS 2147483648LL
#define DOM_HTML5_NOIMPLIED  0x01
#define DOM_HTML5_NO_DEF_NS  0x02

/*
 * ext/dom on libxml2: the DOM classes, declared and bodied in C.
 *
 * Architecture (see also vm_libxml.c): DOMNode and its subclasses are native
 * classes (oo_native.c) whose methods ARE the C below.  Every instance holds
 * two slots -- $__res, a phl_domnode resource {phl_xmldoc*, xmlNodePtr}, and
 * $__doc, the owning DOMDocument wrapper.  There is no PHP layer left in the
 * node tree: what used to be a prelude class over ~30 global __dom_* thunks is
 * one C body per method, so the thunks stopped being globally visible names.
 *
 * Node identity: php guarantees $doc->documentElement === $doc->
 * documentElement.  Every wrap goes through DomWrap(), which keys a
 * per-document cache ($doc->__nodes) by the node POINTER, so the same
 * underlying node always yields the same object.  The entry is a BORROWED
 * pointer -- php's own shape, and the reason a wrapper can die at all: a
 * cache that took a reference kept every node object a program ever touched
 * until the document went, and with it the libxml node behind it.  So
 * DomWrap hands back an instance the CALLER OWNS, and DomNodeRelease drops
 * the entry.  (The old shape allocated a fresh phl_domnode on every
 * navigation step even when the cache then threw the result away; only a
 * genuine cache MISS allocates one now.)
 *
 * Tree surgery (append/insert/replace/remove) is done with manual pointer
 * splicing instead of xmlAddChild: xmlAddChild MERGES adjacent text nodes
 * and frees the merged-away node, which would dangle any PHP wrapper (and
 * violates DOM semantics, which php follows -- appendChild never merges).
 * Unlinked nodes are parked on the owning phl_xmldoc's orphan set so they
 * are freed with the document at VM reset/release.
 */

/* One native method body. Its receiver's node is DomThisNode(pCtx); apArg is
 * php's own argument list, already screened against the declared signature. */
#define DOM_METHOD(NAME) static int NAME(ph7_context *pCtx,int nArg,ph7_value **apArg)

/* The two slots every wrapper carries, and the document's identity cache. */
#define DOM_RES   "__res"
#define DOM_DOC   "__doc"
#define DOM_NODES "__nodes"
/* The base-class => user-class table registerNodeClass writes (defined here
 * because the document CLONE, far above it, carries the table across). */
#define DOM_NCLS  "__ncls"
/* The one `Dom\Implementation` a document hands out, made on the first read of
 * its `implementation` and kept: php answers the SAME object every time there,
 * where the 2004 `DOMDocument` mints a fresh one on each read. */
#define DOM_IMPL  "__impl"

/*
 * The DOCUMENT's own directives: php's seven boolean properties.  Their value is
 * the extension's own state and not a question about the tree, and php keeps no
 * property SLOT for any of them -- each is a read_property/write_property handler,
 * which is why php's `(array)` cast and `get_object_vars()` show a DOMDocument as
 * empty.  So the object carries ONE hidden integer here and the class declares the
 * seven as VIRTUAL names (PH7_MOD_VIRTUAL) that DomDocProp/DomSetDocProp answer.
 * Four of them are read by every parse and one by every refusal, and a clone of a
 * document carries the whole word across with the slot itself.
 */
#define DOM_DFLAGS "__dflags"
#define DOM_F_PRESERVE_WS    0x01
#define DOM_F_FORMAT_OUTPUT  0x02
#define DOM_F_VALIDATE       0x04
#define DOM_F_RESOLVE_EXT    0x08
#define DOM_F_SUBST_ENT      0x10
#define DOM_F_RECOVER        0x20
#define DOM_F_STRICT_ERR     0x40
/* Not a directive: the document's FAMILY. php 8.4 put a second class tree over
 * the same libxml nodes, and the two never meet -- `Dom\\Element` is not a
 * DOMElement in either direction, `Dom\\ProcessingInstruction` sits under
 * `Dom\\CharacterData` where the 2004 one sits under DOMNode, and
 * `Dom\\Document` is abstract with two final documents under it. Which tree a
 * node is wrapped in is a property of the DOCUMENT it belongs to, and of nothing
 * about the node, so the answer rides in the document's flag word beside the
 * parser directives -- carried by a clone with the slot, exactly as they are. */
#define DOM_F_MODERN         0x80
/* Not a directive either: WHICH of the two final documents under the abstract
 * `Dom\\Document` this one is. An HTML document refuses `createCDATASection`,
 * declares `standalone="yes"` where the XML one declares nothing, and answers
 * two writers the XML one does not -- so the serializers and the refusals ask
 * for it by name rather than inferring it from the class, which a clone would
 * not carry. Implies DOM_F_MODERN; there is no 2004 HTML document. */
#define DOM_F_HTML           0x100
/* php's defaults: nothing is validated, expanded, defaulted or recovered unless
 * the program asks, whitespace is kept, and a refusal is an exception. */
#define DOM_F_DEFAULT (DOM_F_PRESERVE_WS|DOM_F_STRICT_ERR)
static const struct { const char *zName; int iBit; } aDomDocFlag[] = {
	{ "preserveWhiteSpace",  DOM_F_PRESERVE_WS   },
	{ "formatOutput",        DOM_F_FORMAT_OUTPUT },
	{ "validateOnParse",     DOM_F_VALIDATE      },
	{ "resolveExternals",    DOM_F_RESOLVE_EXT   },
	{ "substituteEntities",  DOM_F_SUBST_ENT     },
	{ "recover",             DOM_F_RECOVER       },
	{ "strictErrorChecking", DOM_F_STRICT_ERR    }
};
/* Is this directive on for this document object? Answers false for anything that
 * is not one (a node's $__doc points at its own holder when it has no document). */
static int DomDocFlag(ph7_class_instance *pDoc,int iBit)
{
	return pDoc != 0 && (PH7_NativeAttrInt(pDoc,DOM_DFLAGS) & iBit) != 0;
}
/* The class a live view of THIS document's nodes is handed out as. One view, two
 * families: `$el->childNodes` is a DOMNodeList under a DOMDocument and a
 * `Dom\NodeList` under a `Dom\XMLDocument`, and the two are unrelated classes
 * over the same walk. */
static const char * DomCollClass(ph7_class_instance *pDoc,const char *zLegacy,
	const char *zModern)
{
	return DomDocFlag(pDoc,DOM_F_MODERN) ? zModern : zLegacy;
}
/* Is the RECEIVER a node of php 8.4's tree? Defined with the document property
 * readers below; declared here because the attribute API is one set of C bodies
 * serving both trees, and several of its answers differ only by family. */
static int DomThisModern(ph7_context *pCtx);
/* Which of the two XPath classes a diagnostic names; defined with the property
 * readers, declared here because the evaluator names it in one. */
static const char * DomXPathClassName(ph7_class_instance *pThis);

/*
 * php's DOMException carries the DOM level-2 error CODE beside its sentence --
 * `catch (DOMException $e) { if ($e->getCode() === DOM_NOT_FOUND_ERR) ... }` is
 * how a caller tells one refusal from another, and the sentence is only a
 * sentence.  Every throw below states its code; DOM_PHP_ERR (0) is php's own
 * "not a DOM error" and no refusal here uses it.
 */
#define DOM_ERR_INDEX_SIZE     1
#define DOM_ERR_HIERARCHY      3
#define DOM_ERR_WRONG_DOC      4
#define DOM_ERR_INVALID_CHAR   5
#define DOM_ERR_NO_MOD         7
#define DOM_ERR_NOT_FOUND      8
#define DOM_ERR_NOT_SUPPORTED  9
#define DOM_ERR_INUSE_ATTR    10
#define DOM_ERR_INVALID_STATE 11
#define DOM_ERR_SYNTAX        12
#define DOM_ERR_INVALID_MOD   13
#define DOM_ERR_NAMESPACE     14
/* The sentence php prints for each -- so a refusal that travels as a code can
 * be raised from one place. */
static const char * DomErrText(int iCode)
{
	switch( iCode ){
	case DOM_ERR_INDEX_SIZE:   return "Index Size Error";
	case DOM_ERR_HIERARCHY:    return "Hierarchy Request Error";
	case DOM_ERR_WRONG_DOC:    return "Wrong Document Error";
	case DOM_ERR_INVALID_CHAR: return "Invalid Character Error";
	case DOM_ERR_NO_MOD:       return "No Modification Allowed Error";
	case DOM_ERR_NOT_SUPPORTED: return "Not Supported Error";
	case DOM_ERR_INUSE_ATTR:   return "Inuse Attribute Error";
	case DOM_ERR_INVALID_STATE: return "Invalid State Error";
	case DOM_ERR_SYNTAX:       return "Syntax Error";
	case DOM_ERR_INVALID_MOD:  return "Invalid Modification Error";
	case DOM_ERR_NAMESPACE:    return "Namespace Error";
	default:                   return "Not Found Error";
	}
}
/* Forward: the refusal has to ask the receiver's document for its mode --
 * and check that what the slot holds IS a document. */
static ph7_class_instance * DomThisDoc(ph7_context *pCtx);
static phl_domnode * DomResOf(ph7_class_instance *pObj);
/*
 * A DOM refusal, in whichever of php's TWO modes the document is in.
 *
 * `$doc->strictErrorChecking` (true by default) decides whether a refusal is an
 * exception or a warning: with it off, php raises the SAME sentence as an
 * E_WARNING under the method's own name and the method answers instead of
 * unwinding. The two answers it gives are the two this file needs -- `false`
 * from a method that returns something, and NOTHING from one php declares
 * `void` -- so the mode is one call with the answer as its argument.
 *
 * The flag is document state rather than tree state: it survives a `loadXML()`
 * onto the same object, and a clone carries it. It is read off the RECEIVER's
 * document -- the argument's own is not consulted even when the refusal is
 * about that argument -- with exactly one exception, `adoptNode`, which reads
 * the argument's and is passed it explicitly.
 *
 * And not every refusal consults it at all: php passes a hardcoded "strict" at
 * `setAttribute` and `toggleAttribute`, which throw whatever the flag says.
 * Those call DomThrowAlways.
 */
#define DOM_REFUSE_FALSE 0   /* the method answers false */
#define DOM_REFUSE_VOID  1   /* the method answers nothing (php declares it void) */
/*
 * A refusal made while the PROPERTY hook is running.
 *
 * The readers and writers below are shared: the same body answers `$el->tagName`
 * and the debug walk, and under the hook it runs on a scratch context inside the
 * member opcode. A throw raised there would run the enclosing catch mid-access,
 * before the opcode has settled its stack -- which is why PH7_NativePropCtx has
 * a refusal channel of its own. Answers 1 when the refusal was RECORDED (the
 * opcode raises it where the access lands) and 0 when the caller must throw the
 * ordinary way, which is every call made from a method body.
 */
static int DomPropRefuse(ph7_context *pCtx,const char *zClass,sxi32 iCode,const char *zMsg)
{
	PH7_NativePropCtx *pProp = pCtx ? pCtx->pPropCtx : 0;
	if( pProp == 0 ){
		return 0;
	}
	pProp->bAnswered = 1;
	pProp->zThrowClass = zClass;
	pProp->iThrowCode = iCode;
	SyBufferFormat(pProp->zThrowMsg,sizeof(pProp->zThrowMsg),"%s",zMsg);
	return 1;
}
/* The same, for a refusal whose message is formatted. */
static sxi32 DomPropThrow(ph7_context *pCtx,const char *zClass,sxi32 iCode,
	const char *zFormat,...)
{
	SyBlob sMsg;
	va_list ap;
	sxi32 rc;
	SyBlobInit(&sMsg,&pCtx->pVm->sAllocator);
	va_start(ap,zFormat);
	SyBlobFormatAp(&sMsg,zFormat,ap);
	va_end(ap);
	SyBlobNullAppend(&sMsg);
	if( DomPropRefuse(pCtx,zClass,iCode,(const char *)SyBlobData(&sMsg)) ){
		rc = PH7_OK;
	}else{
		rc = PH7_VmThrowExceptionCode(pCtx,zClass,iCode,"%s",(const char *)SyBlobData(&sMsg));
	}
	SyBlobRelease(&sMsg);
	return rc;
}
static int DomThrowAlways(ph7_context *pCtx,int iCode)
{
	if( DomPropRefuse(pCtx,"DOMException",(sxi32)iCode,DomErrText(iCode)) ){
		return PH7_OK;
	}
	return PH7_VmThrowExceptionCode(pCtx,"DOMException",(sxi32)iCode,"%s",DomErrText(iCode));
}
/* The same for a refusal that carries its OWN sentence rather than the level-2
 * table's -- php 8.4's document-child rules, whose four messages are prose and
 * not one of the eleven codes' names. Like DomThrowAlways it ignores
 * strictErrorChecking, which the namespaced documents do not have. */
static int DomThrowSentence(ph7_context *pCtx,int iCode,const char *zMsg)
{
	if( DomPropRefuse(pCtx,"DOMException",(sxi32)iCode,zMsg) ){
		return PH7_OK;
	}
	return PH7_VmThrowExceptionCode(pCtx,"DOMException",(sxi32)iCode,"%s",zMsg);
}
static int DomThrowFor(ph7_context *pCtx,ph7_class_instance *pDoc,int iCode,int iAnswer)
{
	/* Only a DOCUMENT carries the flag: a constructed ownerless node's $__doc
	 * slot points at its own holder object, and php is always strict there --
	 * there is no document to have said otherwise. */
	phl_domnode *pDocNd = pDoc ? DomResOf(pDoc) : 0;
	xmlNodePtr pDocNode = pDocNd ? (xmlNodePtr)pDocNd->pNode : 0;
	if( pDocNode
	 && (pDocNode->type != XML_DOCUMENT_NODE && pDocNode->type != XML_HTML_DOCUMENT_NODE) ){
		pDoc = 0;
	}
	if( pDoc && !DomDocFlag(pDoc,DOM_F_STRICT_ERR) ){
		/* The context prints php's own `Class::method(): ` in front of it. */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,DomErrText(iCode));
		if( iAnswer == DOM_REFUSE_FALSE ){
			ph7_result_bool(pCtx,0);
		}
		return PH7_OK;
	}
	return DomThrowAlways(pCtx,iCode);
}
static int DomThrow(ph7_context *pCtx,int iCode)
{
	return DomThrowFor(pCtx,DomThisDoc(pCtx),iCode,DOM_REFUSE_FALSE);
}
static int DomThrowVoid(ph7_context *pCtx,int iCode)
{
	return DomThrowFor(pCtx,DomThisDoc(pCtx),iCode,DOM_REFUSE_VOID);
}
/*
 * A SENTENCE refusal that still consults the receiver document's strictness.
 * The level-2 codes carry a fixed text DomErrText owns, but a few of php's
 * refusals state a sentence of their own and are still governed by
 * `strictErrorChecking`: `A document may only contain one document type` is a
 * Hierarchy DOMException under the default and a warning plus `false` once the
 * flag is off -- measured on both faces.
 */
static int DomThrowSentenceFor(ph7_context *pCtx,ph7_class_instance *pDoc,int iCode,
	const char *zMsg)
{
	phl_domnode *pDocNd = pDoc ? DomResOf(pDoc) : 0;
	xmlNodePtr pDocNode = pDocNd ? (xmlNodePtr)pDocNd->pNode : 0;
	if( pDocNode
	 && (pDocNode->type != XML_DOCUMENT_NODE && pDocNode->type != XML_HTML_DOCUMENT_NODE) ){
		pDoc = 0;
	}
	if( pDoc && !DomDocFlag(pDoc,DOM_F_STRICT_ERR) ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,zMsg);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	return DomThrowSentence(pCtx,iCode,zMsg);
}
/* Property names are byte-exact in php, and every name that reaches here is
 * NUL-terminated (ph7_value_to_string null-appends). */
static int DomNameIs(const char *zName,const char *zWant)
{
	sxu32 n = (sxu32)SyStrlen(zWant);
	return SyStrlen(zName) == n && SyStrncmp(zName,zWant,n) == 0;
}
/* ...and the ONE name the DOM matches case-insensitively: insertAdjacent*'s
 * `$where` word ("BeforeBegin" works), php's zend_string_equals_literal_ci. */
static int DomNameIsCi(const char *zName,const char *zWant)
{
	sxu32 n = (sxu32)SyStrlen(zWant);
	return SyStrlen(zName) == n && SyStrnicmp(zName,zWant,n) == 0;
}
/* The handle behind an instance's $__res, or NULL for anything else. */
static phl_domnode * DomResOf(ph7_class_instance *pObj)
{
	ph7_value *pVal = pObj ? PH7_NativeAttr(pObj,DOM_RES) : 0;
	if( pVal == 0 || (pVal->iFlags & MEMOBJ_RES) == 0 ){
		return 0;
	}
	return (phl_domnode *)pVal->x.pOther;
}
/* The receiver of a native method, and the two things every body wants from it. */
static phl_domnode * DomThisNode(ph7_context *pCtx)
{
	return DomResOf(PH7_ContextThis(pCtx));
}
static ph7_class_instance * DomThisDoc(ph7_context *pCtx)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	return pThis ? PH7_NativeAttrObj(pThis,DOM_DOC) : 0;
}
/* A fresh handle onto one node of pShell's tree. Freed with the VM allocator. */
static phl_domnode * DomNewRes(ph7_vm *pVm,phl_xmldoc *pShell,void *pNode)
{
	phl_domnode *pWrap = (phl_domnode *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(phl_domnode));
	if( pWrap ){
		pWrap->pShell = pShell;
		pWrap->pNode = pNode;
	}
	return pWrap;
}
/* Store a handle in an instance's $__res slot. */
static void DomSetRes(ph7_vm *pVm,ph7_class_instance *pObj,phl_domnode *pRes)
{
	ph7_value sVal;
	PH7_MemObjInit(&(*pVm),&sVal);
	sVal.x.pOther = pRes;
	sVal.iFlags = MEMOBJ_RES;
	PH7_NativeSetProp(&(*pVm),pObj,DOM_RES,sizeof(DOM_RES)-1,&sVal);
	/* A handle that IS the document names this object as the tree's document
	 * wrapper, so anything holding only the SHELL -- ext/simplexml's
	 * dom_import_simplexml() -- can reach the cache the identity rule lives in.
	 * Borrowed: DomDocRelease clears it when the object goes. */
	if( pRes && pRes->pShell && pRes->pNode
	 && (((xmlNodePtr)pRes->pNode)->type == XML_DOCUMENT_NODE
	  || ((xmlNodePtr)pRes->pNode)->type == XML_HTML_DOCUMENT_NODE) ){
		pRes->pShell->pDocObj = (void *)pObj;
		/* A document of php 8.4's tree latches the whole tree into it for
		 * ext/simplexml's import doors, and outlives this object: the latch is
		 * the TREE's, so a `Dom\XMLDocument` that has since gone still makes
		 * `dom_import_simplexml()` refuse. The 2004 document latches nothing --
		 * it is the family you get when nobody chose one. */
		if( DomDocFlag(pObj,DOM_F_MODERN) ){
			pRes->pShell->iSxFamily = 2;
		}
	}
}
/* ph7_class::xRelease for DOMDocument: forget a document object its tree still
 * points at. Not a __destruct -- php declares none. */
static void DomDocRelease(ph7_vm *pVm,ph7_class_instance *pThis)
{
	ph7_value *pVal = PH7_NativeAttr(pThis,DOM_RES);
	phl_domnode *pNd = pVal && (pVal->iFlags & MEMOBJ_RES)
		? (phl_domnode *)pVal->x.pOther : 0;
	(void)pVm;
	if( pNd && pNd->pShell && pNd->pShell->pDocObj == (void *)pThis ){
		pNd->pShell->pDocObj = 0;
	}
}
/*
 * The document's identity cache, materialized and separated from any copy that
 * shares it. Same three moves a native class always needs to own an array slot
 * (WeakMap's WmStore is the other one).
 */
static ph7_hashmap * DomCache(ph7_vm *pVm,ph7_class_instance *pDoc)
{
	ph7_value *pSlot = pDoc ? PH7_NativeAttr(pDoc,DOM_NODES) : 0;
	if( pSlot == 0 ){
		return 0;
	}
	if( (pSlot->iFlags & MEMOBJ_HASHMAP) == 0 ){
		if( PH7_MemObjToHashmap(pSlot) != SXRET_OK ){
			return 0;
		}
	}
	return PH7_HashmapCowSeparate(&(*pVm),pSlot);
}
/* Is this node an element in the HTML namespace? Defined with the namespaced
 * element's readers below, where the same question decides `name=` keying. */
static int DomNodeIsHtmlNs(xmlNodePtr pNode);
/*
 * A `<template>` element's content is NOT its children.
 *
 * php's HTML parser parks what it parsed between the tags in a DOCUMENT
 * FRAGMENT of the element's own and leaves the element childless, and both
 * halves of that split are observable from PHP: the parsed content is
 * invisible to `childNodes`, `firstChild`, `hasChildNodes()` and
 * `textContent` and VISIBLE to `saveHtml`, to `saveXml` and to `innerHTML`,
 * while a child a program APPENDS is the mirror image -- counted by the
 * accessors and written by neither writer. No rule that hides or shows ONE
 * child list answers both faces, so the split itself is the answer, and the
 * rest follows from it: `getElementsByTagName('template')` does not reach a
 * template nested inside another's content, and `cloneNode(true)` answers an
 * empty one because a fragment is not a child to copy.
 *
 * The fragment hangs off the element's `psvi`, which libxml reserves for
 * schema information nothing here produces and which `xmlCopyNode` leaves
 * behind -- that is what makes the clone empty for free. Ownership is the
 * document's (`phl_xmldoc::aTemplates`): the fragment is linked into no tree,
 * so `xmlFreeDoc` would never reach it.
 *
 * Only the NAMESPACED tree has them. A `<template>` the 2004 `loadHTML()`
 * parsed carries no namespace, php's html-namespace test fails on it, and its
 * content stays its children at every door there.
 *
 * A template that has NO fragment -- one a program built, or one an XML parse
 * produced in the xhtml namespace -- writes nothing at either writer even when
 * it has children, and that is measured, not assumed: php reads the fragment
 * and writes what it finds, which is nothing. `innerHTML` is the one door that
 * falls back to the child list, and minting a fragment is what `innerHTML =`
 * does, so neither writer may mint one on the way past.
 */
static int DomIsTemplate(xmlNodePtr pNode)
{
	return pNode != 0 && pNode->type == XML_ELEMENT_NODE
		&& DomNodeIsHtmlNs(pNode)
		&& xmlStrEqual(pNode->name,(const xmlChar *)"template");
}
/* The content fragment of a template, or 0 when it has none. */
static xmlNodePtr DomTemplateContent(xmlNodePtr pNode)
{
	return DomIsTemplate(pNode) ? (xmlNodePtr)pNode->psvi : 0;
}
/* The content fragment of a template, minted and registered on first ask.
 * Only `innerHTML =` mints one; see the note above. */
static xmlNodePtr DomTemplateEnsure(phl_xmldoc *pShell,xmlNodePtr pNode)
{
	phl_domtpl sEnt;
	xmlNodePtr pFrag = DomTemplateContent(pNode);
	if( pFrag || pShell == 0 || !DomIsTemplate(pNode) ){
		return pFrag;
	}
	pFrag = xmlNewDocFragment(pNode->doc);
	if( pFrag == 0 ){
		return 0;
	}
	/* Parented on the template, so a namespace search from inside the content
	 * still climbs out to the document, and unreachable from it: the element's
	 * own child list never names the fragment. */
	pFrag->parent = pNode;
	sEnt.pTpl = (void *)pNode;
	sEnt.pFrag = (void *)pFrag;
	if( SySetPut(&pShell->aTemplates,(const void *)&sEnt) != SXRET_OK ){
		xmlFreeNode(pFrag);
		return 0;
	}
	pNode->psvi = (void *)pFrag;
	return pFrag;
}
/* Move what the parser built inside every template of a freshly parsed tree
 * into that template's own fragment. Depth first: a template's content can
 * hold one of its own, and the inner one has to be emptied while it is still
 * reachable through the child list the outer one is about to give up. */
static void DomTemplateHarvest(phl_xmldoc *pShell,xmlNodePtr pNode)
{
	xmlNodePtr pKid;
	if( pNode == 0 ){
		return;
	}
	for( pKid = pNode->children ; pKid ; pKid = pKid->next ){
		DomTemplateHarvest(pShell,pKid);
	}
	if( DomIsTemplate(pNode) && pNode->children ){
		xmlNodePtr pFrag = DomTemplateEnsure(pShell,pNode);
		xmlNodePtr pCur;
		if( pFrag == 0 ){
			return;
		}
		pFrag->children = pNode->children;
		pFrag->last = pNode->last;
		pNode->children = pNode->last = 0;
		for( pCur = pFrag->children ; pCur ; pCur = pCur->next ){
			pCur->parent = pFrag;
		}
	}
}
/* One template whose own child list was taken off for the duration of a dump,
 * and where to put it back. */
typedef struct dom_tpl_park dom_tpl_park;
struct dom_tpl_park {
	xmlNodePtr pTpl;
	xmlNodePtr pFirst;
	xmlNodePtr pLast;
};
typedef struct dom_tpl_swap dom_tpl_swap;
struct dom_tpl_swap {
	dom_tpl_park *aPark;
	int nPark;
	int nAlloc;
	int bFail;
};
/* libxml's writer walks `children`, so the content has to stand there for the
 * length of the dump: every template under the node being written gives up its
 * own children and takes its fragment's, re-parented so a namespace search
 * from inside still climbs to the element it was written under. Descends into
 * the fragment as well as into the child list, because that is where a nested
 * template is. */
static void DomTemplateParkIn(dom_tpl_swap *pSwap,xmlNodePtr pNode)
{
	xmlNodePtr pKid,pFrag;
	if( pNode == 0 || pSwap->bFail ){
		return;
	}
	if( DomIsTemplate(pNode) ){
		dom_tpl_park sPark;
		pFrag = DomTemplateContent(pNode);
		if( pSwap->nPark == pSwap->nAlloc ){
			int nNew = pSwap->nAlloc ? pSwap->nAlloc * 2 : 8;
			dom_tpl_park *aNew = (dom_tpl_park *)xmlRealloc(pSwap->aPark,
				(size_t)nNew * sizeof(dom_tpl_park));
			if( aNew == 0 ){
				pSwap->bFail = 1;
				return;
			}
			pSwap->aPark = aNew;
			pSwap->nAlloc = nNew;
		}
		sPark.pTpl = pNode;
		sPark.pFirst = pNode->children;
		sPark.pLast = pNode->last;
		pSwap->aPark[pSwap->nPark++] = sPark;
		pNode->children = pFrag ? pFrag->children : 0;
		pNode->last = pFrag ? pFrag->last : 0;
		for( pKid = pNode->children ; pKid ; pKid = pKid->next ){
			pKid->parent = pNode;
		}
	}
	for( pKid = pNode->children ; pKid ; pKid = pKid->next ){
		DomTemplateParkIn(pSwap,pKid);
	}
	pFrag = DomTemplateContent(pNode);
	if( pFrag && pFrag->children != pNode->children ){
		for( pKid = pFrag->children ; pKid ; pKid = pKid->next ){
			DomTemplateParkIn(pSwap,pKid);
		}
	}
}
/* Put every parked child list back and re-parent the content on its fragment.
 * Last in first out, so a template parked inside another's content is restored
 * before the list holding it moves. */
static void DomTemplateParkOut(dom_tpl_swap *pSwap)
{
	int n;
	for( n = pSwap->nPark - 1 ; n >= 0 ; --n ){
		xmlNodePtr pTpl = pSwap->aPark[n].pTpl;
		xmlNodePtr pFrag = DomTemplateContent(pTpl);
		xmlNodePtr pKid;
		if( pFrag ){
			pFrag->children = pTpl->children;
			pFrag->last = pTpl->last;
			for( pKid = pFrag->children ; pKid ; pKid = pKid->next ){
				pKid->parent = pFrag;
			}
		}
		pTpl->children = pSwap->aPark[n].pFirst;
		pTpl->last = pSwap->aPark[n].pLast;
		for( pKid = pTpl->children ; pKid ; pKid = pKid->next ){
			pKid->parent = pTpl;
		}
	}
	if( pSwap->aPark ){
		xmlFree(pSwap->aPark);
	}
}
/* php's class for a node. Anything else is a plain DOMNode, as before.
 *
 * The node itself is the argument and not just its type, because php's
 * namespaced tree has one class whose name is not a function of the type at
 * all: an ELEMENT in the HTML namespace is a `Dom\HTMLElement` and any other
 * element is a `Dom\Element`. That is a question about the node's NAMESPACE
 * and about nothing else -- not about the document it sits in, so an
 * `xmlns="http://www.w3.org/1999/xhtml"` root parsed into a `Dom\XMLDocument`
 * is an HTML element too, and a `<circle>` in the SVG namespace inside an HTML
 * document is not. The 2004 tree has no such class and asks nothing.
 */
static const char * DomClassOfKind(int bModern,xmlNodePtr pNode)
{
	int iKind = pNode ? (int)pNode->type : 0;
	if( bModern ){
		if( iKind == XML_ELEMENT_NODE && DomNodeIsHtmlNs(pNode) ){
			return "Dom\\HTMLElement";
		}
		/* php's namespaced tree. Its CDATA section is spelled with both letters
		 * capitalised where the 2004 name is not, and an ELEMENT declaration is
		 * an entity here for the same reason it is there. */
		switch( iKind ){
		case XML_ELEMENT_NODE:       return "Dom\\Element";
		case XML_ATTRIBUTE_NODE:     return "Dom\\Attr";
		case XML_TEXT_NODE:          return "Dom\\Text";
		case XML_CDATA_SECTION_NODE: return "Dom\\CDATASection";
		case XML_COMMENT_NODE:       return "Dom\\Comment";
		case XML_PI_NODE:            return "Dom\\ProcessingInstruction";
		case XML_DOCUMENT_FRAG_NODE: return "Dom\\DocumentFragment";
		case XML_ENTITY_REF_NODE:    return "Dom\\EntityReference";
		case XML_DTD_NODE:
		case XML_DOCUMENT_TYPE_NODE: return "Dom\\DocumentType";
		case XML_ENTITY_DECL:
		case XML_ELEMENT_DECL:       return "Dom\\Entity";
		case XML_NOTATION_NODE:      return "Dom\\Notation";
		default:                     return "Dom\\Node";
		}
	}
	switch( iKind ){
	case XML_ELEMENT_NODE:       return "DOMElement";
	case XML_ATTRIBUTE_NODE:     return "DOMAttr";
	case XML_TEXT_NODE:          return "DOMText";
	case XML_CDATA_SECTION_NODE: return "DOMCdataSection";
	case XML_COMMENT_NODE:       return "DOMComment";
	case XML_PI_NODE:            return "DOMProcessingInstruction";
	case XML_DOCUMENT_FRAG_NODE: return "DOMDocumentFragment";
	case XML_ENTITY_REF_NODE:    return "DOMEntityReference";
	case XML_DTD_NODE:
	case XML_DOCUMENT_TYPE_NODE: return "DOMDocumentType";
	/* php has one class for the whole declaration half of a DTD and hands an
	 * ELEMENT declaration the entity's, which is the class a `$doctype->
	 * childNodes` walk meets. DOMEntity's own readers ask the node's real
	 * type before touching a field, so an element declaration answers null
	 * from each of them rather than reading an xmlElement as an xmlEntity. */
	case XML_ENTITY_DECL:
	case XML_ELEMENT_DECL:       return "DOMEntity";
	case XML_NOTATION_NODE:      return "DOMNotation";
	default:                     return "DOMNode";
	}
}
/*
 * The nodeType php reports, which is not always libxml's own.
 *
 * The two numberings were built to agree -- a text node is 3 in both -- but
 * libxml parses a DOCTYPE into an XML_DTD_NODE (14) where the DOM's number for
 * one is DOCUMENT_TYPE_NODE (10), and php reports the DOM's.  So
 * `$n->nodeType === XML_DOCUMENT_TYPE_NODE` -- the way a walk tells the doctype
 * from an element without a `get_class` -- was FALSE here for every document
 * carrying one.
 */
static int DomNodeTypeOf(xmlNodePtr pNode)
{
	if( pNode == 0 ){
		return 0;
	}
	return pNode->type == XML_DTD_NODE ? (int)XML_DOCUMENT_TYPE_NODE : (int)pNode->type;
}
/* Defined with registerNodeClass below, which is the only thing that makes the
 * answer anything other than DomClassOfKind's. */
static const char * DomWrapClassName(ph7_vm *pVm,ph7_class_instance *pDoc,xmlNodePtr pNode,
	int bModern,SyBlob *pOut);
/* Defined with the namespaced document's readers below: is the receiver's
 * document one of php 8.4's tree? Two of the shared readers answer differently
 * there. */
static int DomThisModern(ph7_context *pCtx);
/* Defined with the teardown machinery below: every wrap marks its node HELD. */
static void DomNodeMarkHeld(xmlNodePtr pNode,ph7_class_instance *pObj);
/* Defined with the namespace writers below: a declaration onto doc->oldNs. */
static void DomNsPark(xmlNodePtr pOwner,xmlNsPtr pNs);
static xmlNsPtr DomNsAttrStandIn(phl_xmldoc *pShell,xmlNodePtr pNode);
/*
 * The wrapper object for one node of pDoc's tree -- the same one every time,
 * which is what makes `$doc->documentElement === $doc->documentElement` true.
 *
 * OWNED: the caller holds a reference and gives it back. A caller that hands
 * the node to PHP goes through DomResultOwned; one that stores it takes its own
 * reference (PH7_NativeSetAttrObj, ph7_array_add_elem) and then unrefs.
 */
static ph7_class_instance * DomWrapAs(ph7_vm *pVm,ph7_class_instance *pDoc,
	phl_xmldoc *pShell,xmlNodePtr pNode,int bModern)
{
	ph7_hashmap *pCache;
	ph7_hashmap_node *pEntry = 0;
	ph7_class_instance *pObj;
	ph7_class *pClass;
	phl_domnode *pRes;
	const char *zClass;
	ph7_value sKey,sVal;
	SyBlob sName;
	if( pNode == 0 || pDoc == 0 ){
		return 0;
	}
	if( pNode->type == XML_DOCUMENT_NODE || pNode->type == XML_HTML_DOCUMENT_NODE ){
		/* The document is its own wrapper: php answers the SAME DOMDocument. */
		pDoc->iRef++;
		return pDoc;
	}
	pCache = DomCache(&(*pVm),pDoc);
	if( pCache == 0 ){
		return 0;
	}
	PH7_MemObjInitFromInt(&(*pVm),&sKey,(sxi64)(sxuptr)pNode);
	if( PH7_HashmapLookup(pCache,&sKey,&pEntry) == SXRET_OK && pEntry ){
		ph7_value *pHit = HashmapExtractNodeValue(pEntry);
		if( pHit && (pHit->iFlags & MEMOBJ_INT) ){
			ph7_class_instance *pLive = (ph7_class_instance *)(sxuptr)pHit->x.iVal;
			PH7_MemObjRelease(&sKey);
			pLive->iRef++;
			return pLive;
		}
	}
	/* php's class for the kind, unless this document has REGISTERED another
	 * one for it (registerNodeClass). The name may live in sName's buffer, so
	 * the blob outlives the lookup. */
	SyBlobInit(&sName,&pVm->sAllocator);
	zClass = DomWrapClassName(&(*pVm),pDoc,pNode,bModern,&sName);
	pClass = PH7_VmExtractClass(&(*pVm),zClass,(sxu32)SyStrlen(zClass),FALSE,0);
	SyBlobRelease(&sName);
	pObj = pClass ? PH7_NewClassInstance(&(*pVm),pClass) : 0;
	pRes = pObj ? DomNewRes(&(*pVm),pShell,pNode) : 0;
	if( pRes == 0 ){
		if( pObj ){
			PH7_ClassInstanceUnref(pObj);
		}
		PH7_MemObjRelease(&sKey);
		return 0;
	}
	DomSetRes(&(*pVm),pObj,pRes);
	PH7_NativeSetAttrObj(&(*pVm),pObj,DOM_DOC,pDoc);
	DomNodeMarkHeld(pNode,pObj);
	/* The entry is the POINTER and no reference (an xmlNs handle, which shares
	 * this table, is a MEMOBJ_RES: the two never key the same address). The
	 * object's own release takes the entry back out. */
	PH7_MemObjInitFromInt(&(*pVm),&sVal,(sxi64)(sxuptr)pObj);
	PH7_HashmapInsert(pCache,&sKey,&sVal);
	PH7_MemObjRelease(&sKey);
	return pObj;                             /* the constructor's reference: the caller's */
}
/* The same, in the document's own family -- which is every caller inside a
 * node's own tree. */
static ph7_class_instance * DomWrap(ph7_vm *pVm,ph7_class_instance *pDoc,
	phl_xmldoc *pShell,xmlNodePtr pNode)
{
	return DomWrapAs(&(*pVm),pDoc,pShell,pNode,DomDocFlag(pDoc,DOM_F_MODERN));
}
/*
 * The wrapper for one node of a tree whose DOCUMENT OBJECT the caller does not
 * have -- ext/simplexml's `dom_import_simplexml()`, which holds a shell and a
 * node and nothing else.
 *
 * The identity rule (`$doc->documentElement === $doc->documentElement`) lives
 * in a cache keyed on the document object, so a tree that has none yet gets one
 * built here and remembered on the shell; a tree that came from a DOMDocument
 * already names it, which is what makes an import back out of a SimpleXML made
 * from that document answer the document's own nodes. OWNED, like DomWrap's.
 */
PH7_PRIVATE ph7_class_instance * PH7_DomWrapForeign(ph7_vm *pVm,phl_xmldoc *pShell,void *pNode,
	int bModern)
{
	ph7_class_instance *pDoc;
	if( pShell == 0 || pShell->pDoc == 0 ){
		return 0;
	}
	pDoc = (ph7_class_instance *)pShell->pDocObj;
	if( pDoc == 0 ){
		/* php's modern door mints `Dom\XMLDocument` even for a tree the 2004
		 * loaders could have parsed: the family is the DOOR's, and the
		 * namespaced producers are not the only way into that tree after all. */
		const char *zDoc = bModern ? "Dom\\XMLDocument" : "DOMDocument";
		ph7_class *pClass = PH7_VmExtractClass(&(*pVm),zDoc,(sxu32)SyStrlen(zDoc),FALSE,0);
		phl_domnode *pRes;
		pDoc = pClass ? PH7_NewClassInstance(&(*pVm),pClass) : 0;
		pRes = pDoc ? DomNewRes(&(*pVm),pShell,pShell->pDoc) : 0;
		if( pRes == 0 ){
			if( pDoc ){
				PH7_ClassInstanceUnref(pDoc);
			}
			return 0;
		}
		PH7_NativeSetAttrInt(&(*pVm),pDoc,DOM_DFLAGS,
			bModern ? (DOM_F_DEFAULT|DOM_F_MODERN) : DOM_F_DEFAULT);
		DomSetRes(&(*pVm),pDoc,pRes);          /* ...which records pShell->pDocObj */
		PH7_NativeSetAttrObj(&(*pVm),pDoc,DOM_DOC,pDoc);
	}
	return DomWrapAs(&(*pVm),pDoc,pShell,(xmlNodePtr)pNode,bModern);
}
/* Answer a borrowed instance (or NULL) from a native method. */
static int DomResultWrap(ph7_context *pCtx,ph7_class_instance *pObj)
{
	ph7_value sRes;
	if( pObj == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	PH7_MemObjInit(pCtx->pVm,&sRes);
	sRes.x.pOther = pObj;
	sRes.iFlags = MEMOBJ_OBJ;
	ph7_result_value(pCtx,&sRes);   /* takes its own reference */
	return PH7_OK;
}
/* The same, for an instance the caller OWNS: the result takes its own
 * reference and this one goes back. */
static int DomResultOwned(ph7_context *pCtx,ph7_class_instance *pObj)
{
	int rc = DomResultWrap(pCtx,pObj);
	if( pObj ){
		PH7_ClassInstanceUnref(pObj);
	}
	return rc;
}
/* The common tail: wrap a node of the RECEIVER's document and answer it. */
static int DomResultNodeOf(ph7_context *pCtx,phl_domnode *pNd,xmlNodePtr pNode)
{
	if( pNd == 0 || pNode == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	return DomResultOwned(pCtx,DomWrap(pCtx->pVm,DomThisDoc(pCtx),pNd->pShell,pNode));
}
/* The phl_domnode behind a DOMNode-typed ARGUMENT (already screened by ZPP). */
static phl_domnode * DomObjArg(ph7_value *pVal)
{
	if( pVal == 0 || (pVal->iFlags & MEMOBJ_OBJ) == 0 ){
		return 0;
	}
	return DomResOf((ph7_class_instance *)pVal->x.pOther);
}
/* ...and the DOCUMENT object it belongs to, which is where its wrapper is
 * cached and what its `ownerDocument` answers. */
static ph7_class_instance * DomObjArgDoc(ph7_value *pVal)
{
	if( pVal == 0 || (pVal->iFlags & MEMOBJ_OBJ) == 0 ){
		return 0;
	}
	return PH7_NativeAttrObj((ph7_class_instance *)pVal->x.pOther,DOM_DOC);
}
/* The slot a DOMNameSpaceNode carries beside its own two: the element that
 * MAKES the declaration, which is php's parentNode for one. */
#define DOM_NS_OWNER "__owner"

/* The element a DOMNameSpaceNode argument was found on, or NULL for anything
 * else -- the slot exists on that class alone. */
static phl_domnode * DomNsNodeOwner(ph7_value *pVal)
{
	ph7_class_instance *pObj;
	if( pVal == 0 || (pVal->iFlags & MEMOBJ_OBJ) == 0 ){
		return 0;
	}
	pObj = (ph7_class_instance *)pVal->x.pOther;
	return DomResOf(PH7_NativeAttrObj(pObj,DOM_NS_OWNER));
}
/* Orphan bookkeeping: nodes not linked into their tree but still owned */
static void DomOrphanAdd(phl_xmldoc *pShell,xmlNodePtr pNode)
{
	xmlNodePtr *apOrphan = (xmlNodePtr *)SySetBasePtr(&pShell->aOrphans);
	sxu32 n;
	for( n = 0 ; n < SySetUsed(&pShell->aOrphans) ; ++n ){
		if( apOrphan[n] == pNode ){
			return;
		}
	}
	SySetPut(&pShell->aOrphans,(const void *)&pNode);
}
static void DomOrphanRemove(phl_xmldoc *pShell,xmlNodePtr pNode)
{
	xmlNodePtr *apOrphan = (xmlNodePtr *)SySetBasePtr(&pShell->aOrphans);
	sxu32 n,nUsed = SySetUsed(&pShell->aOrphans);
	for( n = 0 ; n < nUsed ; ++n ){
		if( apOrphan[n] == pNode ){
			apOrphan[n] = apOrphan[nUsed-1];
			SySetTruncate(&pShell->aOrphans,nUsed-1);
			return;
		}
	}
}
/* Detach a node from wherever it is (tree or orphan set) prior to linking */
static void DomDetach(phl_xmldoc *pShell,xmlNodePtr pNode)
{
	if( pNode->parent ){
		xmlUnlinkNode(pNode);
	}else{
		DomOrphanRemove(pShell,pNode);
	}
}
/*
 * Mark a node as HELD by one wrapper, in libxml's own per-node binding slot --
 * where php keeps its object too.
 *
 * That slot, and not the identity cache, is what a free walk asks: the cycle
 * collector may reach a document before its nodes, and the cache is gone by
 * then. A synthesized NOTATION stand-in is the exception -- its `_private`
 * already carries the declaration it stands for, which is how a second lookup
 * finds the same stand-in (DomNotationNode) -- and nothing frees one of those
 * anyway.
 */
static void DomNodeMarkHeld(xmlNodePtr pNode,ph7_class_instance *pObj)
{
	if( pNode->type != XML_NOTATION_NODE ){
		pNode->_private = (void *)pObj;
	}
}
/* ...and is this node still that wrapper's? A notation stand-in always is. */
static int DomNodeHeldBy(xmlNodePtr pNode,ph7_class_instance *pThis)
{
	return pNode->type == XML_NOTATION_NODE || pNode->_private == (void *)pThis;
}
/* The cache entry under one pointer -- a node's wrapper (MEMOBJ_INT) or an
 * xmlNs handle (MEMOBJ_RES) -- or NULL when nothing holds it. */
static ph7_value * DomCacheHit(ph7_vm *pVm,ph7_hashmap *pCache,const void *pKey)
{
	ph7_hashmap_node *pEntry = 0;
	ph7_value sKey,*pHit = 0;
	if( pCache == 0 || pKey == 0 ){
		return 0;
	}
	PH7_MemObjInitFromInt(&(*pVm),&sKey,(sxi64)(sxuptr)pKey);
	if( PH7_HashmapLookup(pCache,&sKey,&pEntry) == SXRET_OK && pEntry ){
		pHit = HashmapExtractNodeValue(pEntry);
	}
	PH7_MemObjRelease(&sKey);
	return pHit;
}
/*
 * The node kinds a detached-node free may take. Everything else -- a DTD, the
 * declaration nodes inside one, the synthesized notation stand-ins vm_libxml.c
 * frees its own way -- stays with the document: xmlFreeNode would read an
 * xmlEntity's fields as a node's, and none of them is ever what a program
 * drops in a loop.
 */
static int DomNodeIsFreeable(xmlNodePtr pNode)
{
	switch( pNode->type ){
	case XML_ELEMENT_NODE:
	case XML_ATTRIBUTE_NODE:
	case XML_TEXT_NODE:
	case XML_CDATA_SECTION_NODE:
	case XML_COMMENT_NODE:
	case XML_PI_NODE:
	case XML_ENTITY_REF_NODE:
	case XML_DOCUMENT_FRAG_NODE:
		return 1;
	default:
		return 0;
	}
}
/* A namespace DECLARATION on this element that PHP still holds a handle onto.
 * xmlFreeNode frees the xmlNs under it, and the handle is shared by every
 * DOMNameSpaceNode built from it, so such a node is kept instead. */
static xmlAttrPtr DomNsAttrFind(phl_xmldoc *pShell,xmlNsPtr pNs);
static int DomNodeNsHeld(ph7_vm *pVm,ph7_hashmap *pCache,phl_xmldoc *pShell,
	xmlNodePtr pNode)
{
	xmlNsPtr pNs;
	if( pNode->type != XML_ELEMENT_NODE ){
		return 0;
	}
	for( pNs = pNode->nsDef ; pNs ; pNs = pNs->next ){
		xmlAttrPtr pStand;
		if( DomCacheHit(&(*pVm),pCache,pNs) ){
			return 1;
		}
		/* php 8.4's tree hands a declaration out as a stand-in ATTRIBUTE
		 * instead, whose held marker is the attribute's own: freeing the
		 * element would free the xmlNs the stand-in points at. */
		pStand = DomNsAttrFind(pShell,pNs);
		if( pStand && pStand->_private ){
			return 1;
		}
	}
	return 0;
}
static void DomFreeDetached(ph7_vm *pVm,ph7_hashmap *pCache,phl_xmldoc *pShell,xmlNodePtr pNode);
/*
 * Is this handle's document still REGISTERED?
 *
 * At VM reset and release the whole registry goes first (vm_libxml.c frees every
 * tree, its orphans and the shell itself) and the objects are torn down after.
 * A wrapper released then must not free a node the shell already freed -- and
 * must not read the shell to find out, which is why this compares pointers.
 */
static int DomShellLive(ph7_vm *pVm,const phl_xmldoc *pShell)
{
	const phl_xmldoc *pCur;
	for( pCur = (const phl_xmldoc *)pVm->pXmlDocs ; pCur ; pCur = pCur->pNext ){
		if( pCur == pShell ){
			return 1;
		}
	}
	return 0;
}
/*
 * One child or attribute list of a node that is going. php's own rule
 * (php_libxml_node_free_list): a descendant PHP still holds a wrapper for is
 * UNLINKED and kept -- which is what makes `$child->parentNode` null once the
 * parent object goes -- and freed later by its own release.
 */
static void DomFreeChildList(ph7_vm *pVm,ph7_hashmap *pCache,phl_xmldoc *pShell,
	xmlNodePtr pList)
{
	xmlNodePtr pCur = pList,pNext;
	while( pCur ){
		pNext = pCur->next;
		if( !DomNodeIsFreeable(pCur) ){
			/* A declaration or a DTD: libxml's own free owns it, so it stays
			 * linked and goes with the parent. */
			pCur = pNext;
			continue;
		}
		xmlUnlinkNode(pCur);
		if( pCur->_private ){
			DomOrphanAdd(pShell,pCur);   /* held: the document owns it until then */
		}else{
			DomFreeDetached(&(*pVm),pCache,pShell,pCur);
		}
		pCur = pNext;
	}
}
/*
 * An ID attribute about to be freed leaves libxml's ID table first. libxml 2.9
 * finds the entry by the attribute's CURRENT value, read when the attribute is
 * freed -- after the walk below has taken its text children, so it read "" and
 * left the entry pointing at freed memory for getElementById() to read -- and
 * never finds an entry registered under a value the attribute has since lost.
 * So the entry is dropped while the value is still there, and any other entry
 * naming this attribute is cut loose (xmlGetID() then answers the document
 * itself, which getElementById() already takes as "walk the tree").
 */
static void DomIdScanForget(void *pPayload,void *pData,const xmlChar *zName)
{
	xmlIDPtr pId = (xmlIDPtr)pPayload;
	(void)zName;
	if( pId && pId->attr == (xmlAttrPtr)pData ){
		pId->attr = 0;
	}
}
static void DomIdForget(xmlAttrPtr pAttr)
{
	xmlDocPtr pDoc = pAttr->doc;
	if( pDoc == 0 || pAttr->atype != XML_ATTRIBUTE_ID ){
		return;
	}
	xmlRemoveID(pDoc,pAttr);
	if( pDoc->ids ){
		xmlHashScan((xmlHashTablePtr)pDoc->ids,DomIdScanForget,pAttr);
	}
}
/* Free a node with no parent, and everything under it nothing else holds. */
static void DomFreeDetached(ph7_vm *pVm,ph7_hashmap *pCache,phl_xmldoc *pShell,
	xmlNodePtr pNode)
{
	if( pNode == 0 ){
		return;
	}
	if( !DomNodeIsFreeable(pNode) ){
		/* A DTD, a declaration inside one, or one of the synthesized notation
		 * stand-ins: the document owns each of those by another route, and
		 * parking one on the orphan set would free it twice. */
		return;
	}
	if( DomNodeNsHeld(&(*pVm),pCache,pShell,pNode) ){
		DomOrphanAdd(pShell,pNode);
		return;
	}
	if( pNode->type == XML_ATTRIBUTE_NODE ){
		DomIdForget((xmlAttrPtr)pNode);
	}
	/* An entity reference's children are the ENTITY's content and not its own;
	 * libxml's own free walks past them for the same reason. */
	if( pNode->type != XML_ENTITY_REF_NODE ){
		DomFreeChildList(&(*pVm),pCache,pShell,pNode->children);
	}
	/* `properties` and `nsDef` live past an xmlAttr's end: elements only. */
	if( pNode->type == XML_ELEMENT_NODE ){
		DomFreeChildList(&(*pVm),pCache,pShell,(xmlNodePtr)pNode->properties);
		if( pNode->nsDef && pNode->doc ){
			/* A descendant PHP still holds was kept above, and may still point
			 * at a declaration this element carries: libxml counts no
			 * references to one, so php moves every declaration onto the
			 * document's oldNs chain before the element goes, and so does
			 * this -- the document's teardown frees them. */
			xmlNsPtr pNs = pNode->nsDef,pNext;
			pNode->nsDef = 0;
			for( ; pNs ; pNs = pNext ){
				pNext = pNs->next;
				DomNsPark(pNode,pNs);
			}
		}
	}
	DomOrphanRemove(pShell,pNode);
	xmlFreeNode(pNode);
}
/*
 * ph7_class::xRelease for every node class -- php's dom_object free.
 *
 * Two things happen when the last PHP reference to a wrapper goes. The
 * document's identity cache holds a BORROWED pointer to it, so this is the only
 * place that entry can be dropped, and it must be: the next node libxml puts at
 * the same address would otherwise answer a dead object. And a node with no
 * PARENT is this object's to free, as it is php's -- an attached one belongs to
 * the tree and is never touched.
 */
static void DomNodeRelease(ph7_vm *pVm,ph7_class_instance *pThis)
{
	ph7_value *pVal = PH7_NativeAttr(pThis,DOM_RES);
	phl_domnode *pNd = pVal && (pVal->iFlags & MEMOBJ_RES)
		? (phl_domnode *)pVal->x.pOther : 0;
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	ph7_hashmap *pCache;
	if( pNd == 0 ){
		return;
	}
	pCache = DomCache(&(*pVm),PH7_NativeAttrObj(pThis,DOM_DOC));
	if( pNode && DomShellLive(&(*pVm),pNd->pShell) && DomNodeHeldBy(pNode,pThis) ){
		ph7_hashmap_node *pEntry = 0;
		ph7_value sKey;
		if( pNode->type != XML_NOTATION_NODE ){
			pNode->_private = 0;
		}
		PH7_MemObjInitFromInt(&(*pVm),&sKey,(sxi64)(sxuptr)pNode);
		if( pCache && PH7_HashmapLookup(pCache,&sKey,&pEntry) == SXRET_OK && pEntry ){
			ph7_value *pHit = HashmapExtractNodeValue(pEntry);
			/* ...only when the entry is still THIS object. A document that has
			 * been repointed (loadXML) drops its cache, and a node of the new
			 * tree can land on the address a surviving old wrapper names. */
			if( pHit && (pHit->iFlags & MEMOBJ_INT)
			 && (ph7_class_instance *)(sxuptr)pHit->x.iVal == pThis ){
				PH7_HashmapUnlinkNode(pEntry,TRUE);
			}
		}
		PH7_MemObjRelease(&sKey);
		/* A namespace handle is the document's and shared, so the nsDef screen
		 * inside the walk needs a cache to read: with none, nothing is freed. */
		/* ...nor a namespace declaration's stand-in attribute, which the
		 * shell owns and frees with the document. */
		if( pCache && pNode != (xmlNodePtr)pNd->pShell->pDoc && pNode->parent == 0
		 && DomNsAttrStandIn(pNd->pShell,pNode) == 0 ){
			DomFreeDetached(&(*pVm),pCache,pNd->pShell,pNode);
		}
	}
	SyMemBackendFree(&pVm->sAllocator,pNd);
	pVal->x.pOther = 0;
	MemObjSetType(pVal,MEMOBJ_NULL);
}
/* Raw child-list splicing (no text-node merging -- DOM/php semantics) */
static void DomLinkLast(xmlNodePtr pParent,xmlNodePtr pChild)
{
	pChild->parent = pParent;
	pChild->next = 0;
	if( pParent->last ){
		pParent->last->next = pChild;
		pChild->prev = pParent->last;
	}else{
		pParent->children = pChild;
		pChild->prev = 0;
	}
	pParent->last = pChild;
}
static void DomLinkBefore(xmlNodePtr pParent,xmlNodePtr pChild,xmlNodePtr pRef)
{
	pChild->parent = pParent;
	pChild->next = pRef;
	pChild->prev = pRef->prev;
	if( pRef->prev ){
		pRef->prev->next = pChild;
	}else{
		pParent->children = pChild;
	}
	pRef->prev = pChild;
}

/* ===== Node introspection: the readers behind __get ===== */

/* Declared here because the name rules below are the FIRST thing that asks it;
 * defined with the other namespace questions, beside the SVG one. */
static int DomNodeIsHtmlNs(xmlNodePtr pNode);
/*
 * The names an HTML document folds.
 *
 * php's HTML document is the one document kind that cases names for the caller,
 * and it cases them in ASCII alone -- a `pé` folds to `Pé` and the accented
 * byte is left where it is -- across the WHOLE qualified name, prefix and all,
 * because an HTML document has no prefixes to preserve. Three doors fold, and
 * not all in the same direction:
 *
 *   createElement()             lowercases, so `createElement('P')` is a `p`
 *   the by-NAME attribute doors lowercase, so `getAttribute('FOO')` finds `foo`
 *   nodeName / tagName          UPPERcase, so that same `p` reads back as `P`
 *
 * The `*NS` twins of all three fold nothing: a caller who spelled a namespace
 * spelled the name it meant, and `createElementNS($HTML_NS,'P')` is a `P`. Nor
 * does `Dom\XMLDocument` or the 2004 `DOMDocument` fold, however it was
 * loaded -- an HTML tree under `loadHTML()` is still an XML document wearing
 * HTML's parse rules, and php cases nothing there.
 *
 * The chunk is the context's and auto-released with the call, which is what
 * lets a door fold its name once at the top and then take any of its early
 * returns without owning a buffer.
 */
static char * DomAsciiFold(ph7_context *pCtx,const char *zName,int bUpper)
{
	sxu32 nByte = SyStrlen(zName);
	char *zOut = (char *)ph7_context_alloc_chunk(pCtx,(unsigned int)(nByte + 1),FALSE,TRUE);
	sxu32 i;
	if( zOut == 0 ){
		return 0;
	}
	for( i = 0 ; i < nByte ; ++i ){
		char c = zName[i];
		if( bUpper ){
			zOut[i] = (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
		}else{
			zOut[i] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
		}
	}
	zOut[nByte] = 0;
	return zOut;
}
/* Does the RECEIVER read names under an HTML document's rules? Both halves are
 * needed and neither is enough: an `<svg>` in an HTML document folds nothing,
 * and an element in the HTML namespace sitting in a `Dom\XMLDocument` folds
 * nothing either. php asks the node's CURRENT document, so a node adopted
 * across starts folding (or stops) the moment it moves. */
static int DomThisHtmlNames(ph7_context *pCtx,xmlNodePtr pNode)
{
	return DomNodeIsHtmlNs(pNode) && DomDocFlag(DomThisDoc(pCtx),DOM_F_HTML);
}

/* php's nodeName rules */
static void DomNodeName(ph7_context *pCtx,xmlNodePtr pNode)
{
	if( pNode == 0 ){
		ph7_result_string(pCtx,"",0);
		return;
	}
	switch( pNode->type ){
	case XML_TEXT_NODE:          ph7_result_string(pCtx,"#text",(int)sizeof("#text")-1); break;
	case XML_CDATA_SECTION_NODE: ph7_result_string(pCtx,"#cdata-section",(int)sizeof("#cdata-section")-1); break;
	case XML_COMMENT_NODE:       ph7_result_string(pCtx,"#comment",(int)sizeof("#comment")-1); break;
	case XML_HTML_DOCUMENT_NODE:
	case XML_DOCUMENT_NODE:      ph7_result_string(pCtx,"#document",(int)sizeof("#document")-1); break;
	case XML_DOCUMENT_FRAG_NODE: ph7_result_string(pCtx,"#document-fragment",(int)sizeof("#document-fragment")-1); break;
	default:
		{
		/* An ELEMENT alone uppercases, and only under an HTML document: the
		 * ATTRIBUTE that shares this branch keeps the name it was stored
		 * under, which is the folded-down one its own door wrote. */
		int bUp = pNode->type == XML_ELEMENT_NODE && DomThisHtmlNames(pCtx,pNode);
		const char *zName = pNode->name ? (const char *)pNode->name : "";
		if( (pNode->type == XML_ELEMENT_NODE || pNode->type == XML_ATTRIBUTE_NODE)
			&& pNode->ns && pNode->ns->prefix ){
			const char *zPfx = (const char *)pNode->ns->prefix;
			if( bUp ){
				char *zU = DomAsciiFold(pCtx,zPfx,1);
				char *zL = DomAsciiFold(pCtx,zName,1);
				zPfx = zU ? zU : zPfx;
				zName = zL ? zL : zName;
			}
			ph7_result_string_format(pCtx,"%s:%s",zPfx,zName);
		}else{
			char *zU = bUp ? DomAsciiFold(pCtx,zName,1) : 0;
			ph7_result_string(pCtx,zU ? zU : zName,-1);
		}
		}
		break;
	}
}
/*
 * The three names a namespaced document reads on every node.
 *
 * `namespaceURI` and `localName` are php's `?string` -- null for a node that
 * cannot carry a name in a namespace at all (a text node, a comment, a PI, the
 * document itself) -- while `prefix` is a plain `string` that answers "" there,
 * which is why one of the three cannot be derived from the other two.
 *
 * All three are gated on the node KIND before anything is read, which is not
 * only php's rule but a memory-safety one: only element and attribute nodes are
 * xmlNode/xmlAttr-shaped, and `->ns` on an xmlDoc aliases its `compression`
 * int, on an xmlDtd its notation table.  Reading it there and dereferencing the
 * result is a SIGSEGV out of `$doc->namespaceURI` -- an ordinary property read.
 */
static int DomHasNsSlot(xmlNodePtr pNode)
{
	return pNode != 0
		&& (pNode->type == XML_ELEMENT_NODE || pNode->type == XML_ATTRIBUTE_NODE);
}
/* php 8.4's dom_skip_text_content: on its tree only a fragment, an element, an
 * attribute and character data (text, CDATA, comment, PI) have text -- every
 * other kind reads `textContent` as null and takes a write as a no-op: the
 * document and the doctype, and also an entity reference, whatever its
 * declaration holds. */
static int DomModernTextless(xmlNodePtr pNode)
{
	if( pNode == 0 ){
		return 0;
	}
	switch( pNode->type ){
	case XML_DOCUMENT_FRAG_NODE: case XML_ELEMENT_NODE: case XML_ATTRIBUTE_NODE:
	case XML_TEXT_NODE: case XML_CDATA_SECTION_NODE: case XML_COMMENT_NODE: case XML_PI_NODE:
		return 0;
	default:
		return 1;
	}
}
static void DomNamespaceUri(ph7_context *pCtx,xmlNodePtr pNode)
{
	if( DomHasNsSlot(pNode) && pNode->ns && pNode->ns->href ){
		ph7_result_string(pCtx,(const char *)pNode->ns->href,-1);
	}else{
		ph7_result_null(pCtx);
	}
}
static void DomPrefix(ph7_context *pCtx,xmlNodePtr pNode)
{
	if( DomHasNsSlot(pNode) && pNode->ns && pNode->ns->prefix ){
		ph7_result_string(pCtx,(const char *)pNode->ns->prefix,-1);
	}else{
		ph7_result_string(pCtx,"",0);
	}
}
static void DomLocalName(ph7_context *pCtx,xmlNodePtr pNode)
{
	if( DomHasNsSlot(pNode) ){
		ph7_result_string(pCtx,pNode->name ? (const char *)pNode->name : "",-1);
	}else{
		ph7_result_null(pCtx);
	}
}
/* php's `isConnected`: is the node's root the DOCUMENT? A node built by a
 * create* factory carries the document as its `ownerDocument` from birth, so
 * that property cannot answer this and a program testing it reads true for a
 * node it has not appended yet. */
static int DomIsConnected(xmlNodePtr pNode)
{
	xmlNodePtr pRoot = pNode;
	if( pRoot == 0 ){
		return 0;
	}
	while( pRoot->parent ){
		pRoot = pRoot->parent;
	}
	return pRoot->type == XML_DOCUMENT_NODE || pRoot->type == XML_HTML_DOCUMENT_NODE;
}
/*
 * php's nodeValue, which is null for every node kind that has no value of its
 * own -- the document, a doctype, a fragment, an entity DECLARATION and an
 * entity REFERENCE all answer null, where `textContent` on the same node walks
 * its children and answers a string. (The element case is php's own
 * convenience: DOM says an element has no node value.)
 */
static void DomNodeValue(ph7_context *pCtx,xmlNodePtr pNode)
{
	xmlChar *zContent;
	if( pNode == 0 ){
		ph7_result_null(pCtx);
		return;
	}
	switch( pNode->type ){
	case XML_TEXT_NODE:
	case XML_COMMENT_NODE:
	case XML_CDATA_SECTION_NODE:
	case XML_PI_NODE:
		/* The CONTENT POINTER itself, not xmlNodeGetContent's copy: a null
		 * pointer -- the omitted-argument constructor's state -- reads NULL
		 * where an empty string reads "", and newer libxml's
		 * xmlNodeGetContent papers over exactly that difference (2.13 answers
		 * "" for both, 2.9 answers NULL for the pointer). */
		if( pNode->content == 0 ){
			ph7_result_null(pCtx);
		}else{
			ph7_result_string(pCtx,(const char *)pNode->content,-1);
		}
		return;
	case XML_ATTRIBUTE_NODE:
	case XML_ELEMENT_NODE:
		break;
	default:
		ph7_result_null(pCtx);
		return;
	}
	zContent = xmlNodeGetContent(pNode);
	ph7_result_string(pCtx,zContent ? (const char *)zContent : "",-1);
	if( zContent ){
		xmlFree(zContent);
	}
}
/* The `data` property's reading of the same content: php COERCES there, so a
 * NULL content pointer -- the omitted-argument constructors' state -- reads ""
 * from `$node->data` and null from `$node->nodeValue`, one node, two answers. */
static void DomDataValue(ph7_context *pCtx,xmlNodePtr pNode)
{
	DomNodeValue(pCtx,pNode);
	if( pCtx->pRet->iFlags & MEMOBJ_NULL ){
		ph7_result_string(pCtx,"",0);
	}
}
/* php's textContent: the same walk, but a document answers its text too */
static void DomTextContent(ph7_context *pCtx,xmlNodePtr pNode)
{
	xmlChar *zContent = pNode ? xmlNodeGetContent(pNode) : 0;
	ph7_result_string(pCtx,zContent ? (const char *)zContent : "",-1);
	if( zContent ){
		xmlFree(zContent);
	}
}
/* Said before an ATTRIBUTE is unlinked from its element, wherever that is done:
 * a declaration written after it has to be told, while the attribute before it
 * can still be read. Anything else is a no-op. */
static void DomAttrGoing(xmlNodePtr pNode);
/* The two child counts childNodes->length and childElementCount read. */
static xmlNodePtr DomRefChildren(xmlNodePtr pNode);
static int DomChildCount(xmlNodePtr pNode,int bElementsOnly)
{
	xmlNodePtr pChild = DomRefChildren(pNode);
	int iCount = 0;
	for( ; pChild ; pChild = pChild->next ){
		if( !bElementsOnly || pChild->type == XML_ELEMENT_NODE ){
			iCount++;
		}
	}
	return iCount;
}
static xmlNodePtr DomChildAt(xmlNodePtr pNode,int iWant)
{
	xmlNodePtr pChild = DomRefChildren(pNode);
	for( ; pChild && iWant > 0 ; pChild = pChild->next ){
		iWant--;
	}
	return pChild;
}
/* The same walk `children` indexes: the iWant'th ELEMENT child, skipping the
 * text, comment and PI children `childNodes` counts. */
static xmlNodePtr DomElemChildAt(xmlNodePtr pNode,int iWant)
{
	xmlNodePtr pChild = DomRefChildren(pNode);
	for( ; pChild ; pChild = pChild->next ){
		if( pChild->type != XML_ELEMENT_NODE ){
			continue;
		}
		if( iWant == 0 ){
			return pChild;
		}
		iWant--;
	}
	return 0;
}

/* ===== Tree surgery: DOMNode's four mutators ===== */

/*
 * Defined with the namespace machinery below, and declared here because the
 * surgery runs it: a node LINKED into a tree loses the declarations its new
 * scope already makes, and gains the ones its new scope no longer makes.
 * (The namespace section cannot move up because it reads the attribute
 * walker; DomDropChildren below is with the property-write machinery it was
 * built for, and replaceChildren() runs the same wrapper-preserving drop.)
 */
static void DomNsOnInsertEx(phl_xmldoc *pShell,xmlNodePtr pNode,int bDeep);
static void DomDropChildren(ph7_context *pCtx,phl_xmldoc *pShell,xmlNodePtr pNode);
/* The attribute machinery, defined with the attribute surface below: the four
 * mutators reach it because php's appendChild/insertBefore ATTACH an attribute
 * argument as a property rather than splicing it among the children. */
static xmlAttrPtr DomAttrByLocal(xmlNodePtr pElem,const char *zName);
static xmlAttrPtr DomAttrByNs(xmlNodePtr pElem,const xmlChar *zUri,const char *zLocal);
static void DomAttrLinkLast(xmlNodePtr pElem,xmlAttrPtr pAttr);
static void DomAttrLinkBefore(xmlNodePtr pElem,xmlAttrPtr pAttr,xmlAttrPtr pRef);
static void DomAttrDetach(phl_xmldoc *pShell,xmlAttrPtr pAttr);
static void DomNsAttrArrive(xmlNodePtr pElem,xmlAttrPtr pAttr);
/*
 * libxml before 2.13 leaves two things behind in a node xmlDOMWrapAdoptNode
 * moved (fixed upstream by GNOME/libxml2 4bc3ebf3 and bc7ab5a2): an entity
 * reference keeps its CHILDREN pointing at the source document's entity, and
 * an attribute's text children keep their name and content in the SOURCE
 * dictionary -- so freeing the target document frees strings it never owned
 * (php's gh19612, a bad free). php's libxml_fixup_name_and_content_outer(),
 * ported: break the entity link, re-intern a dictionary name in the target's
 * dictionary and copy dictionary-owned content out.
 */
#if LIBXML_VERSION < 21300
static xmlChar * DomCopyDictedString(xmlDictPtr pSrc,xmlDictPtr pDst,xmlChar *z)
{
	if( z == 0 ){
		return 0;
	}
	if( xmlDictOwns(pSrc,z) == 1 ){
		return pDst == 0 ? xmlStrdup(z) : (xmlChar *)xmlDictLookup(pDst,z,-1);
	}
	return z;
}
static void DomFixupNameAndContent(xmlDocPtr pSrc,xmlDocPtr pDst,xmlNodePtr pNode)
{
	if( pNode->type == XML_ENTITY_REF_NODE ){
		pNode->children = 0;   /* break the link with the source document */
	}
	if( pSrc && pSrc->dict ){
		pNode->name = DomCopyDictedString(pSrc->dict,pDst ? pDst->dict : 0,(xmlChar *)pNode->name);
		pNode->content = DomCopyDictedString(pSrc->dict,0,pNode->content);
	}
}
static void DomAdoptFixup(xmlDocPtr pSrc,xmlDocPtr pDst,xmlNodePtr pNode)
{
	xmlNodePtr pKid;
	if( pSrc == 0 || pSrc == pDst ){
		return;
	}
	DomFixupNameAndContent(pSrc,pDst,pNode);
	if( pNode->type == XML_ELEMENT_NODE ){
		xmlAttrPtr pAttr;
		for( pAttr = pNode->properties ; pAttr ; pAttr = pAttr->next ){
			DomFixupNameAndContent(pSrc,pDst,(xmlNodePtr)pAttr);
			for( pKid = pAttr->children ; pKid ; pKid = pKid->next ){
				DomFixupNameAndContent(pSrc,pDst,pKid);
			}
		}
	}
	if( pNode->type == XML_ELEMENT_NODE || pNode->type == XML_ATTRIBUTE_NODE ){
		for( pKid = pNode->children ; pKid ; pKid = pKid->next ){
			DomAdoptFixup(pSrc,pDst,pKid);
		}
	}
}
#else
#define DomAdoptFixup(SRC,DST,NODE) ((void)0)
#endif

/* The adoptNode wrapper machinery, defined with it below: the insertion doors
 * run it too, because php ADOPTS a constructed, ownerless argument -- doc,
 * identity-cache home and handle shell all move on the first insertion. */
static void DomAdoptWrappers(ph7_vm *pVm,ph7_class_instance *pSrcDoc,
	ph7_class_instance *pDstDoc,phl_xmldoc *pDstShell,xmlNodePtr pNode);
static xmlNodePtr DomWalkNext(xmlNodePtr pCur,xmlNodePtr pRoot);
static int DomRecvIsModern(ph7_context *pCtx);
static const char * DomDtdInsertRefusal(ph7_context *pCtx,xmlNodePtr pParent,
	xmlNodePtr pChild);
/*
 * An entity REFERENCE's children as php answers them. libxml's re-homing
 * CLEARS the raw link when a constructed reference is adopted -- and php's
 * raw state stays cleared, which replaceChild's childless-false cell measures
 * -- but php's READERS still resolve: `$ref->firstChild` answers the NEW
 * document's declaration for the name, or the predefined five, or nothing.
 * They resolve on EVERY read, not only when the link is empty: a reference
 * registers itself nowhere, so php re-asks the document each time, and a
 * reference whose doctype was removed reads childless.
 */
static xmlNodePtr DomRefChildren(xmlNodePtr pNode)
{
	if( pNode && pNode->type == XML_ENTITY_REF_NODE && pNode->doc ){
		return (xmlNodePtr)xmlGetDocEntity(pNode->doc,pNode->name);
	}
	return pNode ? pNode->children : 0;
}
/*
 * Take an OWNERLESS subtree into the receiver's world, php's constructed-node
 * adoption: the libxml nodes get the receiver's document (none of their
 * strings are dict-interned -- a constructed node's are plain allocations, so
 * xmlSetTreeDoc is the whole move), the orphan entry crosses from the limbo
 * shell to the receiver's, and every wrapper PHP holds re-homes into the
 * receiver's identity cache.  Also the OWNERLESS-to-OWNERLESS merge, where no
 * document changes hands but the wrappers still need ONE holder for
 * `$a->firstChild === $b` to hold.  The caller has already screened documents:
 * a mismatch here means the argument's is NULL.
 */
static void DomAdoptIntoRecv(ph7_context *pCtx,ph7_value *pArgVal,phl_domnode *pArgNd)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pSrcHolder = DomObjArgDoc(pArgVal);
	ph7_class_instance *pDstHolder = DomThisDoc(pCtx);
	phl_domnode *pRecv = DomThisNode(pCtx);
	xmlNodePtr pNode = (xmlNodePtr)pArgNd->pNode;
	xmlNodePtr pRecvNode = pRecv ? (xmlNodePtr)pRecv->pNode : 0;
	if( pSrcHolder == pDstHolder || pRecvNode == 0 ){
		return;
	}
	if( pNode->doc == 0 && pRecvNode->doc ){
		xmlSetTreeDoc(pNode,pRecvNode->doc);
	}
	if( pArgNd->pShell != pRecv->pShell ){
		DomOrphanRemove(pArgNd->pShell,pNode);
		DomOrphanAdd(pRecv->pShell,pNode);
		pArgNd->pShell = pRecv->pShell;
	}
	DomAdoptWrappers(pVm,pSrcHolder,pDstHolder,pRecv->pShell,pNode);
}

/*
 * php's dom_node_children_valid: the node kinds that can never have children.
 * A level-2 mutator on such a receiver answers FALSE with nothing said at all
 * -- no warning, no exception -- and answers it BEFORE any other screen, so
 * `$text->appendChild($nodeFromAnotherDocument)` is false, not Wrong Document.
 */
static int DomChildrenValid(xmlNodePtr pNode)
{
	switch( pNode->type ){
	case XML_TEXT_NODE:
	case XML_CDATA_SECTION_NODE:
	case XML_PI_NODE:
	case XML_COMMENT_NODE:
	case XML_DOCUMENT_TYPE_NODE:
	case XML_DTD_NODE:
	case XML_NOTATION_NODE:
		return 0;
	default:
		return 1;
	}
}
/*
 * The two ends of the child list php's `firstChild`/`lastChild` answer, and
 * what `hasChildNodes()` asks -- all three through the same screen, so the
 * DOCTYPE (whose declarations libxml really does link as children) answers
 * null, null and false the way php's do.
 */
static xmlNodePtr DomNodeChildFirst(xmlNodePtr pNode)
{
	if( pNode == 0 || !DomChildrenValid(pNode) ){
		return 0;
	}
	return DomRefChildren(pNode);
}
static xmlNodePtr DomNodeChildLast(xmlNodePtr pNode)
{
	if( pNode == 0 || !DomChildrenValid(pNode) ){
		return 0;
	}
	if( pNode->type == XML_ENTITY_REF_NODE ){
		/* php syncs both ends to the declaration it just looked up. */
		return DomRefChildren(pNode);
	}
	return pNode->last ? pNode->last : DomRefChildren(pNode);
}
/*
 * php's dom_node_is_read_only: the DTD-owned kinds -- an entity reference's
 * subtree is the entity's, shared by every reference to it -- and, one clause
 * later, a node with NO document: a constructed `new DOMText('t')` that was
 * never adopted refuses the level-2 child-list doors with No Modification
 * Allowed where the modern variadic family compares documents instead.
 */
static int DomNodeReadOnly(xmlNodePtr pNode)
{
	switch( pNode->type ){
	case XML_ENTITY_REF_NODE:
	case XML_ENTITY_NODE:
	case XML_DOCUMENT_TYPE_NODE:
	case XML_NOTATION_NODE:
	case XML_DTD_NODE:
	case XML_ELEMENT_DECL:
	case XML_ATTRIBUTE_DECL:
	case XML_ENTITY_DECL:
		return 1;
	default:
		return pNode->doc == 0;
	}
}
/* The two screens every level-2 mutator opens with, in php's order: an
 * invalid-children receiver answers false in silence, then the read-only
 * refusal -- the receiver's own, or that of the parent the CHILD would be
 * taken from. Returns non-zero when the caller must stop (result already
 * set). */
static int DomMutatorScreen(ph7_context *pCtx,xmlNodePtr pParent,xmlNodePtr pChild,int *pRc)
{
	if( !DomChildrenValid(pParent) ){
		ph7_result_bool(pCtx,0);
		*pRc = PH7_OK;
		return 1;
	}
	if( DomNodeReadOnly(pParent)
	 || (pChild->parent && DomNodeReadOnly(pChild->parent)) ){
		*pRc = DomThrow(pCtx,DOM_ERR_NO_MOD);
		return 1;
	}
	return 0;
}
/*
 * The attribute HALF of appendChild/insertBefore: php hands an attribute
 * argument to xmlAddChild, which attaches it as a PROPERTY -- so
 * `$el->appendChild($attr)` is a spelling of setAttributeNode, not a child
 * splice (the chunk spliced it among the children and serialized `<r> k=""`,
 * bytes that are not XML). The receiver must be an ELEMENT: a document, a
 * fragment or an attribute answers the Hierarchy refusal. An existing
 * attribute of the same name AND namespace (a plain `k` leaves a namespaced
 * `p:k` alone -- php 8.5.10's rule, both spellings; 8.5.9 matched the name
 * alone) is displaced UNLESS it is the argument itself, and the argument always (re)enters at the
 * tail of the property list, which is observable: appending an element's own
 * first attribute moves it last.
 *
 * One deliberate divergence, recorded: php FREES the displaced
 * attribute, so a wrapper held across the call answers Invalid State from
 * every later read ("Couldn't fetch DOMAttr" from a method). PHL parks it
 * detached and alive -- the same after-state setAttributeNode leaves.
 */
static int DomMutatorAttrAttach(ph7_context *pCtx,phl_domnode *pPar,phl_domnode *pChd,
	ph7_value *pArg)
{
	xmlNodePtr pElem = (xmlNodePtr)pPar->pNode;
	xmlAttrPtr pAttr = (xmlAttrPtr)pChd->pNode;
	xmlAttrPtr pOld;
	if( pElem->type != XML_ELEMENT_NODE ){
		return DomThrow(pCtx,DOM_ERR_HIERARCHY);
	}
	pOld = DomAttrByNs(pElem,pAttr->ns ? pAttr->ns->href : 0,(const char *)pAttr->name);
	if( pOld && pOld != pAttr ){
		DomAttrGoing((xmlNodePtr)pOld);
		xmlUnlinkNode((xmlNodePtr)pOld);
		DomOrphanAdd(pPar->pShell,(xmlNodePtr)pOld);
	}
	DomAttrDetach(pChd->pShell,pAttr);
	DomAttrLinkLast(pElem,pAttr);
	DomNsAttrArrive(pElem,pAttr);
	ph7_result_value(pCtx,pArg);
	return PH7_OK;
}

/*
 * php's refusal taxonomy for linking pChild under pParent, or NULL when the
 * link is allowed. The chunk collapsed all of it into one message per method,
 * which cost more than a wording: nothing rejected making a node its own
 * DESCENDANT, so `$a->firstChild->appendChild($a)` spliced a CYCLE into the
 * tree and every later walk of it ran away.
 */
/*
 * The refusal is in TWO halves because php's empty-fragment answer sits
 * between them: a foreign empty fragment is Wrong Document, an empty fragment
 * on an ATTRIBUTE receiver is the "Document Fragment is empty" warning plus
 * false -- so the document screen runs before the fragment check and the
 * receiver-kind screen after it.
 */
static int DomLinkRefusalPre(xmlNodePtr pParent,xmlNodePtr pChild)
{
	/* A child with NO document is exempt: it is a constructed node, and the
	 * level-2 doors ADOPT it -- where the modern variadic family refuses it
	 * with this same code. */
	if( pParent->doc != pChild->doc && pChild->doc != 0 ){
		return DOM_ERR_WRONG_DOC;
	}
	/* A DOCUMENT is never a child, stated outright: the ancestor walk below
	 * only sees it from an ATTACHED receiver, and a detached one --
	 * `$d->createElement('x')->appendChild($d)` -- spliced the document node
	 * into its own orphan's child list, which teardown then freed twice. */
	if( pChild->type == XML_DOCUMENT_NODE || pChild->type == XML_HTML_DOCUMENT_NODE ){
		return DOM_ERR_HIERARCHY;
	}
	return 0;
}
/*
 * A DOCTYPE appended to a document becomes that document's INTERNAL SUBSET, and
 * not merely a child of it.
 *
 * The two are different things to libxml, and which one a doctype is decides
 * what it serializes as: the notation table is written only for the subset a
 * document declares (`dtd->doc->intSubset == dtd`), so a doctype that is a
 * child and nothing more loses its NOTATION declarations on the way out while
 * keeping its entities and elements, which come off the child list.
 *
 * php sets it from `appendChild` alone -- measured against the notation, on all
 * three insertion doors: `insertBefore` and `replaceChild` put the node in the
 * child list and leave the document's subset slot as they found it, so a
 * doctype installed by either really does serialize without its notations. And
 * the slot is written only when it is empty: php refuses a second doctype
 * outright, so the first one it accepted is the one that stays.
 *
 * Nothing has to clear this again -- xmlUnlinkNode empties the slot itself when
 * the node leaving is the document's own subset, which is what keeps a removed
 * doctype from being freed twice, once off the orphan set and once off the slot.
 */
static void DomDtdBecomeSubset(xmlNodePtr pParent,xmlNodePtr pChild)
{
	if( (pChild->type == XML_DTD_NODE || pChild->type == XML_DOCUMENT_TYPE_NODE)
	 && (pParent->type == XML_DOCUMENT_NODE || pParent->type == XML_HTML_DOCUMENT_NODE)
	 && ((xmlDocPtr)pParent)->intSubset == 0 ){
		((xmlDocPtr)pParent)->intSubset = (xmlDtdPtr)pChild;
	}
}
/* The ancestor-cycle walk. Walking UP from the parent also catches
 * pChild == pParent, so `$frag->appendChild($frag)` is Hierarchy even
 * for an EMPTY fragment -- the cycle answers before the empty warning. */
static int DomLinkCycle(xmlNodePtr pParent,xmlNodePtr pChild)
{
	xmlNodePtr p;
	for( p = pParent ; p ; p = p->parent ){
		if( p == pChild ){
			return DOM_ERR_HIERARCHY;
		}
	}
	return 0;
}
/* An ATTRIBUTE takes text and entity references, nothing else -- not even a
 * fragment whose every child is text (though the EMPTY fragment's warning
 * answers before this). php's Hierarchy refusal. */
static int DomAttrRecvKind(xmlNodePtr pParent,xmlNodePtr pChild)
{
	if( pParent->type == XML_ATTRIBUTE_NODE
	 && pChild->type != XML_TEXT_NODE && pChild->type != XML_ENTITY_REF_NODE ){
		return DOM_ERR_HIERARCHY;
	}
	return 0;
}
/*
 * A DOCUMENT FRAGMENT is not linked, it is EMPTIED: php moves its children into
 * the target and answers the FIRST of them (the fragment itself is never a
 * child of anything, which is the whole point of the type -- it is how a
 * program builds a run of nodes and inserts it in one call). An EMPTY one is
 * php's warning plus `false`, not an exception.
 *
 * *ppFirst takes the first node moved, or NULL when the argument was not a
 * fragment at all; the caller then links the node itself.
 */
static int DomIsFragment(xmlNodePtr pNode)
{
	return pNode && pNode->type == XML_DOCUMENT_FRAG_NODE;
}
static int DomFragEmpty(ph7_context *pCtx)
{
	/* The context already qualifies the message with php's `DOMNode::method(): `. */
	ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Document Fragment is empty");
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/* What inserting a fragment answers: the 2004 tree hands back the FIRST node
 * it moved, php 8.4's tree the fragment itself (the spec's "return node") --
 * which is also its whole answer for an empty one, where the 2004 tree warns
 * "Document Fragment is empty" and answers false. */
static int DomFragAnswer(ph7_context *pCtx,phl_domnode *pPar,xmlNodePtr pFirst,ph7_value *pFrag)
{
	if( DomThisModern(pCtx) ){
		ph7_result_value(pCtx,pFrag);
		return PH7_OK;
	}
	return DomResultNodeOf(pCtx,pPar,pFirst);
}
/* Move every child of pFrag into pParent, before pRef or at the end. */
static xmlNodePtr DomFragMove(phl_xmldoc *pShell,xmlNodePtr pParent,xmlNodePtr pFrag,xmlNodePtr pRef)
{
	xmlNodePtr pFirst = pFrag->children;
	xmlNodePtr pChild = pFirst;
	while( pChild ){
		xmlNodePtr pNext = pChild->next;
		DomDetach(pShell,pChild);
		if( pRef ){
			DomLinkBefore(pParent,pChild,pRef);
		}else{
			DomLinkLast(pParent,pChild);
		}
		/* php reconciles each node it MOVED, not the fragment they came from --
		 * and through this path it does so DEEPLY (see DomNsOnInsertEx). */
		DomNsOnInsertEx(pShell,pChild,1);
		pChild = pNext;
	}
	pFrag->children = pFrag->last = 0;
	return pFirst;
}
/*
 * php 8.4's tree on its three single-node doors (appendChild, insertBefore,
 * replaceChild): the WHATWG document rules, in php's own wording and with
 * its own checks -- which are NOT the variadic family's (DomDocChildRefusal).
 * Every count runs over the document's children as they stand, the node
 * itself included: appending a document's own root to it again is "more than
 * one element child". replaceChild (bReplace) asks the spec's replace
 * variant, read through php's code: an element replaces only the ROOT --
 * replacing a comment of a root-less document with an element is refused as
 * well, xmlDocGetRootElement() being NULL there -- and a doctype replaces
 * only the document's internal subset. pRef is insertBefore's reference /
 * replaceChild's victim, NULL to append.
 */
static int DomHasChildType(xmlNodePtr p,xmlElementType eType)
{
	for( p = p->children ; p ; p = p->next ){
		if( p->type == eType ){ return 1; }
	}
	return 0;
}
static int DomHasFollowingType(xmlNodePtr p,xmlElementType eType)
{
	for( p = p->next ; p ; p = p->next ){
		if( p->type == eType ){ return 1; }
	}
	return 0;
}
static int DomHasPrecedingType(xmlNodePtr p,xmlElementType eType)
{
	for( p = p->prev ; p ; p = p->prev ){
		if( p->type == eType ){ return 1; }
	}
	return 0;
}
static const char * DomModernDocRule(xmlNodePtr pParent,xmlNodePtr pNode,xmlNodePtr pRef,int bReplace)
{
	static const char zMore[] = "Cannot have more than one element child in a document";
	static const char zText[] = "Cannot insert text as a child of a document";
	static const char zFirst[] = "Document types must be the first child in a document";
	int bDoc = (pParent->type == XML_DOCUMENT_NODE || pParent->type == XML_HTML_DOCUMENT_NODE);
	xmlNodePtr p;
	if( bDoc && (pNode->type == XML_TEXT_NODE || pNode->type == XML_CDATA_SECTION_NODE) ){
		return zText;
	}
	if( !bDoc && pNode->type == XML_DTD_NODE ){
		return "Cannot insert a document type into anything other than a document";
	}
	if( !bDoc ){
		return 0;
	}
	if( pNode->type == XML_DOCUMENT_FRAG_NODE ){
		int bSeen = 0;
		for( p = pNode->children ; p ; p = p->next ){
			if( p->type == XML_ELEMENT_NODE ){
				if( bSeen ){
					return zMore;
				}
				bSeen = 1;
			}else if( p->type == XML_TEXT_NODE || p->type == XML_CDATA_SECTION_NODE ){
				return zText;
			}
		}
		if( !bSeen ){
			return 0;
		}
		if( bReplace ){
			for( p = pParent->children ; p ; p = p->next ){
				if( p->type == XML_ELEMENT_NODE && p != pRef ){
					return zMore;
				}
			}
			return DomHasFollowingType(pRef,XML_DTD_NODE) ? zFirst : 0;
		}
		if( DomHasChildType(pParent,XML_ELEMENT_NODE) ){
			return zMore;
		}
		if( pRef && (pRef->type == XML_DTD_NODE || DomHasFollowingType(pRef,XML_DTD_NODE)) ){
			return zFirst;
		}
	}else if( pNode->type == XML_ELEMENT_NODE ){
		if( bReplace ){
			if( xmlDocGetRootElement((xmlDocPtr)pParent) != pRef ){
				return zMore;
			}
			return DomHasFollowingType(pRef,XML_DTD_NODE) ? zFirst : 0;
		}
		if( DomHasChildType(pParent,XML_ELEMENT_NODE) ){
			return zMore;
		}
		if( pRef && (pRef->type == XML_DTD_NODE || DomHasFollowingType(pRef,XML_DTD_NODE)) ){
			return zFirst;
		}
	}else if( pNode->type == XML_DTD_NODE ){
		if( bReplace ){
			if( ((xmlDocPtr)pParent)->intSubset != (xmlDtdPtr)pRef
			 || DomHasPrecedingType(pRef,XML_ELEMENT_NODE) ){
				return zFirst;
			}
			return 0;
		}
		if( DomHasChildType(pParent,XML_DTD_NODE) ){
			return "Cannot have more than one document type";
		}
		if( (pRef && DomHasPrecedingType(pRef,XML_ELEMENT_NODE))
		 || (pRef == 0 && DomHasChildType(pParent,XML_ELEMENT_NODE)) ){
			return zFirst;
		}
	}
	return 0;
}
/*
 * DOMNode::appendChild(DOMNode $node): DOMNode
 *
 * Note the argument reaches C already screened -- `$n->appendChild(1)` is a
 * TypeError from the declared `DOMNode $node`, where the chunk read `->__res`
 * off an int and warned.
 */
DOM_METHOD(vm_builtin_DOMNode_appendChild)
{
	phl_domnode *pPar = DomThisNode(pCtx);
	phl_domnode *pChd = nArg > 0 ? DomObjArg(apArg[0]) : 0;
	int iErr,rc;
	if( pPar == 0 || pChd == 0 ){
		return DomThrow(pCtx,DOM_ERR_WRONG_DOC);
	}
	if( DomMutatorScreen(pCtx,(xmlNodePtr)pPar->pNode,(xmlNodePtr)pChd->pNode,&rc) ){
		return rc;
	}
	iErr = DomLinkRefusalPre((xmlNodePtr)pPar->pNode,(xmlNodePtr)pChd->pNode);
	/* php 8.4's pre-insert adopts nothing: a node of NO document (a doctype
	 * its DOMImplementation made) is Wrong Document there. */
	if( iErr == 0 && ((xmlNodePtr)pChd->pNode)->doc == 0 && DomThisModern(pCtx) ){
		iErr = DOM_ERR_WRONG_DOC;
	}
	if( iErr == 0 ){
		iErr = DomLinkCycle((xmlNodePtr)pPar->pNode,(xmlNodePtr)pChd->pNode);
	}
	/* The empty-fragment answer sits between the screens: a foreign empty
	 * fragment is Wrong Document, appending a fragment to ITSELF is the cycle's
	 * Hierarchy, and only an empty one on an attribute receiver reaches the
	 * warning plus false. */
	if( iErr == 0 && DomIsFragment((xmlNodePtr)pChd->pNode)
	 && ((xmlNodePtr)pChd->pNode)->children == 0 && !DomThisModern(pCtx) ){
		return DomFragEmpty(pCtx);
	}
	if( iErr == 0 ){
		iErr = DomAttrRecvKind((xmlNodePtr)pPar->pNode,(xmlNodePtr)pChd->pNode);
	}
	/* An attribute lands on an ELEMENT or nowhere -- and BEFORE the adoption,
	 * which is measurable: `$doc->appendChild(new DOMAttr('k'))` refuses with
	 * the argument still ownerless. */
	if( iErr == 0 && ((xmlNodePtr)pChd->pNode)->type == XML_ATTRIBUTE_NODE
	 && ((xmlNodePtr)pPar->pNode)->type != XML_ELEMENT_NODE ){
		iErr = DOM_ERR_HIERARCHY;
	}
	if( iErr ){
		return DomThrow(pCtx,iErr);
	}
	/* Every screen passed: a document-less argument is ADOPTED here, php's
	 * constructed-node door -- wrappers, orphan entry and (for an owned
	 * receiver) the document itself all move before the link. */
	DomAdoptIntoRecv(pCtx,apArg[0],pChd);
	/* The doctype refusal runs AFTER the adoption, and that ordering is
	 * observable: an ownerless doctype refused here comes out of the call
	 * owned by the receiver's document and still parentless, where the
	 * attribute refusal above leaves its argument ownerless. */
	{
		const char *zMsg = DomDtdInsertRefusal(pCtx,(xmlNodePtr)pPar->pNode,
			(xmlNodePtr)pChd->pNode);
		if( zMsg ){
			return DomRecvIsModern(pCtx)
				? DomThrowSentence(pCtx,DOM_ERR_HIERARCHY,zMsg)
				: DomThrowSentenceFor(pCtx,DomThisDoc(pCtx),DOM_ERR_HIERARCHY,zMsg);
		}
	}
	if( DomThisModern(pCtx) ){
		const char *zMsg = DomModernDocRule((xmlNodePtr)pPar->pNode,(xmlNodePtr)pChd->pNode,0,0);
		if( zMsg ){
			return DomThrowSentence(pCtx,DOM_ERR_HIERARCHY,zMsg);
		}
	}
	if( ((xmlNodePtr)pChd->pNode)->type == XML_ATTRIBUTE_NODE ){
		return DomMutatorAttrAttach(pCtx,pPar,pChd,apArg[0]);
	}
	if( DomIsFragment((xmlNodePtr)pChd->pNode) ){
		xmlNodePtr pFirst;
		pFirst = DomFragMove(pChd->pShell,(xmlNodePtr)pPar->pNode,(xmlNodePtr)pChd->pNode,0);
		return DomFragAnswer(pCtx,pPar,pFirst,apArg[0]);
	}
	DomDetach(pChd->pShell,(xmlNodePtr)pChd->pNode);
	DomLinkLast((xmlNodePtr)pPar->pNode,(xmlNodePtr)pChd->pNode);
	DomDtdBecomeSubset((xmlNodePtr)pPar->pNode,(xmlNodePtr)pChd->pNode);
	DomNsOnInsertEx(pPar->pShell,(xmlNodePtr)pChd->pNode,0);
	ph7_result_value(pCtx,apArg[0]);
	return PH7_OK;
}
/* DOMNode::insertBefore(DOMNode $node, ?DOMNode $child = null): DOMNode --
 * a reference node that is not a child of the receiver is Not Found. */
DOM_METHOD(vm_builtin_DOMNode_insertBefore)
{
	phl_domnode *pPar = DomThisNode(pCtx);
	phl_domnode *pNew = nArg > 0 ? DomObjArg(apArg[0]) : 0;
	phl_domnode *pRef = (nArg > 1 && !ph7_value_is_null(apArg[1])) ? DomObjArg(apArg[1]) : 0;
	xmlNodePtr pParent,pChild,pAnchor;
	int iErr,rc;
	if( pPar == 0 || pNew == 0 ){
		return DomThrow(pCtx,DOM_ERR_NOT_FOUND);
	}
	pParent = (xmlNodePtr)pPar->pNode;
	pChild = (xmlNodePtr)pNew->pNode;
	pAnchor = pRef ? (xmlNodePtr)pRef->pNode : 0;
	if( DomMutatorScreen(pCtx,pParent,pChild,&rc) ){
		return rc;
	}
	iErr = DomLinkRefusalPre(pParent,pChild);
	if( iErr == 0 && pChild->doc == 0 && DomThisModern(pCtx) ){
		iErr = DOM_ERR_WRONG_DOC;   /* see appendChild */
	}
	if( iErr == 0 ){
		iErr = DomLinkCycle(pParent,pChild);
	}
	/* Between the screens, and BEFORE the reference-membership refusal: an
	 * empty fragment answers its warning even against a reference node that
	 * is no child of the receiver. */
	if( iErr == 0 && DomIsFragment(pChild) && pChild->children == 0
	 && !DomThisModern(pCtx) ){
		return DomFragEmpty(pCtx);
	}
	if( iErr == 0 ){
		iErr = DomAttrRecvKind(pParent,pChild);
	}
	/* An attribute lands on an ELEMENT or nowhere, and php answers that
	 * Hierarchy refusal BEFORE the reference-membership one -- a fragment
	 * receiver with an attribute argument and a foreign reference is
	 * Hierarchy, not Not Found. */
	if( iErr == 0 && pChild->type == XML_ATTRIBUTE_NODE
	 && pParent->type != XML_ELEMENT_NODE ){
		iErr = DOM_ERR_HIERARCHY;
	}
	if( iErr == 0 && pAnchor && pAnchor->parent != pParent ){
		iErr = DOM_ERR_NOT_FOUND;
	}
	if( iErr == DOM_ERR_HIERARCHY && pAnchor && pAnchor->parent != pParent
	 && DomThisModern(pCtx)
	 && (pParent->type == XML_ELEMENT_NODE || pParent->type == XML_DOCUMENT_FRAG_NODE
	  || pParent->type == XML_DOCUMENT_NODE || pParent->type == XML_HTML_DOCUMENT_NODE) ){
		/* php 8.4's tree runs the spec's pre-insert order: once the receiver
		 * can have children at all and the node is of this document, a
		 * reference that is not a child is Not Found BEFORE the ancestor and
		 * node-kind rules -- so `$el->insertBefore($el, $el)` is Not Found
		 * there, where the 2004 tree answers Hierarchy. */
		iErr = DOM_ERR_NOT_FOUND;
	}
	if( iErr ){
		return DomThrow(pCtx,iErr);
	}
	if( DomThisModern(pCtx) ){
		/* asked with the reference as given, before the self-reference slide */
		const char *zMsg = DomModernDocRule(pParent,pChild,pAnchor,0);
		if( zMsg ){
			return DomThrowSentence(pCtx,DOM_ERR_HIERARCHY,zMsg);
		}
	}
	if( pAnchor == pChild ){
		/* A node inserted before ITSELF goes before its own next sibling, as
		 * php's insertBefore reads it: in place, or appended when it is the
		 * last -- never a sibling of itself. */
		pAnchor = pChild->next;
	}
	/* The constructed-node adoption, before ANY of the insertion tails --
	 * php's order, so even an argument the sibling Error is about to strand
	 * detached comes out of the call owned by this document. */
	DomAdoptIntoRecv(pCtx,apArg[0],pNew);
	if( pChild->type == XML_ATTRIBUTE_NODE ){
		/*
		 * The attribute half, with insertBefore's own tails. A NULL reference
		 * is the append spelling and attaches (the same-name displacement
		 * included). A reference that is itself an ATTRIBUTE of the receiver
		 * really does mean "before": the argument enters the property list at
		 * the reference's position. Any other reference runs the DISPLACEMENT
		 * and then fails the sibling link, php's own order, so
		 * `$el->insertBefore($attr, $child)` on an element carrying `k="old"`
		 * LOSES the old attribute, attaches nothing, and raises the plain
		 * Error the self-sibling splice raises.
		 */
		xmlAttrPtr pAttr = (xmlAttrPtr)pChild;
		xmlAttrPtr pOld;
		if( pAnchor == 0 ){
			return DomMutatorAttrAttach(pCtx,pPar,pNew,apArg[0]);
		}
		pOld = DomAttrByNs(pParent,pAttr->ns ? pAttr->ns->href : 0,(const char *)pAttr->name);
		if( pOld && pOld != pAttr ){
			DomAttrGoing((xmlNodePtr)pOld);
			xmlUnlinkNode((xmlNodePtr)pOld);
			DomOrphanAdd(pPar->pShell,(xmlNodePtr)pOld);
		}
		if( pAnchor->type != XML_ATTRIBUTE_NODE || pAnchor == (xmlNodePtr)pOld ){
			/* The argument is UNLINKED before the sibling link fails -- php's
			 * own order, so `$r->insertBefore($cAttr, $child)` costs the other
			 * element its attribute and attaches nothing here. The link fails
			 * for a non-attribute reference, and for a reference the
			 * displacement just took -- php frees it and the sibling link then
			 * refuses. */
			DomAttrDetach(pNew->pShell,pAttr);
			DomOrphanAdd(pNew->pShell,(xmlNodePtr)pAttr);
			return PH7_VmThrowException(pCtx,"Error",
				"Cannot add newnode as the previous sibling of refnode");
		}
		DomAttrDetach(pNew->pShell,pAttr);
		DomAttrLinkBefore(pParent,pAttr,(xmlAttrPtr)pAnchor);
		DomNsAttrArrive(pParent,pAttr);
		ph7_result_value(pCtx,apArg[0]);
		return PH7_OK;
	}
	if( pAnchor && pAnchor->type == XML_ATTRIBUTE_NODE ){
		/*
		 * A non-attribute argument against an ATTRIBUTE reference: php hands
		 * the pair to xmlAddPrevSibling, which UNLINKS the argument and then
		 * splices it into the PROPERTY chain -- state no serializer or
		 * childNodes walk ever shows, whose exact shape is libxml's version's.
		 * The bytes agree when PHL simply DETACHES the argument and answers
		 * it; the one detail php answers differently afterwards is recorded in
		 * Recorded (the argument's `parentNode` reads the receiver there).
		 */
		DomDetach(pNew->pShell,pChild);
		DomOrphanAdd(pNew->pShell,pChild);
		ph7_result_value(pCtx,apArg[0]);
		return PH7_OK;
	}
	if( DomIsFragment(pChild) ){
		/* An EMPTY fragment answered its warning above, before the reference
		 * screen -- php's order (the 2004 tree's; php 8.4's has none). */
		xmlNodePtr pFirst;
		pFirst = DomFragMove(pNew->pShell,pParent,pChild,pAnchor);
		return DomFragAnswer(pCtx,pPar,pFirst,apArg[0]);
	}
	DomDetach(pNew->pShell,pChild);
	if( pAnchor ){
		DomLinkBefore(pParent,pChild,pAnchor);
	}else{
		DomLinkLast(pParent,pChild);
	}
	DomNsOnInsertEx(pPar->pShell,pChild,0);
	ph7_result_value(pCtx,apArg[0]);
	return PH7_OK;
}
/* DOMNode::removeChild(DOMNode $child): DOMNode */
DOM_METHOD(vm_builtin_DOMNode_removeChild)
{
	phl_domnode *pPar = DomThisNode(pCtx);
	phl_domnode *pChd = nArg > 0 ? DomObjArg(apArg[0]) : 0;
	xmlNodePtr pChild;
	if( pPar == 0 || pChd == 0 ){
		return DomThrow(pCtx,DOM_ERR_NOT_FOUND);
	}
	pChild = (xmlNodePtr)pChd->pNode;
	/* php's membership test is `no children at all, or the parent pointer
	 * disagrees` -- which lets an ATTACHED ATTRIBUTE through (its libxml
	 * parent IS the element), so removeChild really does remove an attribute
	 * -- but only from an element that has at least one real child; on a
	 * childless one the same attribute is Not Found. (An entity reference's
	 * child fails the parent test: its parent is the DTD.) */
	if( ((xmlNodePtr)pPar->pNode)->children == 0
	 || pChild->parent != (xmlNodePtr)pPar->pNode ){
		return DomThrow(pCtx,DOM_ERR_NOT_FOUND);
	}
	/* ...and only THEN the read-only refusal, php's order: an entity
	 * reference's child is Not Found territory never reached, while
	 * `$ownerless->removeChild($its->child)` is the No Modification
	 * refusal. */
	if( DomNodeReadOnly((xmlNodePtr)pPar->pNode) ){
		return DomThrow(pCtx,DOM_ERR_NO_MOD);
	}
	DomAttrGoing(pChild);
	xmlUnlinkNode(pChild);
	DomOrphanAdd(pChd->pShell,pChild);
	ph7_result_value(pCtx,apArg[0]);
	return PH7_OK;
}
/* DOMNode::replaceChild(DOMNode $node, DOMNode $child): DOMNode -- answers the
 * node it replaced, which is the SECOND argument. */
DOM_METHOD(vm_builtin_DOMNode_replaceChild)
{
	phl_domnode *pPar = DomThisNode(pCtx);
	phl_domnode *pNew = nArg > 1 ? DomObjArg(apArg[0]) : 0;
	phl_domnode *pOld = nArg > 1 ? DomObjArg(apArg[1]) : 0;
	xmlNodePtr pParent,pChild,pVictim;
	int iErr;
	if( pPar == 0 || pNew == 0 || pOld == 0 ){
		return DomThrow(pCtx,DOM_ERR_NOT_FOUND);
	}
	pParent = (xmlNodePtr)pPar->pNode;
	pChild = (xmlNodePtr)pNew->pNode;
	pVictim = (xmlNodePtr)pOld->pNode;
	/*
	 * php's replaceChild, in its own order (dom_node_replace_child) -- and it
	 * disagrees with appendChild's twice. The document screen answers FIRST (a
	 * text receiver or a read-only receiver with a foreign argument is Wrong
	 * Document here, where appendChild answers false and No Modification).
	 * Then the two silent-false answers: the invalid-children receiver and the
	 * CHILDLESS one -- nothing to replace, and php says nothing at all, even
	 * for an attribute or a document argument. Then the shared insertion
	 * validity: read-only, the ancestor cycle, the attribute receiver's
	 * child-kind rule, an attribute argument's element-only rule, the
	 * document-as-child rule. Then a rule of replaceChild's OWN: old and new
	 * must be attributes TOGETHER or not at all -- so an attribute argument
	 * against a foreign ATTRIBUTE victim reads Not Found from the membership
	 * check (both are attributes, the pair passes) while an element argument
	 * against the same victim is Hierarchy. The victim's membership answers
	 * last.
	 */
	if( pChild->doc != pParent->doc && pChild->doc != 0 ){
		return DomThrow(pCtx,DOM_ERR_WRONG_DOC);
	}
	if( !DomChildrenValid(pParent) || pParent->children == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( DomNodeReadOnly(pParent)
	 || (pChild->parent && DomNodeReadOnly(pChild->parent)) ){
		return DomThrow(pCtx,DOM_ERR_NO_MOD);
	}
	iErr = DomLinkCycle(pParent,pChild);
	if( iErr == 0 ){
		iErr = DomAttrRecvKind(pParent,pChild);
	}
	if( iErr == 0 && pChild->type == XML_ATTRIBUTE_NODE
	 && pParent->type != XML_ELEMENT_NODE ){
		iErr = DOM_ERR_HIERARCHY;
	}
	if( iErr == 0
	 && (pChild->type == XML_DOCUMENT_NODE || pChild->type == XML_HTML_DOCUMENT_NODE) ){
		iErr = DOM_ERR_HIERARCHY;
	}
	if( iErr == 0
	 && (pChild->type == XML_ATTRIBUTE_NODE) != (pVictim->type == XML_ATTRIBUTE_NODE) ){
		iErr = DOM_ERR_HIERARCHY;
	}
	if( iErr == 0 && pVictim->parent != pParent ){
		iErr = DOM_ERR_NOT_FOUND;
	}
	if( iErr ){
		return DomThrow(pCtx,iErr);
	}
	if( DomThisModern(pCtx) ){
		const char *zMsg = DomModernDocRule(pParent,pChild,pVictim,1);
		if( zMsg ){
			return DomThrowSentence(pCtx,DOM_ERR_HIERARCHY,zMsg);
		}
	}
	/* The constructed-node adoption, php's "document assignment" step. */
	DomAdoptIntoRecv(pCtx,apArg[0],pNew);
	if( DomIsFragment(pChild) ){
		/* No empty-fragment refusal here, unlike the other two: php REMOVES the
		 * old child and inserts nothing, and answers it as any replaceChild
		 * does. */
		DomFragMove(pNew->pShell,pParent,pChild,pVictim);
		DomAttrGoing(pVictim);
		xmlUnlinkNode(pVictim);
		DomOrphanAdd(pOld->pShell,pVictim);
		ph7_result_value(pCtx,apArg[1]);
		return PH7_OK;
	}
	if( pChild != pVictim && pChild->type == XML_ATTRIBUTE_NODE ){
		/* Both sides are attributes (the XOR above let them through): the swap
		 * happens in the PROPERTY list, at the victim's position, with NO
		 * same-name displacement -- php hands the pair to xmlReplaceNode
		 * as-is, so a duplicate name is the caller's to answer for. */
		DomAttrDetach(pNew->pShell,(xmlAttrPtr)pChild);
		DomAttrLinkBefore(pParent,(xmlAttrPtr)pChild,(xmlAttrPtr)pVictim);
		DomAttrGoing(pVictim);
		xmlUnlinkNode(pVictim);
		DomOrphanAdd(pOld->pShell,pVictim);
		DomNsAttrArrive(pParent,(xmlAttrPtr)pChild);
	}else if( pChild != pVictim ){
		DomDetach(pNew->pShell,pChild);
		DomLinkBefore(pParent,pChild,pVictim);
		DomAttrGoing(pVictim);
		xmlUnlinkNode(pVictim);
		DomOrphanAdd(pOld->pShell,pVictim);
		DomNsOnInsertEx(pPar->pShell,pChild,0);
	}
	ph7_result_value(pCtx,apArg[1]);
	return PH7_OK;
}
/* ===== The 8.3 parent/child-node family (DOMParentNode / DOMChildNode) ===== */

/*
 * The name a TypeError prints for a value that is neither a DOMNode nor a
 * string: the CLASS of an object, php's type keyword for anything else --
 * the same rendering DomWriteText uses for a typed property store.
 */
static const char * DomGivenName(ph7_value *pVal,char *zBuf,sxu32 nBuf)
{
	if( pVal && (pVal->iFlags & MEMOBJ_OBJ) ){
		ph7_class_instance *pObj = (ph7_class_instance *)pVal->x.pOther;
		SyBufferFormat(zBuf,nBuf,"%z",&pObj->pClass->sDisp);
		return zBuf;
	}
	if( pVal == 0 || (pVal->iFlags & MEMOBJ_NULL) ){
		return "null";
	}
	return ph7_type_name(pVal);
}
/*
 * Which of the two node trees the receiver belongs to, as the base class every
 * argument must be under.  php declares these methods TWICE -- once on the 2004
 * classes taking `DOMNode|string`, once on the 8.4 ones taking `Dom\Node|string`
 * -- and the two never mix: a DOMElement handed to `Dom\Element::before()` is
 * refused by type, and a `Dom\Element` handed to `DOMElement::before()` is too.
 * The receiver's own tree is the whole answer, so the family is read off $this
 * and not off the document, which a fragment's receiver may not have.
 */
static ph7_class * DomModernNodeClass(ph7_context *pCtx)
{
	return PH7_VmExtractClass(pCtx->pVm,"Dom\\Node",sizeof("Dom\\Node")-1,FALSE,0);
}
static int DomRecvIsModern(ph7_context *pCtx)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	ph7_class *pModern = DomModernNodeClass(pCtx);
	return pThis != 0 && pModern != 0 && PH7_VmInstanceOf(pThis->pClass,pModern);
}
/* DomCollClass asked of the RECEIVER: php picks the collection class by the
 * receiver's own family, which a node no real document owns -- a doctype from
 * Dom\Implementation, held by a scratch document that carries no family --
 * still has. */
static const char * DomCollClassFor(ph7_context *pCtx,ph7_class_instance *pDoc,
	const char *zLegacy,const char *zModern)
{
	if( DomRecvIsModern(pCtx) ){
		return zModern;
	}
	return DomCollClass(pDoc,zLegacy,zModern);
}
static ph7_class * DomArgNodeBase(ph7_context *pCtx,const char **pzName)
{
	if( DomRecvIsModern(pCtx) ){
		*pzName = "Dom\\Node";
		return DomModernNodeClass(pCtx);
	}
	*pzName = "DOMNode";
	return PH7_VmExtractClass(pCtx->pVm,"DOMNode",sizeof("DOMNode")-1,FALSE,0);
}
/*
 * php's variadic screen for the 8.0 insertion methods: every argument must be
 * a DOMNode or a STRING (nothing coerces -- an int is refused where an
 * ordinary `string $data` parameter would take it), the WHOLE list is checked
 * before anything else runs, and the TypeError names the position with no
 * parameter name, because many values share the one variadic formal.  The
 * method name it prints is the DECLARING class's (`DOMCharacterData::before()`
 * for a comment), which is what pCtx->pFunc->sName already carries.
 * Answers 0 when every argument passed, non-zero after raising.
 */
static int DomNodesScreen(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zBase = "DOMNode";
	ph7_class *pNodeCls = DomArgNodeBase(pCtx,&zBase);
	int i;
	for( i = 0 ; i < nArg ; i++ ){
		ph7_value *pVal = apArg[i];
		char zBuf[128];
		if( pVal->iFlags & MEMOBJ_OBJ ){
			ph7_class_instance *pObj = (ph7_class_instance *)pVal->x.pOther;
			if( pNodeCls && PH7_VmInstanceOf(pObj->pClass,pNodeCls) ){
				continue;
			}
		}else if( pVal->iFlags & MEMOBJ_STRING ){
			continue;
		}
		PH7_VmThrowException(pCtx,"TypeError",
			"%z(): Argument #%d must be of type %s|string, %s given",
			&pCtx->pFunc->sName,i+1,zBase,DomGivenName(pVal,zBuf,sizeof(zBuf)));
		return -1;
	}
	return 0;
}
/*
 * php's "convert nodes into a node" (dom_zvals_to_single_node), transcribed
 * with its ONE-argument shortcut: a single node argument is handed through
 * whole -- nothing is unlinked, every check waits for the insertion -- while
 * two or more arguments really are appended one by one into an internal
 * fragment.  The difference is observable twice over.  A refusal DURING that
 * conversion (another document's node, a document, an attribute) leaves every
 * argument already converted DETACHED -- `$b->append($a, $attr)` costs the
 * tree its $a -- and a refusal at the final insertion (the receiver was in
 * the converted set) leaves ALL of them detached, which is how
 * `$b->append($a, $b)` empties <r> of both children where `$r->append($r)`,
 * one argument, moves nothing at all.  The CYCLE is checked only against the
 * conversion fragment (i.e. never fails there), NOT against the receiver --
 * that waits for the insertion step.
 *
 * The converted list is built in pList (xmlNodePtr entries, in order).  Every
 * node it takes is detached and parked in the receiver's orphan set, where a
 * failure leaves it alive for whatever PHP variable still wraps it -- php
 * frees the unwrapped ones instead, which no program can see.  A fragment
 * argument is emptied INTO the list (php unpacks it), so it stays empty even
 * when a later argument is refused.  Answers 0, or non-zero after raising.
 */
static int DomNodesConvert(ph7_context *pCtx,phl_xmldoc *pShell,xmlNodePtr pParent,
	int nArg,ph7_value **apArg,SySet *pList,int *pRc)
{
	ph7_class_instance *pDstHolder = DomThisDoc(pCtx);
	int i;
	for( i = 0 ; i < nArg ; i++ ){
		phl_domnode *pNd;
		xmlNodePtr pNode;
		ph7_class_instance *pSrcHolder;
		if( (apArg[i]->iFlags & MEMOBJ_OBJ) == 0 ){
			int nLen = 0;
			const char *zText = ph7_value_to_string(apArg[i],&nLen);
			pNode = xmlNewDocTextLen(pParent->doc,(const xmlChar *)zText,nLen);
			if( pNode ){
				DomOrphanAdd(pShell,pNode);
				SySetPut(pList,(const void *)&pNode);
			}
			continue;
		}
		pNd = DomObjArg(apArg[i]);
		if( pNd == 0 ){
			/* A DOMNode-classed object with no node behind it. php's refusal
			 * ignores strictErrorChecking. */
			*pRc = DomThrowAlways(pCtx,DOM_ERR_INVALID_STATE);
			return -1;
		}
		pNode = (xmlNodePtr)pNd->pNode;
		if( pNode->doc != pParent->doc ){
			/* No adoption in the modern family: a constructed node's NULL
			 * document is a mismatch like any other and refuses -- only the
			 * OWNERLESS-to-OWNERLESS pair (both NULL) passes. */
			*pRc = DomThrowVoid(pCtx,DOM_ERR_WRONG_DOC);
			return -1;
		}
		/* Same document, possibly different HOLDER: two constructed trees
		 * merging. The wrappers move to the receiver's cache so identity
		 * keeps answering. */
		pSrcHolder = DomObjArgDoc(apArg[i]);
		if( pSrcHolder != pDstHolder ){
			DomAdoptWrappers(pCtx->pVm,pSrcHolder,pDstHolder,pShell,pNode);
			pNd->pShell = pShell;
		}
		if( pNode->type == XML_DOCUMENT_NODE || pNode->type == XML_HTML_DOCUMENT_NODE
		 || pNode->type == XML_ATTRIBUTE_NODE ){
			*pRc = DomThrowVoid(pCtx,DOM_ERR_HIERARCHY);
			return -1;
		}
		if( DomIsFragment(pNode) ){
			xmlNodePtr pChild = pNode->children;
			while( pChild ){
				xmlNodePtr pNext = pChild->next;
				xmlUnlinkNode(pChild);
				DomOrphanAdd(pShell,pChild);
				SySetPut(pList,(const void *)&pChild);
				pChild = pNext;
			}
			pNode->children = pNode->last = 0;
			continue;
		}
		DomDetach(pNd->pShell,pNode);
		DomOrphanAdd(pShell,pNode);
		SySetPut(pList,(const void *)&pNode);
	}
	return 0;
}
static int DomListHas(SySet *pList,xmlNodePtr pNode)
{
	xmlNodePtr *apNode = (xmlNodePtr *)SySetBasePtr(pList);
	sxu32 n;
	for( n = 0 ; n < SySetUsed(pList) ; ++n ){
		if( apNode[n] == pNode ){
			return 1;
		}
	}
	return 0;
}
/*
 * php's pre-insertion validity for what conversion produced, against the REAL
 * parent this time.  For a single node argument this is where every check
 * runs -- another document before the kind-or-ancestor Hierarchy refusal, the
 * same order the conversion pass uses -- and for a converted list the only
 * question left is whether the receiver is now INSIDE the set (its ancestor
 * chain passes through a detached argument).  Note what php never checks on
 * this path: a document receiver takes a second root element and bare text
 * without complaint, so the document it writes may not be well-formed XML --
 * measured, and matched.
 */
static int DomInsertValidity(xmlNodePtr pParent,xmlNodePtr pSingle,SySet *pList)
{
	xmlNodePtr p;
	if( pParent->type != XML_ELEMENT_NODE && pParent->type != XML_DOCUMENT_FRAG_NODE
	 && pParent->type != XML_DOCUMENT_NODE && pParent->type != XML_HTML_DOCUMENT_NODE ){
		/* php's step 1, ahead of everything: only a document, a fragment or an
		 * element takes children here, so `$text->before($x)` on a text node
		 * inside an ATTRIBUTE is Hierarchy, whatever $x is. */
		return DOM_ERR_HIERARCHY;
	}
	if( pSingle ){
		if( pSingle->doc != pParent->doc ){
			return DOM_ERR_WRONG_DOC;
		}
		if( pSingle->type == XML_DOCUMENT_NODE || pSingle->type == XML_HTML_DOCUMENT_NODE
		 || pSingle->type == XML_ATTRIBUTE_NODE ){
			return DOM_ERR_HIERARCHY;
		}
		for( p = pParent ; p ; p = p->parent ){
			if( p == pSingle ){
				return DOM_ERR_HIERARCHY;
			}
		}
		return 0;
	}
	for( p = pParent ; p ; p = p->parent ){
		if( DomListHas(pList,p) ){
			return DOM_ERR_HIERARCHY;
		}
	}
	return 0;
}
/*
 * php 8.4's tree also enforces the WHATWG pre-insertion validity a DOCUMENT
 * parent carries, which the 2004 one never has: `$doc->append($el)` on a
 * document that already has a root is a Hierarchy refusal under `Dom\Document`
 * and a silent second root under DOMDocument, and the two trees are measured
 * side by side. Four prose sentences, none of them a level-2 code's name:
 *
 *   text (a CDATA section and a plain string argument included) -- never;
 *   an element -- not when the document already has one, and not anywhere a
 *     document type would end up FOLLOWING it;
 *   a document type -- not when the document already has one, and not anywhere
 *     an element already precedes.
 *
 * Every count is taken over the document's children AS THEY STAND, before
 * replaceChildren drops them and before replaceWith unlinks its receiver, so
 * replacing a document's only element with that same element is refused rather
 * than being the no-op the tree shape would allow.
 */
static const char * DomDocChildRefusal(xmlNodePtr pDoc,xmlNodePtr pRef,
	xmlNodePtr pSingle,SySet *pList)
{
	xmlNodePtr *apNode = (xmlNodePtr *)SySetBasePtr(pList);
	sxu32 nNode = pSingle ? 1 : SySetUsed(pList);
	int nElem = 0,nType = 0;
	xmlNodePtr p;
	sxu32 n;
	if( pDoc->type != XML_DOCUMENT_NODE && pDoc->type != XML_HTML_DOCUMENT_NODE ){
		return 0;
	}
	for( p = pDoc->children ; p ; p = p->next ){
		if( p->type == XML_ELEMENT_NODE ){
			nElem++;
		}else if( p->type == XML_DTD_NODE ){
			nType++;
		}
	}
	for( n = 0 ; n < nNode ; ++n ){
		xmlNodePtr pNode = pSingle ? pSingle : apNode[n];
		if( pNode->type == XML_TEXT_NODE || pNode->type == XML_CDATA_SECTION_NODE ){
			return "Cannot insert text as a child of a document";
		}
		if( pNode->type == XML_ELEMENT_NODE ){
			if( nElem > 0 ){
				return "Cannot have more than one element child in a document";
			}
			for( p = pRef ; p ; p = p->next ){
				if( p->type == XML_DTD_NODE ){
					return "Document types must be the first child in a document";
				}
			}
			nElem++;
		}else if( pNode->type == XML_DTD_NODE ){
			if( nType > 0 ){
				return "Cannot have more than one document type";
			}
			for( p = pDoc->children ; p && p != pRef ; p = p->next ){
				if( p->type == XML_ELEMENT_NODE ){
					return "Document types must be the first child in a document";
				}
			}
			nType++;
		}
	}
	return 0;
}
/*
 * A DOCTYPE reaching appendChild.
 *
 * It is the only insertion door that refuses one: insertBefore and
 * replaceChild take a second doctype without a word on BOTH trees, measured
 * against php on all three doors.
 *
 * The two trees then ask different questions, and neither answer is the
 * other's:
 *
 *   * The 2004 door asks whether the receiver's DOCUMENT already declares an
 *     INTERNAL SUBSET. So it refuses from an ELEMENT receiver too -- the
 *     receiver's kind is not part of the question, only its document's slot --
 *     and a first doctype installed by insertBefore, which never writes that
 *     slot (see DomDtdBecomeSubset), is invisible here and leaves a second one
 *     accepted. Re-appending the document's OWN subset is not a second one.
 *   * php 8.4's tree asks the WHATWG pre-insertion question over the
 *     document's CHILDREN instead -- so the insertBefore-installed doctype
 *     that the older door misses IS counted -- and states a sentence of its
 *     own for a receiver that is no document at all.
 */
static const char * DomDtdInsertRefusal(ph7_context *pCtx,xmlNodePtr pParent,
	xmlNodePtr pChild)
{
	int bDoc;
	if( pChild->type != XML_DTD_NODE && pChild->type != XML_DOCUMENT_TYPE_NODE ){
		return 0;
	}
	bDoc = (pParent->type == XML_DOCUMENT_NODE || pParent->type == XML_HTML_DOCUMENT_NODE);
	if( DomRecvIsModern(pCtx) ){
		SySet sEmpty;
		const char *zMsg;
		if( !bDoc ){
			return "Cannot insert a document type into anything other than a document";
		}
		/* The variadic family's own rule, asked for a single node landing at
		 * the END -- which is what makes a doctype appended after the root
		 * element the "first child" refusal rather than the count's. */
		SySetInit(&sEmpty,&pCtx->pVm->sAllocator,sizeof(xmlNodePtr));
		zMsg = DomDocChildRefusal(pParent,0,pChild,&sEmpty);
		SySetRelease(&sEmpty);
		return zMsg;
	}
	{
		xmlDocPtr pDoc = bDoc ? (xmlDocPtr)pParent : pParent->doc;
		if( pDoc && pDoc->intSubset && (xmlNodePtr)pDoc->intSubset != pChild ){
			return "A document may only contain one document type";
		}
	}
	return 0;
}
/*
 * The insertion itself (php's dom_insert_node_list_unchecked): everything in
 * pList goes before pRef -- at the end when NULL -- in order.  A list node
 * came through the conversion fragment, so its namespace reconcile is the
 * DEEP one (dom_reconcile_ns_list); a single node is php's dom_reconcile_ns,
 * the shallow appendChild rule.  A single node inserted before ITSELF slides
 * the reference to its next sibling first (the spec's step 3), which is what
 * makes `$r->prepend($r->firstChild)` a no-op instead of a cycle.
 */
static void DomNodesPlace(phl_xmldoc *pShell,xmlNodePtr pParent,xmlNodePtr pRef,SySet *pList)
{
	xmlNodePtr *apNode = (xmlNodePtr *)SySetBasePtr(pList);
	sxu32 n;
	for( n = 0 ; n < SySetUsed(pList) ; ++n ){
		xmlNodePtr pNode = apNode[n];
		DomDetach(pShell,pNode);
		if( pRef ){
			DomLinkBefore(pParent,pNode,pRef);
		}else{
			DomLinkLast(pParent,pNode);
		}
		DomNsOnInsertEx(pShell,pNode,1);
	}
}
/*
 * DOMParentNode::append / prepend / replaceChildren -- one body, three
 * insertion points.  php declares all three `void`, so a refusal in the
 * non-strict mode is a warning and NOTHING is answered (DomThrowVoid).
 */
#define DOM_PN_APPEND   0
#define DOM_PN_PREPEND  1
#define DOM_PN_REPLACE  2
static int DomParentNodeInsert(ph7_context *pCtx,int nArg,ph7_value **apArg,int iMode)
{
	phl_domnode *pPar = DomThisNode(pCtx);
	phl_domnode *pOne = 0;
	xmlNodePtr pParent,pSingle = 0,pRef = 0;
	SySet sList;
	int iErr,rc = PH7_OK;
	if( DomNodesScreen(pCtx,nArg,apArg) || pPar == 0 ){
		return PH7_OK;
	}
	pParent = (xmlNodePtr)pPar->pNode;
	SySetInit(&sList,&pCtx->pVm->sAllocator,sizeof(xmlNodePtr));
	if( nArg == 1 && (apArg[0]->iFlags & MEMOBJ_OBJ) != 0 ){
		/* The one-argument shortcut: the node itself, unconverted.  A shell
		 * with no node behind it is php's SILENT no-op here (the pre-insert
		 * NULL guard), where the multi-argument conversion raises Invalid
		 * State -- one more face of the shortcut. */
		pOne = DomObjArg(apArg[0]);
		if( pOne == 0 ){
			return PH7_OK;
		}
		pSingle = (xmlNodePtr)pOne->pNode;
	}else if( DomNodesConvert(pCtx,pPar->pShell,pParent,nArg,apArg,&sList,&rc) ){
		SySetRelease(&sList);
		return rc;
	}
	iErr = DomInsertValidity(pParent,pSingle,&sList);
	if( iErr ){
		SySetRelease(&sList);
		return DomThrowVoid(pCtx,iErr);
	}
	if( DomRecvIsModern(pCtx) ){
		/* prepend lands before the first child; append and replaceChildren both
		 * land at the end, the latter over an emptied document -- and the count
		 * the rule asks for is still the one taken before the drop. */
		const char *zMsg = DomDocChildRefusal(pParent,
			iMode == DOM_PN_PREPEND ? pParent->children : 0,pSingle,&sList);
		if( zMsg ){
			SySetRelease(&sList);
			return DomThrowSentence(pCtx,DOM_ERR_HIERARCHY,zMsg);
		}
	}
	if( pOne ){
		/* The single-node shortcut skipped the conversion, so it re-homes its
		 * wrappers here: an ownerless argument merging into an ownerless
		 * receiver (the only mismatch the validity lets through). */
		DomAdoptIntoRecv(pCtx,apArg[0],pOne);
	}
	if( iMode == DOM_PN_REPLACE ){
		/* Every remaining child goes -- through the wrapper-preserving drop a
		 * content write uses, so a PHP variable holding one keeps a live
		 * detached node rather than a dangling pointer.  After the validity
		 * check, as php orders it. */
		DomDropChildren(pCtx,pPar->pShell,pParent);
	}else if( iMode == DOM_PN_PREPEND ){
		/* The first child AFTER conversion has emptied the set out of the
		 * tree -- and never a member of the set. */
		pRef = pParent->children;
	}
	if( pSingle ){
		if( DomIsFragment(pSingle) ){
			/* A single fragment splices -- silently even when EMPTY, unlike
			 * appendChild's warning. */
			DomFragMove(pOne->pShell,pParent,pSingle,pRef);
		}else{
			if( pRef == pSingle ){
				pRef = pSingle->next;
			}
			DomDetach(pOne->pShell,pSingle);
			if( pRef ){
				DomLinkBefore(pParent,pSingle,pRef);
			}else{
				DomLinkLast(pParent,pSingle);
			}
			DomNsOnInsertEx(pPar->pShell,pSingle,0);
		}
	}else{
		DomNodesPlace(pPar->pShell,pParent,pRef,&sList);
	}
	SySetRelease(&sList);
	return PH7_OK;
}
DOM_METHOD(vm_builtin_Dom_append)
{
	return DomParentNodeInsert(pCtx,nArg,apArg,DOM_PN_APPEND);
}
DOM_METHOD(vm_builtin_Dom_prepend)
{
	return DomParentNodeInsert(pCtx,nArg,apArg,DOM_PN_PREPEND);
}
DOM_METHOD(vm_builtin_Dom_replaceChildren)
{
	return DomParentNodeInsert(pCtx,nArg,apArg,DOM_PN_REPLACE);
}
/*
 * Is this xmlNodePtr one of the ARGUMENT nodes?  The viable-sibling walks ask
 * it about tree nodes, so only object arguments can match -- php's
 * dom_is_node_in_list does the same walk over the zval list.
 */
static int DomArgListHasNode(int nArg,ph7_value **apArg,xmlNodePtr pNode)
{
	int i;
	for( i = 0 ; i < nArg ; i++ ){
		phl_domnode *pNd = DomObjArg(apArg[i]);
		if( pNd && (xmlNodePtr)pNd->pNode == pNode ){
			return 1;
		}
	}
	return 0;
}
/*
 * DOMChildNode::before / after / replaceWith -- php's WHATWG transcription
 * (dom_parent_node_before/after, dom_child_replace_with), sharing the parent
 * side's conversion machinery.  The order is the measurable part: the TYPE
 * screen runs first even for a node with no parent; a parentless receiver
 * then returns in SILENCE -- around an argument that could never be inserted
 * -- and only then does conversion run, with the same mid-list detachment the
 * parent side has.  The reference sibling ("viable") is the nearest sibling
 * NOT in the argument set, read before anything moves; the insertion point is
 * derived from it after conversion, so a set member that was also the first
 * child no longer counts.
 */
#define DOM_CN_BEFORE   0
#define DOM_CN_AFTER    1
#define DOM_CN_REPLACE  2
static int DomChildNodeOp(ph7_context *pCtx,int nArg,ph7_value **apArg,int iMode)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	phl_domnode *pOne = 0;
	xmlNodePtr pThis,pParent,pViable,pRef,pSingle = 0;
	SySet sList;
	int iErr,rc = PH7_OK;
	if( DomNodesScreen(pCtx,nArg,apArg) || pNd == 0 ){
		return PH7_OK;
	}
	pThis = (xmlNodePtr)pNd->pNode;
	pParent = pThis->parent;
	if( pParent == 0 ){
		return PH7_OK;
	}
	if( iMode == DOM_CN_REPLACE
	 && (DomNodeReadOnly(pThis) || DomNodeReadOnly(pParent)) ){
		/* replaceWith carries the read-only refusal (it REMOVES the receiver)
		 * where before/after do not: a text child of a constructed ownerless
		 * element takes before() and refuses replaceWith(). The parentless
		 * silence above still answers first -- a constructed ROOT is a silent
		 * no-op, not this refusal. */
		return DomThrowVoid(pCtx,DOM_ERR_NO_MOD);
	}
	if( iMode == DOM_CN_BEFORE ){
		pViable = pThis->prev;
		while( pViable && DomArgListHasNode(nArg,apArg,pViable) ){
			pViable = pViable->prev;
		}
	}else{
		pViable = pThis->next;
		while( pViable && DomArgListHasNode(nArg,apArg,pViable) ){
			pViable = pViable->next;
		}
	}
	SySetInit(&sList,&pCtx->pVm->sAllocator,sizeof(xmlNodePtr));
	if( nArg == 1 && (apArg[0]->iFlags & MEMOBJ_OBJ) != 0 ){
		pOne = DomObjArg(apArg[0]);
		if( pOne == 0 ){
			return PH7_OK;
		}
		pSingle = (xmlNodePtr)pOne->pNode;
	}else if( DomNodesConvert(pCtx,pNd->pShell,pParent,nArg,apArg,&sList,&rc) ){
		SySetRelease(&sList);
		return rc;
	}
	iErr = DomInsertValidity(pParent,pSingle,&sList);
	if( iErr ){
		SySetRelease(&sList);
		return DomThrowVoid(pCtx,iErr);
	}
	if( DomRecvIsModern(pCtx) ){
		/* before() lands where the viable previous sibling ends; after() and
		 * replaceWith() both land at the viable next one -- replaceWith over a
		 * receiver still linked, which is what refuses a root replaced by an
		 * element. */
		const char *zMsg = DomDocChildRefusal(pParent,
			iMode == DOM_CN_BEFORE ? (pViable ? pViable->next : pParent->children)
			                       : pViable,pSingle,&sList);
		if( zMsg ){
			SySetRelease(&sList);
			return DomThrowSentence(pCtx,DOM_ERR_HIERARCHY,zMsg);
		}
	}
	if( pOne ){
		/* The single-node shortcut skipped the conversion's wrapper re-home:
		 * an ownerless argument merging into an ownerless receiver's tree, the
		 * only mismatch the validity lets through. */
		DomAdoptIntoRecv(pCtx,apArg[0],pOne);
	}
	if( iMode == DOM_CN_BEFORE ){
		/* Step 5: the viable previous sibling's NEXT -- the parent's first
		 * child when there is none -- both read after conversion. */
		pRef = pViable ? pViable->next : pParent->children;
	}else{
		pRef = pViable;
	}
	if( iMode == DOM_CN_REPLACE ){
		/* php unlinks the receiver unless conversion already took it. */
		if( pThis != pSingle && !DomListHas(&sList,pThis) ){
			xmlUnlinkNode(pThis);
			DomOrphanAdd(pNd->pShell,pThis);
		}
	}
	if( pSingle ){
		if( DomIsFragment(pSingle) ){
			DomFragMove(pOne->pShell,pParent,pSingle,pRef);
		}else{
			if( pRef == pSingle ){
				pRef = pSingle->next;
			}
			DomDetach(pOne->pShell,pSingle);
			if( pRef ){
				DomLinkBefore(pParent,pSingle,pRef);
			}else{
				DomLinkLast(pParent,pSingle);
			}
			DomNsOnInsertEx(pNd->pShell,pSingle,0);
		}
	}else{
		DomNodesPlace(pNd->pShell,pParent,pRef,&sList);
	}
	SySetRelease(&sList);
	return PH7_OK;
}
DOM_METHOD(vm_builtin_Dom_before)
{
	return DomChildNodeOp(pCtx,nArg,apArg,DOM_CN_BEFORE);
}
DOM_METHOD(vm_builtin_Dom_after)
{
	return DomChildNodeOp(pCtx,nArg,apArg,DOM_CN_AFTER);
}
DOM_METHOD(vm_builtin_Dom_replaceWith)
{
	return DomChildNodeOp(pCtx,nArg,apArg,DOM_CN_REPLACE);
}
/*
 * DOMChildNode::remove(): void -- and php's asymmetry: where before() on a
 * parentless node is a silent no-op, remove() is the Not Found refusal, in
 * whichever mode the document is in.
 */
DOM_METHOD(vm_builtin_Dom_removeSelf)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pNd == 0 ){
		return PH7_OK;
	}
	pNode = (xmlNodePtr)pNd->pNode;
	/* The read-only refusal answers BEFORE the parentless one: a constructed
	 * ownerless node -- necessarily parentless -- is No Modification Allowed
	 * here, where an owned parentless node is Not Found. */
	if( DomNodeReadOnly(pNode) || (pNode->parent && DomNodeReadOnly(pNode->parent)) ){
		return DomThrowVoid(pCtx,DOM_ERR_NO_MOD);
	}
	if( pNode->parent == 0 ){
		return DomThrowVoid(pCtx,DOM_ERR_NOT_FOUND);
	}
	DomAttrGoing(pNode);
	xmlUnlinkNode(pNode);
	DomOrphanAdd(pNd->pShell,pNode);
	return PH7_OK;
}

/* DOMNode::hasChildNodes(): bool / hasAttributes(): bool / getLineNo(): int */
DOM_METHOD(vm_builtin_DOMNode_hasChildNodes)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	ph7_result_bool(pCtx,pNd && DomNodeChildFirst((xmlNodePtr)pNd->pNode) != 0);
	return PH7_OK;
}
/* Defined with the namespace-parking machinery below: which declarations the
 * engine MINTED to bind a name, rather than the document spelling one. */
static void DomNsMarkMinted(xmlNsPtr pNs);
static int DomNsIsSpelt(xmlNsPtr pNs);
/* ...and, with them, where on the attribute map each spelt one sits: a copy
 * carries both over from the node it was made from. */
static void DomNsCopyMarks(xmlNodePtr pSrc,xmlNodePtr pDst);
/* ...and, on php 8.4's tree, the bindings the copy lost or respelled. */
static void DomNsCopyModern(xmlNodePtr pSrc,xmlNodePtr pDst);
/* The first declaration an element SPELLS, which is the one question every
 * reader of the attribute surface asks before it walks anything. */
static xmlNsPtr DomNsSpeltFirst(xmlNodePtr pElem)
{
	xmlNsPtr pNs;
	if( pElem == 0 || pElem->type != XML_ELEMENT_NODE ){
		return 0;
	}
	for( pNs = pElem->nsDef ; pNs ; pNs = pNs->next ){
		if( DomNsIsSpelt(pNs) ){
			return pNs;
		}
	}
	return 0;
}
/* The attribute list of an element (empty for anything else). */
static xmlAttrPtr DomAttrList(xmlNodePtr pNode)
{
	return (pNode && pNode->type == XML_ELEMENT_NODE) ? pNode->properties : 0;
}
static int DomAttrCount(xmlNodePtr pNode)
{
	xmlAttrPtr pAttr = DomAttrList(pNode);
	int iCount = 0;
	for( ; pAttr ; pAttr = pAttr->next ){
		iCount++;
	}
	return iCount;
}
static xmlAttrPtr DomAttrAt(xmlNodePtr pNode,int iWant)
{
	xmlAttrPtr pAttr = DomAttrList(pNode);
	for( ; pAttr && iWant > 0 ; pAttr = pAttr->next ){
		iWant--;
	}
	return pAttr;
}
DOM_METHOD(vm_builtin_DOMNode_hasAttributes)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	/* A namespace DECLARATION answers this question too, exactly as it already
	 * answers getAttributeNames(): `<r xmlns:x="urn:x"/>` has attributes in php
	 * and had none here. Only an element carries one, and only a SPELT one --
	 * a binding the engine minted is on no map, so it is no attribute here
	 * either, and a bare `<svg>` answers false the way php's does. */
	ph7_result_bool(pCtx,pNode != 0
		&& (DomAttrCount(pNode) > 0
		 || (pNode->type == XML_ELEMENT_NODE && DomNsSpeltFirst(pNode) != 0)));
	return PH7_OK;
}
DOM_METHOD(vm_builtin_DOMNode_getLineNo)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	ph7_result_int64(pCtx,pNd ? (ph7_int64)xmlGetLineNo((xmlNodePtr)pNd->pNode) : 0);
	return PH7_OK;
}
/* DOMNode::isSameNode(DOMNode $otherNode): bool -- pointer identity, which is
 * also the identity the wrapper cache keys on. */
DOM_METHOD(vm_builtin_DOMNode_isSameNode)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	phl_domnode *pOther = nArg > 0 ? DomObjArg(apArg[0]) : 0;
	ph7_result_bool(pCtx,pNd != 0 && pOther != 0 && pNd->pNode == pOther->pNode);
	return PH7_OK;
}

/* ===== Position, containment and structural equality ===== */

/* php's DOMNode::DOCUMENT_POSITION_* -- the DOM's own bit values. */
#define DOM_POS_DISCONNECTED 1
#define DOM_POS_PRECEDING    2
#define DOM_POS_FOLLOWING    4
#define DOM_POS_CONTAINS     8
#define DOM_POS_CONTAINED_BY 16
#define DOM_POS_IMPL_SPEC    32

/* The topmost node reachable by parent links -- the DOCUMENT for a node in a
 * tree, and the outermost detached node otherwise. */
static xmlNodePtr DomRootOf(xmlNodePtr pNode)
{
	while( pNode && pNode->parent ){
		pNode = pNode->parent;
	}
	return pNode;
}
/* Is pAnc a STRICT ancestor of pNode? libxml parents an attribute at its
 * element, which is how php answers true for `$el->contains($el->attr)`. */
static int DomIsAncestorOf(xmlNodePtr pAnc,xmlNodePtr pNode)
{
	xmlNodePtr p = pNode ? pNode->parent : 0;
	for( ; p ; p = p->parent ){
		if( p == pAnc ){
			return 1;
		}
	}
	return 0;
}
static int DomDepthOf(xmlNodePtr pNode)
{
	int n = 0;
	for( ; pNode ; pNode = pNode->parent ){
		n++;
	}
	return n;
}
/*
 * Does pA come before pB in document order? Both are distinct nodes of one
 * tree. Lifting each to the depth of the other either lands on the SAME node --
 * one is an ancestor of the other, and an ancestor comes first in a preorder
 * walk -- or, after stepping up in lockstep, on two distinct children of one
 * parent, whose child-list order is the answer.
 *
 * The ancestor case is reachable even though compareDocumentPosition answers
 * CONTAINS/CONTAINED_BY for it: an ATTRIBUTE folds onto its element first, so
 * `$root->attr` against `$child->attr` arrives here as the element PAIR with
 * one of them an ancestor of the other.
 */
static int DomPrecedesInTree(xmlNodePtr pA,xmlNodePtr pB)
{
	int nA = DomDepthOf(pA),nB = DomDepthOf(pB);
	xmlNodePtr pUpA = pA,pUpB = pB,p;
	while( nA > nB ){ pUpA = pUpA->parent; nA--; }
	while( nB > nA ){ pUpB = pUpB->parent; nB--; }
	if( pUpA == pUpB ){
		return pUpA == pA;   /* pA was not lifted: it is the ancestor */
	}
	while( pUpA && pUpB && pUpA->parent != pUpB->parent ){
		pUpA = pUpA->parent;
		pUpB = pUpB->parent;
	}
	for( p = pUpA ? pUpA->prev : 0 ; p ; p = p->prev ){
		if( p == pUpB ){
			return 0;   /* pB is an earlier sibling */
		}
	}
	return 1;
}
/*
 * DOMNode::compareDocumentPosition(DOMNode $other): int
 *
 * The DOM's own algorithm, run with `other` as node1 and the receiver as node2.
 * An ATTRIBUTE is folded onto its element first, which is what makes an
 * attribute answer `CONTAINED_BY|FOLLOWING` against its own element and
 * `IMPLEMENTATION_SPECIFIC` plus the attribute-list order against a sibling
 * attribute -- and what makes it compare as its element against everything else.
 *
 * Two nodes in different trees are DISCONNECTED, and the direction bit there is
 * php's own: the raw node POINTERS, which is the only thing available and which
 * php marks IMPLEMENTATION_SPECIFIC for exactly that reason. The bit is stable
 * and antisymmetric within one process; it is not comparable ACROSS engines,
 * so no test pins it.
 */
DOM_METHOD(vm_builtin_DOMNode_compareDocumentPosition)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	phl_domnode *pOtherNd = nArg > 0 ? DomObjArg(apArg[0]) : 0;
	xmlNodePtr pThisNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	xmlNodePtr pOther = pOtherNd ? (xmlNodePtr)pOtherNd->pNode : 0;
	xmlNodePtr pNode1,pNode2,pAttr1 = 0,pAttr2 = 0;
	if( pThisNode == 0 || pOther == 0 ){
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	if( pThisNode == pOther ){
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	pNode1 = pOther;
	pNode2 = pThisNode;
	if( pNode1->type == XML_ATTRIBUTE_NODE ){
		pAttr1 = pNode1;
		pNode1 = pNode1->parent;
	}
	if( pNode2->type == XML_ATTRIBUTE_NODE ){
		pAttr2 = pNode2;
		pNode2 = pNode2->parent;
		if( pAttr1 && pNode1 && pNode1 == pNode2 ){
			xmlAttrPtr pAttr;
			for( pAttr = pNode2->properties ; pAttr ; pAttr = pAttr->next ){
				if( (xmlNodePtr)pAttr == pAttr1 ){
					ph7_result_int(pCtx,DOM_POS_IMPL_SPEC|DOM_POS_PRECEDING);
					return PH7_OK;
				}
				if( (xmlNodePtr)pAttr == pAttr2 ){
					ph7_result_int(pCtx,DOM_POS_IMPL_SPEC|DOM_POS_FOLLOWING);
					return PH7_OK;
				}
			}
		}
	}
	if( pNode1 == 0 || pNode2 == 0 || DomRootOf(pNode1) != DomRootOf(pNode2) ){
		ph7_result_int(pCtx,DOM_POS_DISCONNECTED|DOM_POS_IMPL_SPEC
			|((sxuptr)pThisNode > (sxuptr)pOther ? DOM_POS_PRECEDING : DOM_POS_FOLLOWING));
		return PH7_OK;
	}
	if( (pAttr1 == 0 && DomIsAncestorOf(pNode1,pNode2))
	 || (pAttr2 != 0 && pNode1 == pNode2) ){
		ph7_result_int(pCtx,DOM_POS_CONTAINS|DOM_POS_PRECEDING);
		return PH7_OK;
	}
	if( (pAttr2 == 0 && DomIsAncestorOf(pNode2,pNode1))
	 || (pAttr1 != 0 && pNode1 == pNode2) ){
		ph7_result_int(pCtx,DOM_POS_CONTAINED_BY|DOM_POS_FOLLOWING);
		return PH7_OK;
	}
	ph7_result_int(pCtx,DomPrecedesInTree(pNode1,pNode2)
		? DOM_POS_PRECEDING : DOM_POS_FOLLOWING);
	return PH7_OK;
}
/* DOMNode::contains(DOMNode|DOMNameSpaceNode|null $other): bool -- INCLUSIVE
 * descendant, so a node contains itself, and (libxml parenting attributes) an
 * element contains its own attributes. A namespace DECLARATION is asked about
 * through the element that MAKES it: its own pointer is an xmlNs, which is in
 * no tree at all. */
DOM_METHOD(vm_builtin_DOMNode_contains)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	ph7_value *pArg = (nArg > 0 && !ph7_value_is_null(apArg[0])) ? apArg[0] : 0;
	phl_domnode *pOtherNd = pArg ? DomObjArg(pArg) : 0;
	xmlNodePtr pThisNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	xmlNodePtr pOther = pOtherNd ? (xmlNodePtr)pOtherNd->pNode : 0;
	phl_domnode *pOwnerNd = pArg ? DomNsNodeOwner(pArg) : 0;
	if( pOwnerNd ){
		pOther = (xmlNodePtr)pOwnerNd->pNode;
	}
	ph7_result_bool(pCtx,pThisNode != 0 && pOther != 0
		&& (pThisNode == pOther || DomIsAncestorOf(pThisNode,pOther)));
	return PH7_OK;
}
/* DOMNode::getRootNode(?array $options = null): DOMNode -- php declares the
 * options array (the shadow-DOM `composed` key) and reads nothing from it. */
DOM_METHOD(vm_builtin_DOMNode_getRootNode)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	return DomResultNodeOf(pCtx,pNd,DomRootOf(pNd ? (xmlNodePtr)pNd->pNode : 0));
}
/*
 * DOMNode::isSupported(string $feature, string $version): bool -- the DOM Level
 * 1 feature test, and php's whole table is two rows: `XML` at 1.0 or 2.0 and
 * `Core` at 1.0 (never `Core` at 2.0). The feature name folds case, the version
 * does not.
 */
DOM_METHOD(vm_builtin_DOMNode_isSupported)
{
	const char *zFeature = nArg > 1 ? ph7_value_to_string(apArg[0],0) : "";
	const char *zVersion = nArg > 1 ? ph7_value_to_string(apArg[1],0) : "";
	int bOne = DomNameIs(zVersion,"1.0");
	int bTwo = DomNameIs(zVersion,"2.0");
	int bXml = SyStrlen(zFeature) == 3 && SyStrnicmp(zFeature,"XML",3) == 0;
	int bCore = SyStrlen(zFeature) == 4 && SyStrnicmp(zFeature,"Core",4) == 0;
	ph7_result_bool(pCtx,(bXml && (bOne || bTwo)) || (bCore && bOne));
	return PH7_OK;
}
/*
 * php's structural equality, which is NOT the DOM spec's to the letter.
 *
 * The type has to match, then the per-kind identity: an ELEMENT compares its
 * namespace URI, its PREFIX and its local name (so `p:m` and `q:m` bound to the
 * one URI are NOT equal) plus its attributes as a SET -- same count, and every
 * attribute matched by namespace, local name and value regardless of order. An
 * ATTRIBUTE compares its namespace URI, its name and its value and NOT its
 * prefix, which is the asymmetry no reading of the spec predicts. A PI compares
 * target and data, character data its content, an entity REFERENCE its name.
 * Then the children, in order and in the same number.
 */
static int DomStrEqOrBothNull(const xmlChar *zA,const xmlChar *zB)
{
	if( zA == 0 || zB == 0 ){
		return zA == zB;
	}
	return xmlStrEqual(zA,zB) != 0;
}
static void DomNsHrefOf(xmlNodePtr pNode,const xmlChar **pzHref,const xmlChar **pzPrefix)
{
	*pzHref = (pNode->ns && pNode->ns->href) ? pNode->ns->href : 0;
	*pzPrefix = (pNode->ns && pNode->ns->prefix) ? pNode->ns->prefix : 0;
}
static int DomAttrValueEq(xmlNodePtr pA,xmlNodePtr pB)
{
	xmlChar *zA = xmlNodeGetContent(pA);
	xmlChar *zB = xmlNodeGetContent(pB);
	int bEq = DomStrEqOrBothNull(zA,zB);
	if( zA ){ xmlFree(zA); }
	if( zB ){ xmlFree(zB); }
	return bEq;
}
static int DomAttrSetEqual(xmlNodePtr pA,xmlNodePtr pB)
{
	xmlAttrPtr pOne,pTwo;
	int nA = 0,nB = 0;
	for( pOne = pA->properties ; pOne ; pOne = pOne->next ){ nA++; }
	for( pTwo = pB->properties ; pTwo ; pTwo = pTwo->next ){ nB++; }
	if( nA != nB ){
		return 0;
	}
	for( pOne = pA->properties ; pOne ; pOne = pOne->next ){
		const xmlChar *zHrefA,*zPfxA,*zHrefB,*zPfxB;
		DomNsHrefOf((xmlNodePtr)pOne,&zHrefA,&zPfxA);
		for( pTwo = pB->properties ; pTwo ; pTwo = pTwo->next ){
			DomNsHrefOf((xmlNodePtr)pTwo,&zHrefB,&zPfxB);
			if( DomStrEqOrBothNull(zHrefA,zHrefB)
			 && DomStrEqOrBothNull(pOne->name,pTwo->name)
			 && DomAttrValueEq((xmlNodePtr)pOne,(xmlNodePtr)pTwo) ){
				break;
			}
		}
		if( pTwo == 0 ){
			return 0;
		}
	}
	return 1;
}
/* An element's own namespace DECLARATIONS compared as a set -- same count,
 * every prefix/URI pair found in the other, in any order. The 2004 tree
 * compares every declaration the element carries (php's extra clause); php
 * 8.4's parser keeps the ones a document SPELLS as attributes, so there they
 * count as attributes do and the ones the engine minted do not count. */
static int DomNsDefSetEqual(xmlNodePtr pA,xmlNodePtr pB,int bSpeltOnly)
{
	xmlNsPtr pOne,pTwo;
	int nA = 0,nB = 0;
	for( pOne = pA->nsDef ; pOne ; pOne = pOne->next ){
		nA += !bSpeltOnly || DomNsIsSpelt(pOne);
	}
	for( pTwo = pB->nsDef ; pTwo ; pTwo = pTwo->next ){
		nB += !bSpeltOnly || DomNsIsSpelt(pTwo);
	}
	if( nA != nB ){
		return 0;
	}
	for( pOne = pA->nsDef ; pOne ; pOne = pOne->next ){
		if( bSpeltOnly && !DomNsIsSpelt(pOne) ){
			continue;
		}
		for( pTwo = pB->nsDef ; pTwo ; pTwo = pTwo->next ){
			if( (!bSpeltOnly || DomNsIsSpelt(pTwo))
			 && DomStrEqOrBothNull(pOne->prefix,pTwo->prefix)
			 && DomStrEqOrBothNull(pOne->href,pTwo->href) ){
				break;
			}
		}
		if( pTwo == 0 ){
			return 0;
		}
	}
	return 1;
}
static int DomNodesEqual(xmlNodePtr pA,xmlNodePtr pB,int bModern)
{
	xmlNodePtr pKidA,pKidB;
	const xmlChar *zHrefA,*zPfxA,*zHrefB,*zPfxB;
	if( pA == 0 || pB == 0 ){
		return pA == pB;
	}
	if( pA->type != pB->type ){
		return 0;
	}
	switch( pA->type ){
	case XML_ELEMENT_NODE:
		DomNsHrefOf(pA,&zHrefA,&zPfxA);
		DomNsHrefOf(pB,&zHrefB,&zPfxB);
		if( !DomStrEqOrBothNull(zHrefA,zHrefB) || !DomStrEqOrBothNull(zPfxA,zPfxB)
		 || !DomStrEqOrBothNull(pA->name,pB->name) || !DomAttrSetEqual(pA,pB)
		 || !DomNsDefSetEqual(pA,pB,bModern) ){
			return 0;
		}
		break;
	case XML_ATTRIBUTE_NODE:
		DomNsHrefOf(pA,&zHrefA,&zPfxA);
		DomNsHrefOf(pB,&zHrefB,&zPfxB);
		if( !DomStrEqOrBothNull(zHrefA,zHrefB)
		 || !DomStrEqOrBothNull(pA->name,pB->name)
		 || !DomAttrValueEq(pA,pB) ){
			return 0;
		}
		/* An attribute's value IS its child list; comparing it twice would only
		 * refuse a value split across nodes that reads the same. */
		return 1;
	case XML_PI_NODE:
		if( !DomStrEqOrBothNull(pA->name,pB->name)
		 || !DomStrEqOrBothNull(pA->content,pB->content) ){
			return 0;
		}
		break;
	case XML_TEXT_NODE:
	case XML_CDATA_SECTION_NODE:
	case XML_COMMENT_NODE:
		if( !DomStrEqOrBothNull(pA->content,pB->content) ){
			return 0;
		}
		break;
	case XML_ENTITY_REF_NODE:
		/* The reference's NAME is what a program wrote; its children are the
		 * DECLARATION libxml resolved it to, which is not part of the node. */
		return DomStrEqOrBothNull(pA->name,pB->name);
	default:
		break;
	}
	pKidA = pA->children;
	pKidB = pB->children;
	while( pKidA && pKidB ){
		if( !DomNodesEqual(pKidA,pKidB,bModern) ){
			return 0;
		}
		pKidA = pKidA->next;
		pKidB = pKidB->next;
	}
	return pKidA == 0 && pKidB == 0;
}
/* DOMNode::isEqualNode(?DOMNode $otherNode): bool */
DOM_METHOD(vm_builtin_DOMNode_isEqualNode)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	phl_domnode *pOtherNd = (nArg > 0 && !ph7_value_is_null(apArg[0])) ? DomObjArg(apArg[0]) : 0;
	ph7_result_bool(pCtx,pNd != 0 && pOtherNd != 0
		&& DomNodesEqual((xmlNodePtr)pNd->pNode,(xmlNodePtr)pOtherNd->pNode,DomThisModern(pCtx)));
	return PH7_OK;
}

/* ===== Copying: cloneNode ===== */

/*
 * One node copied the way php copies it, onto the document it is handed --
 * which is the SOURCE's for a clone and the RECEIVER's for an import.
 *
 * libxml's generic copier has no case for a DTD node and answers NULL there, so
 * `$doc->doctype->cloneNode()` was `false` -- php reaches for xmlCopyDtd
 * instead, which carries the whole internal subset (its declarations, entities
 * and notations) across whatever depth was asked for, the subset not being a
 * child in the ordinary sense. xmlCopyDtd leaves the copy document-less, so the
 * re-home is this side's; it reaches the declarations under it as well, and it
 * is safe on a fresh copy in a way it is not on a parsed node, whose name is
 * still interned in the dictionary of the document it came from.
 *
 * Which document the copy lands in is the whole of `internalSubset`, since php
 * reads that off the DOCUMENT's subset and not off the receiver's own children:
 * a doctype cloned in place still answers the subset it was parsed with, and
 * the same doctype imported into a fresh document answers null.
 */
static xmlNodePtr DomCopyNode(xmlNodePtr pNode,xmlDocPtr pDoc,int iExtended)
{
	xmlNodePtr pCopy;
	if( pNode->type == XML_DTD_NODE || pNode->type == XML_DOCUMENT_TYPE_NODE ){
		pCopy = (xmlNodePtr)xmlCopyDtd((xmlDtdPtr)pNode);
		if( pCopy ){
			xmlSetTreeDoc(pCopy,pDoc ? pDoc : pNode->doc);
		}
		return pCopy;
	}
	pCopy = xmlDocCopyNode(pNode,pDoc,iExtended);
	DomNsCopyMarks(pNode,pCopy);
	return pCopy;
}

/*
 * Cloning a DOCUMENT is not cloning a node: php builds a SECOND document --
 * its own tree, its own wrapper, its own identity cache -- so the copy's
 * `documentElement` answers the copy as its `ownerDocument` and appending a
 * node of the ORIGINAL into it is the Wrong Document Error it would be between
 * any two documents. Everything else is one xmlDocCopyNode into the SAME tree,
 * parked as an orphan like every other node this file creates.
 *
 * The parser directives ride along: php's copy answers the receiver's whole
 * flag block, not the class defaults.
 */
static int DomCloneDocument(ph7_context *pCtx,phl_domnode *pNd,int bDeep)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	ph7_class *pClass;
	ph7_class_instance *pObj;
	phl_xmldoc *pShell;
	phl_domnode *pRes;
	xmlDocPtr pCopy;
	sxu32 nMark = PH7_LibxmlCaptureBegin(pVm);
	int bModern = pNd->pShell && pNd->pShell->iSxFamily == 2;
	pCopy = xmlCopyDoc((xmlDocPtr)pNd->pNode,bDeep ? 1 : 0);
	DomNsCopyMarks((xmlNodePtr)pNd->pNode,(xmlNodePtr)pCopy);
	if( pCopy && bModern ){
		DomNsCopyModern((xmlNodePtr)pNd->pNode,(xmlNodePtr)pCopy);
	}
	PH7_LibxmlCaptureEnd(pVm,nMark,"DOMNode::cloneNode");
	if( pCopy == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php answers a plain DOMDocument even when the receiver is a subclass of
	 * one: the copy is built by the extension, not by `new static`.  php 8.4's
	 * two documents are final, and the copy is one of the receiver's own kind
	 * -- an HTMLDocument's clone is an HTMLDocument, never the 2004 class. */
	pClass = (bModern && pThis)
		? pThis->pClass
		: PH7_VmExtractClass(pVm,"DOMDocument",sizeof("DOMDocument")-1,FALSE,0);
	pObj = pClass ? PH7_NewClassInstance(pVm,pClass) : 0;
	pShell = pObj ? PH7_LibxmlNewDoc(pVm,pCopy) : 0;
	pRes = pShell ? DomNewRes(pVm,pShell,pCopy) : 0;
	if( pRes == 0 ){
		if( pShell == 0 ){
			xmlFreeDoc(pCopy);   /* not registered: nothing else will free it */
		}
		if( pObj ){
			PH7_ClassInstanceUnref(pObj);
		}
		return PH7_ContextMemoryError(pCtx);
	}
	if( pThis ){
		/* The seven directives travel as the one word they are stored in --
		 * ahead of the handle, so a modern copy's tree latches its family. */
		PH7_NativeSetAttrInt(pVm,pObj,DOM_DFLAGS,PH7_NativeAttrInt(pThis,DOM_DFLAGS));
	}
	DomSetRes(pVm,pObj,pRes);
	PH7_NativeSetAttrObj(pVm,pObj,DOM_DOC,pObj);
	if( pThis ){
		ph7_value *pFrom,*pTo;
		/* ...and the registerNodeClass table, which php's copy answers too --
		 * shared copy-on-write, which the map's own writer separates. */
		pFrom = PH7_NativeAttr(pThis,DOM_NCLS);
		pTo = PH7_NativeAttr(pObj,DOM_NCLS);
		if( pFrom && pTo && (pFrom->iFlags & MEMOBJ_HASHMAP) ){
			PH7_MemObjStore(pFrom,pTo);
		}
	}
	PH7_NativeResultObject(pCtx,pObj);
	return PH7_OK;
}
/*
 * DOMNode::cloneNode(bool $deep = false): DOMNode|false
 *
 * The SHALLOW copy is not libxml's shallow copy: php asks for `extended = 2`,
 * which carries an element's attributes and its own `xmlns` declarations across
 * while leaving the children behind -- so `$el->cloneNode()` is a usable
 * template row, not a bare tag. A deep one is `extended = 1`, and libxml then
 * reconciles whatever namespace the descendants were using onto the copy.
 */
DOM_METHOD(vm_builtin_DOMNode_cloneNode)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	int bDeep = nArg > 0 ? ph7_value_to_bool(apArg[0]) : 0;
	xmlNodePtr pCopy;
	sxu32 nMark;
	if( pNode == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pNode->type == XML_DOCUMENT_NODE || pNode->type == XML_HTML_DOCUMENT_NODE ){
		return DomCloneDocument(pCtx,pNd,bDeep);
	}
	nMark = PH7_LibxmlCaptureBegin(pVm);
	pCopy = DomCopyNode(pNode,pNode->doc,bDeep ? 1 : 2);
	if( pCopy && pNd->pShell && pNd->pShell->iSxFamily == 2 ){
		DomNsCopyModern(pNode,pCopy);
	}
	PH7_LibxmlCaptureEnd(pVm,nMark,"DOMNode::cloneNode");
	if( pCopy == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* An ATTRIBUTE copy comes back in NO namespace: libxml resolves an
	 * attribute's prefix against the element it is being copied ONTO, and there
	 * is no element here. php's clone keeps the namespace, so `p:at="1"` cloned
	 * stays `p:at="1"` rather than turning into `at="1"` -- a silent rename of
	 * the very attribute a namespaced document is keyed on. The copy borrows the
	 * SOURCE's declaration, which is the only thing it can do: an attribute
	 * carries no `nsDef` of its own, and the declaration outlives it (nothing in
	 * this file frees a node before its document). */
	if( pCopy->type == XML_ATTRIBUTE_NODE && pCopy->ns == 0 ){
		pCopy->ns = pNode->ns;
	}
	DomOrphanAdd(pNd->pShell,pCopy);
	return DomResultNodeOf(pCtx,pNd,pCopy);
}
/* Enter one wrapper into a holder's identity cache, keyed by the node pointer.
 * BORROWED, like every entry: the object's own release takes it back out. */
static void DomCacheStore(ph7_vm *pVm,ph7_class_instance *pDoc,xmlNodePtr pNode,
	ph7_class_instance *pObj)
{
	ph7_hashmap *pCache = DomCache(&(*pVm),pDoc);
	ph7_value sKey,sVal;
	if( pCache == 0 ){
		return;
	}
	PH7_MemObjInitFromInt(&(*pVm),&sKey,(sxi64)(sxuptr)pNode);
	PH7_MemObjInitFromInt(&(*pVm),&sVal,(sxi64)(sxuptr)pObj);
	PH7_HashmapInsert(pCache,&sKey,&sVal);
	PH7_MemObjRelease(&sKey);
	DomNodeMarkHeld(pNode,pObj);
}
/* Empty a slot the instance copied from its clone source: the null value. */
static void DomSetSlotNull(ph7_vm *pVm,ph7_class_instance *pObj,const char *zName,sxu32 nName)
{
	ph7_value sNull;
	PH7_MemObjInit(&(*pVm),&sNull);
	PH7_NativeSetProp(&(*pVm),pObj,zName,nName,&sNull);
}
#define DOM_TLIST "__tlist"   /* on the element: the parked list's address */
#define DOM_CLIST "__clist"   /* on a parent node: the parked `children`'s */
/* Forget the collections a node parked on itself (see DomChildrenOf and the
 * token list): borrowed addresses, so only the slot is cleared. */
static void DomClearParked(ph7_vm *pVm,ph7_class_instance *pObj)
{
	if( PH7_NativeAttr(pObj,DOM_CLIST) ){
		PH7_NativeSetAttrInt(pVm,pObj,DOM_CLIST,0);
	}
	if( PH7_NativeAttr(pObj,DOM_TLIST) ){
		PH7_NativeSetAttrInt(pVm,pObj,DOM_TLIST,0);
	}
}
/*
 * `clone $node` / `clone $doc` -- ph7_class::xClone for the DOM classes.
 *
 * php's clone_obj handler copies the NODE, so the clone is a second SUBTREE and
 * not a second object over the same one.  The slot-by-slot copy that runs
 * before this hook duplicated $__res, and stopping there is the XMLWriter clone
 * bug one family later: a write through either object shows through both.
 *
 * php's rules, measured: the copy is always DEEP (`clone $el` carries the whole
 * subtree where cloneNode() defaults shallow), always DETACHED, and stays in
 * the SAME document -- `$c->ownerDocument === $d` -- while a DOCUMENT is copied
 * whole into a second document, directives, declaration and URI included, so
 * mutating the copy's tree leaves the original's bytes alone.  A user subclass
 * clones through the inherited hook and keeps its class and its own properties,
 * php's handler inheritance (the ENGINE's chain walk serves that).
 */
static void DomInstanceClone(ph7_vm *pVm,ph7_class_instance *pClone,ph7_class_instance *pSrc)
{
	phl_domnode *pNd = DomResOf(pSrc);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	ph7_class_instance *pDoc = PH7_NativeAttrObj(pClone,DOM_DOC);
	xmlNodePtr pCopy;
	phl_domnode *pRes;
	/* The parked `children` and `classList` are the SOURCE's: the slot copy
	 * duplicated their borrowed addresses, so the clone answered the
	 * original's collections -- and kept the address after the original let
	 * the list go (it clears only its own slot). php's element clone drops
	 * both caches (a fragment's `children` too); the clone mints its own. */
	DomClearParked(&(*pVm),pClone);
	if( pNode == 0 ){
		return;   /* no node behind the source: the copy has none either */
	}
	pCopy = DomCopyNode(pNode,pNode->doc,1);
	if( pCopy && pNd->pShell && pNd->pShell->iSxFamily == 2 ){
		DomNsCopyModern(pNode,pCopy);
	}
	pRes = pCopy ? DomNewRes(&(*pVm),pNd->pShell,pCopy) : 0;
	if( pRes == 0 ){
		/* Never leave the slot-copied handle in place: two objects over one
		 * node is the exact aliasing this hook exists to prevent. */
		if( pCopy ){
			xmlFreeNode(pCopy);
		}
		DomSetSlotNull(&(*pVm),pClone,DOM_RES,sizeof(DOM_RES)-1);
		return;
	}
	/* The same namespace borrow cloneNode() does: an attribute copied with no
	 * element to resolve against comes back in NO namespace. */
	if( pCopy->type == XML_ATTRIBUTE_NODE && pCopy->ns == 0 ){
		pCopy->ns = pNode->ns;
	}
	DomOrphanAdd(pNd->pShell,pCopy);
	DomSetRes(&(*pVm),pClone,pRes);
	/* The clone IS the copy's wrapper: enter it into the identity cache so
	 * `$c->firstChild->parentNode === $c` holds. ($__doc rode the slot copy.) */
	DomCacheStore(&(*pVm),pDoc,pCopy,pClone);
}
static void DomInstanceCloneDoc(ph7_vm *pVm,ph7_class_instance *pClone,ph7_class_instance *pSrc)
{
	phl_domnode *pNd = DomResOf(pSrc);
	xmlDocPtr pCopy;
	phl_xmldoc *pShell;
	phl_domnode *pRes;
	if( pNd == 0 || pNd->pNode == 0 ){
		return;
	}
	pCopy = xmlCopyDoc((xmlDocPtr)pNd->pNode,1);
	/* The marks travel as cloneNode()'s do: libxml copies a declaration but
	 * not the spare field that says the parser MINTED it, and an unmarked copy
	 * of an HTML document's XHTML binding is written out as `xmlns=`. */
	if( pCopy ){
		DomNsCopyMarks((xmlNodePtr)pNd->pNode,(xmlNodePtr)pCopy);
		if( pNd->pShell && pNd->pShell->iSxFamily == 2 ){
			DomNsCopyModern((xmlNodePtr)pNd->pNode,(xmlNodePtr)pCopy);
		}
	}
	pShell = pCopy ? PH7_LibxmlNewDoc(&(*pVm),pCopy) : 0;
	pRes = pShell ? DomNewRes(&(*pVm),pShell,pCopy) : 0;
	if( pRes == 0 ){
		if( pCopy && pShell == 0 ){
			xmlFreeDoc(pCopy);   /* not registered: nothing else will free it */
		}
		DomSetSlotNull(&(*pVm),pClone,DOM_RES,sizeof(DOM_RES)-1);
		return;
	}
	DomSetRes(&(*pVm),pClone,pRes);
	/* Its own document, its own identity cache: the slot copy pointed both at
	 * the SOURCE's, so the copy's documentElement would have answered the
	 * original document as its owner. (The directive slots the copy carried
	 * across are php's answer and stay.) */
	PH7_NativeSetAttrObj(&(*pVm),pClone,DOM_DOC,pClone);
	DomSetSlotNull(&(*pVm),pClone,DOM_NODES,sizeof(DOM_NODES)-1);
	{
		/* php copies a document's FILLED `children` slot by value (only the
		 * element and fragment handlers drop it), so the clone answers the
		 * source's own collection. The parked address is the source's to
		 * clear; the clone holds the list through its slot, counted. */
		ph7_value *pSlot = PH7_NativeAttr(pSrc,DOM_CLIST);
		ph7_class_instance *pList = (pSlot && (pSlot->iFlags & MEMOBJ_INT))
			? (ph7_class_instance *)(sxuptr)pSlot->x.iVal : 0;
		DomClearParked(&(*pVm),pClone);
		if( pList ){
			ph7_value sList;
			PH7_MemObjInit(&(*pVm),&sList);
			sList.x.pOther = pList;
			sList.iFlags = MEMOBJ_OBJ;
			pList->iRef++;
			PH7_NativeSetProp(&(*pVm),pClone,"children",sizeof("children")-1,&sList);
			PH7_MemObjRelease(&sList);
		}
	}
}

/* ===== The node CONSTRUCTORS: php's ownerless nodes ===== */

/*
 * php gives a constructed node NO document at all -- `(new DOMText('t'))->
 * ownerDocument` is null and the libxml node's doc is NULL -- and adopts it on
 * the first insertion.  Until then the node has to be OWNED by something that
 * frees it: the limbo shell, one per VM, a phl_xmldoc with no xmlDoc whose
 * orphan set carries every constructed-and-never-adopted node to teardown.
 */
static phl_xmldoc * DomLimboShell(ph7_vm *pVm)
{
	if( pVm->pXmlLimbo == 0 ){
		pVm->pXmlLimbo = PH7_LibxmlNewDoc(&(*pVm),0);
	}
	return (phl_xmldoc *)pVm->pXmlLimbo;
}
/*
 * The shared constructor tail: park the fresh node on the limbo shell, wire
 * the instance's two slots, and make the instance its OWN holder -- $__doc
 * points at itself and the identity cache lives on it, exactly the document's
 * own arrangement, so `$e->firstChild->parentNode === $e` holds for a tree
 * that belongs to no document.  (ownerDocument still answers null: the getter
 * reads the NODE's document, not the slot.)  Takes ownership of pNode either
 * way; a re-run constructor -- `$t->__construct('b')`, which php allows --
 * simply re-points the slots and leaves the old node parked.
 */
static int DomCtorInstall(ph7_context *pCtx,xmlNodePtr pNode)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	phl_xmldoc *pShell;
	phl_domnode *pRes;
	if( pNode == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	pShell = pThis ? DomLimboShell(pVm) : 0;
	pRes = pShell ? DomNewRes(pVm,pShell,pNode) : 0;
	if( pRes == 0 ){
		xmlFreeNode(pNode);
		return pThis ? PH7_ContextMemoryError(pCtx) : PH7_OK;
	}
	DomOrphanAdd(pShell,pNode);
	DomSetRes(pVm,pThis,pRes);
	PH7_NativeSetAttrObj(pVm,pThis,DOM_DOC,pThis);
	DomCacheStore(pVm,pThis,pNode,pThis);
	return PH7_OK;
}
/* The content of the character-data three: php passes NULL for an OMITTED
 * argument and the string -- even the empty one -- for a given one, which is
 * why `new DOMText()` has a NULL nodeValue where `new DOMText('')` reads "". */
DOM_METHOD(vm_builtin_DOMText_construct)
{
	int nData = 0;
	const char *zData = nArg > 0 ? ph7_value_to_string(apArg[0],&nData) : 0;
	xmlNodePtr pNode = zData
		? xmlNewDocTextLen(0,(const xmlChar *)zData,nData)
		: xmlNewDocText(0,0);
	return DomCtorInstall(pCtx,pNode);
}
DOM_METHOD(vm_builtin_DOMComment_construct)
{
	int nData = 0;
	const char *zData = nArg > 0 ? ph7_value_to_string(apArg[0],&nData) : 0;
	xmlNodePtr pNode;
	if( zData ){
		/* libxml has no length-taking comment constructor and
		 * xmlNewDocComment measures with strlen, so a NUL-carrying PHP string
		 * goes through a bounded copy. */
		xmlChar *zCopy = xmlStrndup((const xmlChar *)zData,nData);
		pNode = zCopy ? xmlNewDocComment(0,zCopy) : 0;
		if( zCopy ){
			xmlFree(zCopy);
		}
	}else{
		pNode = xmlNewDocComment(0,0);
	}
	return DomCtorInstall(pCtx,pNode);
}
DOM_METHOD(vm_builtin_DOMCdataSection_construct)
{
	int nData = 0;
	const char *zData = nArg > 0 ? ph7_value_to_string(apArg[0],&nData) : "";
	return DomCtorInstall(pCtx,
		xmlNewCDataBlock(0,(const xmlChar *)zData,nData));
}
/*
 * DOMElement::__construct(string $qualifiedName, ?string $value = null,
 *                         string $namespace = '')
 *
 * The constructor's name grammar is its OWN, not createElementNS's, each cell
 * measured: the whole name must be an XML Name first (so `1:a` is Invalid
 * Character where createElementNS answers Namespace), a prefix without a
 * namespace is the Namespace refusal, and WITH one the name must be a QName
 * whose prefix is neither `xml` nor `xmlns` -- php refuses `xml:a` here even
 * against the xml namespace's own URI, where createElementNS allows it. A
 * plain `xmlns` passes as an ordinary name and binds the DEFAULT namespace.
 *
 * The $value rides libxml's entity parser, createElement's own quirk: `&amp;`
 * becomes `&`, and an unterminated reference warns (under this constructor's
 * name) and drops the whole value. An attribute's value -- the constructor
 * below -- is LITERAL instead: `&amp;` stays five characters.
 */
DOM_METHOD(vm_builtin_DOMElement_construct)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zName = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	int nVal = 0;
	const char *zVal = (nArg > 1 && !ph7_value_is_null(apArg[1]))
		? ph7_value_to_string(apArg[1],&nVal) : 0;
	const char *zUri = nArg > 2 ? ph7_value_to_string(apArg[2],0) : "";
	int bHasUri = zUri[0] != 0;
	xmlChar *zPrefix = 0;
	xmlChar *zLocal;
	xmlNodePtr pNode;
	sxu32 nMark;
	if( zName[0] == 0 || xmlValidateName((const xmlChar *)zName,0) != 0 ){
		return DomThrow(pCtx,DOM_ERR_INVALID_CHAR);
	}
	/* The split is BY HAND, at the first colon, with a leading colon meaning
	 * no prefix at all: libxml's xmlSplitQName2 changed its answer for a name
	 * that ENDS in the colon between 2.9 and 2.13 (the Windows gate caught
	 * `new DOMElement('a:')` constructing there), and the grammar must answer
	 * the same on every platform. */
	{
		const xmlChar *zColon = xmlStrchr((const xmlChar *)zName,':');
		if( zColon && zColon != (const xmlChar *)zName ){
			zPrefix = xmlStrndup((const xmlChar *)zName,
				(int)(zColon - (const xmlChar *)zName));
			zLocal = xmlStrdup(zColon + 1);
		}else{
			zLocal = 0;
		}
	}
	if( !bHasUri ){
		if( zPrefix ){
			/* A prefix names a namespace, and none came. */
			xmlFree(zPrefix);
			xmlFree(zLocal);
			return DomThrow(pCtx,DOM_ERR_NAMESPACE);
		}
		if( zLocal ){
			xmlFree(zLocal);
		}
		zLocal = 0;   /* the whole name, `:a` included */
	}else{
		/* php's dom_get_ns: `xmlns` needs the xmlns URI and that URI needs
		 * `xmlns`; an `xml` prefix never declares (libxml refuses it). So
		 * `new DOMElement('xmlns:a', '', <xmlns URI>)` constructs, and any
		 * other prefix bound to that URI is the Namespace Error. */
		int bXmlnsUri = xmlStrEqual((const xmlChar *)zUri,
			(const xmlChar *)"http://www.w3.org/2000/xmlns/");
		int bXmlnsPfx = zPrefix && xmlStrEqual(zPrefix,(const xmlChar *)"xmlns");
		if( xmlValidateQName((const xmlChar *)zName,0) != 0
		 || (zPrefix && (xmlStrEqual(zPrefix,(const xmlChar *)"xml")
		              || bXmlnsPfx != bXmlnsUri)) ){
			if( zPrefix ){
				xmlFree(zPrefix);
			}
			if( zLocal ){
				xmlFree(zLocal);
			}
			return DomThrow(pCtx,DOM_ERR_NAMESPACE);
		}
	}
	pNode = xmlNewNode(0,zLocal ? zLocal : (const xmlChar *)zName);
	if( zLocal ){
		xmlFree(zLocal);
	}
	if( pNode == 0 ){
		if( zPrefix ){
			xmlFree(zPrefix);
		}
		return PH7_ContextMemoryError(pCtx);
	}
	if( bHasUri ){
		/* On the node's OWN nsDef, so the declaration serializes here once an
		 * insertion adopts the element and lookupNamespaceURI answers it
		 * meanwhile; the reconcile strips it wherever an ancestor already
		 * declares the binding. */
		xmlNsPtr pNs = xmlNewNs(pNode,(const xmlChar *)zUri,zPrefix);
		if( pNs ){
			DomNsMarkMinted(pNs);
			xmlSetNs(pNode,pNs);
		}
	}
	if( zPrefix ){
		xmlFree(zPrefix);
	}
	if( zVal && nVal > 0 ){
		/* The EMPTY value is skipped whole -- php's `new DOMElement('a','')`
		 * has no text child at all, where libxml's setter would leave one. */
		nMark = PH7_LibxmlCaptureBegin(pVm);
		xmlNodeSetContentLen(pNode,(const xmlChar *)zVal,nVal);
		PH7_LibxmlCaptureEnd(pVm,nMark,"DOMElement::__construct");
	}
	return DomCtorInstall(pCtx,pNode);
}
/*
 * The last three: a FRAGMENT takes nothing at all; a PROCESSING INSTRUCTION
 * validates its target as a plain XML Name (`xml`, `XML` and `p:a` all pass --
 * php never asks whether the target is reserved) and stores its data
 * literally, NULL when omitted like the character-data three; an ENTITY
 * REFERENCE validates its name and takes libxml's answer for the content: a
 * PREDEFINED name (`amp`) arrives with the shared entity declaration as its
 * child -- a STATIC libxml global, wrapped but never owned, which is why the
 * constructor parks only the reference node itself on the limbo shell.
 */
DOM_METHOD(vm_builtin_DOMDocumentFragment_construct)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	return DomCtorInstall(pCtx,xmlNewDocFragment(0));
}
DOM_METHOD(vm_builtin_DOMProcessingInstruction_construct)
{
	const char *zName = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	const char *zData = nArg > 1 ? ph7_value_to_string(apArg[1],0) : 0;
	if( zName[0] == 0 || xmlValidateName((const xmlChar *)zName,0) != 0 ){
		return DomThrow(pCtx,DOM_ERR_INVALID_CHAR);
	}
	return DomCtorInstall(pCtx,
		xmlNewPI((const xmlChar *)zName,(const xmlChar *)zData));
}
DOM_METHOD(vm_builtin_DOMEntityReference_construct)
{
	const char *zName = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	if( zName[0] == 0 || xmlValidateName((const xmlChar *)zName,0) != 0 ){
		return DomThrow(pCtx,DOM_ERR_INVALID_CHAR);
	}
	return DomCtorInstall(pCtx,xmlNewReference(0,(const xmlChar *)zName));
}
/*
 * DOMAttr::__construct(string $name, string $value = '')
 *
 * The name is a plain XML Name -- NO QName split at all, so `p:a` and even
 * `xmlns:x` pass whole and carry no namespace (`prefix` reads "" and
 * `localName` the full spelling). The value is LITERAL: php builds the text
 * child directly rather than through the entity parser, which is what keeps
 * `&amp;` five characters where the element constructor's value collapses it.
 */
DOM_METHOD(vm_builtin_DOMAttr_construct)
{
	const char *zName = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	const char *zVal = nArg > 1 ? ph7_value_to_string(apArg[1],0) : "";
	if( zName[0] == 0 || xmlValidateName((const xmlChar *)zName,0) != 0 ){
		return DomThrow(pCtx,DOM_ERR_INVALID_CHAR);
	}
	return DomCtorInstall(pCtx,
		(xmlNodePtr)xmlNewProp(0,(const xmlChar *)zName,(const xmlChar *)zVal));
}

/* ===== Namespaces ===== */

/*
 * Where a namespace lookup starts. php resolves a DOCUMENT to its root element
 * first -- so `$doc->lookupPrefix($uri)` answers what the document element
 * would, and an empty document answers nothing at all -- and starts from the
 * node itself for everything else, because libxml's own search walks up the
 * parent chain (which is how a text node or a PI reaches its element's
 * declarations, and how a detached one reaches none).
 */
static xmlNodePtr DomNsAnchor(xmlNodePtr pNode)
{
	if( pNode && (pNode->type == XML_DOCUMENT_NODE || pNode->type == XML_HTML_DOCUMENT_NODE) ){
		return (xmlNodePtr)xmlDocGetRootElement((xmlDocPtr)pNode);
	}
	return pNode;
}
/*
 * php 8.4's tree locates a namespace the way the DOM standard does: an element
 * answers from its OWN binding, then from a declaration it SPELLS, then asks
 * its parent element; any other node asks its element, a document its
 * document element, and a doctype or a fragment answers nothing.  libxml's
 * search also reads the bindings a factory or a library minted onto an nsDef
 * to name what it made -- they are on no attribute map, so php never finds
 * them, and an `xmlns:p=""` spelled further up is not hidden behind one.
 * `xml` and `xmlns` are answered by name, in any case, where an element is.
 */
static const char * DomModernLocateNs(xmlNodePtr pNode,const char *zPrefix)
{
	xmlNsPtr pNs;
	if( pNode == 0 ){
		return 0;
	}
	if( pNode->type == XML_DOCUMENT_NODE || pNode->type == XML_HTML_DOCUMENT_NODE ){
		pNode = xmlDocGetRootElement((xmlDocPtr)pNode);
	}else if( pNode->type == XML_DTD_NODE || pNode->type == XML_DOCUMENT_FRAG_NODE ){
		return 0;
	}else if( pNode->type != XML_ELEMENT_NODE ){
		pNode = pNode->parent;
	}
	if( pNode == 0 || pNode->type != XML_ELEMENT_NODE ){
		return 0;
	}
	if( zPrefix && xmlStrcasecmp((const xmlChar *)zPrefix,(const xmlChar *)"xml") == 0 ){
		return (const char *)XML_XML_NAMESPACE;
	}
	if( zPrefix && xmlStrcasecmp((const xmlChar *)zPrefix,(const xmlChar *)"xmlns") == 0 ){
		return "http://www.w3.org/2000/xmlns/";
	}
	for( ; pNode && pNode->type == XML_ELEMENT_NODE ; pNode = pNode->parent ){
		if( pNode->ns && xmlStrEqual(pNode->ns->prefix,(const xmlChar *)zPrefix) ){
			return (const char *)pNode->ns->href;
		}
		for( pNs = pNode->nsDef ; pNs ; pNs = pNs->next ){
			if( DomNsIsSpelt(pNs) && xmlStrEqual(pNs->prefix,(const xmlChar *)zPrefix) ){
				return (pNs->href && pNs->href[0]) ? (const char *)pNs->href : 0;
			}
		}
		{
			/* ...and an attribute the HTML parser kept IN the xmlns namespace
			 * (`xmlns:p` naming another URI than the binding beside it) */
			xmlAttrPtr pAttr;
			for( pAttr = pNode->properties ; pAttr ; pAttr = pAttr->next ){
				if( pAttr->ns == 0 || pAttr->ns->href == 0
				 || !xmlStrEqual(pAttr->ns->href,(const xmlChar *)"http://www.w3.org/2000/xmlns/") ){
					continue;
				}
				if( zPrefix ? (pAttr->ns->prefix != 0 && xmlStrEqual(pAttr->name,(const xmlChar *)zPrefix))
				            : (pAttr->ns->prefix == 0 && xmlStrEqual(pAttr->name,(const xmlChar *)"xmlns")) ){
					const char *zVal = (pAttr->children && pAttr->children->content)
						? (const char *)pAttr->children->content : "";
					return zVal[0] ? zVal : 0;
				}
			}
		}
	}
	return 0;
}
/* ...and a prefix for a URI the same way: the element's own prefixed binding,
 * then the first prefixed declaration it spells for that URI, then upwards. */
static const char * DomModernLocatePrefix(xmlNodePtr pElem,const char *zUri)
{
	xmlNsPtr pNs;
	for( ; pElem && pElem->type == XML_ELEMENT_NODE ; pElem = pElem->parent ){
		if( pElem->ns && pElem->ns->prefix
		 && xmlStrEqual(pElem->ns->href,(const xmlChar *)zUri) ){
			return (const char *)pElem->ns->prefix;
		}
		for( pNs = pElem->nsDef ; pNs ; pNs = pNs->next ){
			if( pNs->prefix && DomNsIsSpelt(pNs)
			 && xmlStrEqual(pNs->href,(const xmlChar *)zUri) ){
				return (const char *)pNs->prefix;
			}
		}
		{
			xmlAttrPtr pAttr;
			for( pAttr = pElem->properties ; pAttr ; pAttr = pAttr->next ){
				if( pAttr->ns && pAttr->ns->prefix && pAttr->ns->href
				 && xmlStrEqual(pAttr->ns->href,(const xmlChar *)"http://www.w3.org/2000/xmlns/")
				 && pAttr->children && pAttr->children->content
				 && xmlStrEqual(pAttr->children->content,(const xmlChar *)zUri) ){
					return (const char *)pAttr->name;
				}
			}
		}
	}
	return 0;
}
/* A `?string` argument: its bytes, or NULL for a null one. */
static const char * DomArgStrOrNull(int nArg,ph7_value **apArg,int iArg)
{
	if( iArg >= nArg || ph7_value_is_null(apArg[iArg]) ){
		return 0;
	}
	return ph7_value_to_string(apArg[iArg],0);
}
/* DOMNode::lookupNamespaceURI(?string $prefix): ?string */
DOM_METHOD(vm_builtin_DOMNode_lookupNamespaceURI)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = DomNsAnchor(pNd ? (xmlNodePtr)pNd->pNode : 0);
	const char *zPrefix = DomArgStrOrNull(nArg,apArg,0);
	int bModern = DomThisModern(pCtx);
	xmlNsPtr pNs;
	if( zPrefix != 0 && zPrefix[0] == 0 && bModern ){
		/* The same normalization on the PREFIX: php 8.4's tree reads `''` as
		 * the null prefix and answers the DEFAULT namespace, where the 2004
		 * tree looks for a prefix spelled with no characters and finds none. */
		zPrefix = 0;
	}
	if( bModern ){
		const char *zUri = DomModernLocateNs(pNd ? (xmlNodePtr)pNd->pNode : 0,zPrefix);
		if( zUri ){
			ph7_result_string(pCtx,zUri,-1);
		}else{
			ph7_result_null(pCtx);
		}
		return PH7_OK;
	}
	pNs = pNode ? xmlSearchNs(pNode->doc,pNode,(const xmlChar *)zPrefix) : 0;
	if( pNs && pNs->href && (pNs->href[0] || !bModern) ){
		/* `xmlns=""` is a declaration whose URI is empty, and it exists to put
		 * its subtree back in NO namespace.  php 8.4's tree reads it that way
		 * and answers null; the 2004 tree hands back the empty URI it found. */
		ph7_result_string(pCtx,(const char *)pNs->href,-1);
	}else{
		ph7_result_null(pCtx);
	}
	return PH7_OK;
}
/* DOMNode::lookupPrefix(string $namespace): ?string -- the DEFAULT namespace has
 * no prefix, so a document whose only declaration is `xmlns="..."` answers null
 * for the very URI lookupNamespaceURI(null) hands back. */
DOM_METHOD(vm_builtin_DOMNode_lookupPrefix)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = DomNsAnchor(pNd ? (xmlNodePtr)pNd->pNode : 0);
	const char *zUri = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	xmlNsPtr pNs;
	if( DomThisModern(pCtx) ){
		/* The standard's start: an element is its own, a document its root,
		 * a doctype, a fragment, an entity or a notation answers nothing, and
		 * anything else starts from its parent. */
		xmlNodePtr pStart = pNd ? (xmlNodePtr)pNd->pNode : 0;
		const char *zPrefix = 0;
		if( pStart && pStart->type != XML_ELEMENT_NODE ){
			switch( pStart->type ){
			case XML_DOCUMENT_NODE: case XML_HTML_DOCUMENT_NODE:
				pStart = pNode; break;
			case XML_ENTITY_NODE: case XML_ENTITY_DECL: case XML_NOTATION_NODE:
			case XML_DOCUMENT_FRAG_NODE: case XML_DOCUMENT_TYPE_NODE: case XML_DTD_NODE:
				pStart = 0; break;
			default:
				pStart = pStart->parent; break;
			}
		}
		if( pStart && zUri[0] ){
			zPrefix = DomModernLocatePrefix(pStart,zUri);
		}
		if( zPrefix ){
			ph7_result_string(pCtx,zPrefix,-1);
		}else{
			ph7_result_null(pCtx);
		}
		return PH7_OK;
	}
	pNs = (pNode && zUri[0]) ? xmlSearchNsByHref(pNode->doc,pNode,(const xmlChar *)zUri) : 0;
	if( pNs && pNs->prefix ){
		ph7_result_string(pCtx,(const char *)pNs->prefix,-1);
	}else{
		ph7_result_null(pCtx);
	}
	return PH7_OK;
}
/* DOMNode::isDefaultNamespace(string $namespace): bool -- php tests the URI
 * against the default declaration in scope, and answers FALSE for the empty
 * string rather than "this node is in no namespace". */
DOM_METHOD(vm_builtin_DOMNode_isDefaultNamespace)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = DomNsAnchor(pNd ? (xmlNodePtr)pNd->pNode : 0);
	const char *zUri = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	xmlNsPtr pNs;
	if( zUri[0] == 0 ){
		/* "Is NOTHING the default here?" -- a question only php 8.4's tree
		 * takes, and it takes it spelled either way: `''` and null are the
		 * same argument there.  It is the one this asks of the scope rather
		 * than of a URI, and it is true wherever `lookupNamespaceURI(null)`
		 * answers null: an undeclared document, and any subtree an
		 * `xmlns=""` has put back in no namespace.  The 2004 tree reads the
		 * empty string as a URI, which nothing carries, and answers false. */
		if( !DomThisModern(pCtx) ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		ph7_result_bool(pCtx,DomModernLocateNs(pNd ? (xmlNodePtr)pNd->pNode : 0,0) == 0);
		return PH7_OK;
	}
	if( DomThisModern(pCtx) ){
		const char *zDef = DomModernLocateNs(pNd ? (xmlNodePtr)pNd->pNode : 0,0);
		ph7_result_bool(pCtx,zDef != 0 && xmlStrEqual((const xmlChar *)zDef,(const xmlChar *)zUri));
		return PH7_OK;
	}
	pNs = pNode ? xmlSearchNs(pNode->doc,pNode,0) : 0;
	ph7_result_bool(pCtx,pNs != 0 && pNs->href != 0
		&& xmlStrEqual(pNs->href,(const xmlChar *)zUri));
	return PH7_OK;
}

/* ===== Element attributes ===== */

/* Document-order successor within pRoot's subtree (pRoot excluded) */
static xmlNodePtr DomWalkNext(xmlNodePtr pCur,xmlNodePtr pRoot)
{
	/* ...but NOT into an entity reference, and not into the DTD. Both hold
	 * DECLARATIONS rather than content: an entity reference's `children` IS the
	 * declaration, which sits in the internal subset and not below this node at
	 * all, and the subset's own children are every declaration in it. A walk
	 * that steps into either leaves the subtree it was given -- and from the
	 * subset it comes back out at the document element, which it has already
	 * seen, and walks the same ring for ever. php's element searches see
	 * neither: an entity's replacement content holds no element they can find,
	 * and its declarations are reachable only through `doctype`. */
	if( pCur->children
	 && pCur->type != XML_ENTITY_REF_NODE && pCur->type != XML_DTD_NODE ){
		return pCur->children;
	}
	while( pCur && pCur != pRoot ){
		if( pCur->next ){
			return pCur->next;
		}
		pCur = pCur->parent;
	}
	return 0;
}
/*
 * ===== Qualified names and the namespaces they need =====
 *
 * The grammar php screens a created name against, and the rule by which it
 * finds or declares the namespace behind it.  Both were missing here, and what
 * stood in for them wrote documents that are not XML: `setAttributeNS('urn:b',
 * '1:x', 'v')` emitted `xmlns:1="urn:b" 1:x="v"`, `('urn:b','a:b:c','v')`
 * emitted an attribute with two colons in its name, and a prefixed name with a
 * NULL namespace emitted `xmlns:q=""`.  php refuses all three with a Namespace
 * Error before the element is touched.
 */
/* The HTML namespace: what `name=` keying is confined to, what an HTML
 * document's element factory mints into, and what makes an element a
 * `Dom\HTMLElement`. */
#define DOM_XHTML_NS "http://www.w3.org/1999/xhtml"
/* ...and the SVG one, which the document's `title` asks about: the WHATWG rule
 * reads a DIFFERENT title element when the document element is an SVG root. */
#define DOM_SVG_NS "http://www.w3.org/2000/svg"
#define DOM_XML_NS_URI   "http://www.w3.org/XML/1998/namespace"
#define DOM_XMLNS_NS_URI "http://www.w3.org/2000/xmlns/"

typedef struct dom_qname dom_qname;
struct dom_qname {
	xmlChar *zPrefix;   /* NULL when the name carries none */
	xmlChar *zLocal;    /* always allocated */
};
static void DomQNameRelease(dom_qname *pQ)
{
	if( pQ->zPrefix ){
		xmlFree(pQ->zPrefix);
	}
	if( pQ->zLocal ){
		xmlFree(pQ->zLocal);
	}
	pQ->zPrefix = pQ->zLocal = 0;
}
static int DomUriIs(const char *zUri,const char *zWant)
{
	return zUri != 0 && DomNameIs(zUri,zWant);
}
/*
 * php's `dom_check_qname`: the name has to be a QName, and a prefix demands a
 * namespace.  Three callers ask three different questions of the same name, so
 * iMode says which:
 *
 *   DOM_QN_SET   setAttributeNS -- the loosest. A prefixed name is judged as two
 *                NCNames and every failure is the Namespace Error; an unprefixed
 *                one is a plain Name, where a character libxml will not take is
 *                the Invalid Character Error. The unprefixed `xmlns` is how a
 *                program writes a namespace DECLARATION, so nothing about the
 *                xmlns namespace is checked here.
 *   DOM_QN_ATTR  createAttributeNS -- a QName and nothing else, plus the DOM
 *                spec's pairing (the xmlns namespace may only be spelled by an
 *                xmlns name and an xmlns name may name nothing else) and the
 *                `xml` prefix's own URI.
 *   DOM_QN_MATTR php 8.4's `Dom\\Document::createAttributeNS` -- DOM_QN_ATTR with
 *                the grammar split out the same way the namespaced element
 *                factory splits it: `createAttributeNS('urn:u', '1:x')` refuses
 *                with 5 where the 2004 factory answers 14. Every rule ABOUT a
 *                namespace -- a prefix with none, the xmlns pairing, the `xml`
 *                prefix's own URI -- is still the Namespace Error, because
 *                those are rules and not spellings.
 *   DOM_QN_MELEM php 8.4's `Dom\\Document::createElementNS` -- the same split,
 *                so `createElementNS('urn:u', '1:x')` refuses with 5 where the
 *                2004 factory answers 14, and a prefix with no namespace is
 *                still the Namespace Error because that is a rule and not a
 *                spelling. It is NOT DOM_QN_ELEM otherwise: php 8.4 runs the
 *                DOM spec's own validate-and-extract on an element name, the
 *                one the 2004 factory runs on an ATTRIBUTE name alone. So a
 *                created element name is a QName whether or not a namespace
 *                came with it (`:x` is the Invalid Character Error here and an
 *                element named `:x` there), the xmlns pairing is checked (the
 *                unprefixed `xmlns` names the xmlns namespace or nothing, so
 *                `createElementNS(null, 'xmlns')` refuses where the 2004 one
 *                builds a declaration-shaped element), and the `xml` prefix
 *                demands its own URI (`createElementNS('urn:u', 'xml:y')`
 *                refuses where the 2004 factory resolves it to a binding).
 *   DOM_QN_ELEM  createElementNS -- a QName when a namespace came with it, and
 *                the SET side's split when none did (so `createElementNS(null,
 *                'x y')` is the Invalid Character Error where the attribute
 *                factory says Namespace Error, and `:x` is an element named
 *                `:x` there and a refusal here). No reserved rule at all: php
 *                checks those where it RESOLVES the namespace, which is after
 *                any binding the document already has, so
 *                `createElementNS($XML_NS, 'xmlns:x')` is an `xml:x` element
 *                rather than a refusal.
 *
 * Answers 0, or the DOM error code to raise.
 */
#define DOM_QN_SET   0
#define DOM_QN_ATTR  1
#define DOM_QN_ELEM  2
#define DOM_QN_MELEM 3
#define DOM_QN_MATTR 4
static int DomQNameParse(const char *zQname,const char *zUri,int iMode,dom_qname *pOut)
{
	int bHasUri = zUri != 0 && zUri[0] != 0;
	int bAnyElem = iMode == DOM_QN_ELEM || iMode == DOM_QN_MELEM;
	int bAnyAttr = iMode == DOM_QN_ATTR || iMode == DOM_QN_MATTR;
	/* The modes that run the DOM spec's validate-and-extract whole: both
	 * attribute factories, and php 8.4's element one. */
	int bSpec = bAnyAttr || iMode == DOM_QN_MELEM;
	/* Which code a GRAMMAR failure takes -- the only thing each 2004 mode and
	 * its namespaced twin disagree about. */
	int iBadName = (iMode == DOM_QN_MELEM || iMode == DOM_QN_MATTR)
		? DOM_ERR_INVALID_CHAR : DOM_ERR_NAMESPACE;
	int bXmlnsName;
	pOut->zPrefix = pOut->zLocal = 0;
	if( zQname == 0 || zQname[0] == 0 ){
		return iBadName;
	}
	if( bSpec || (bAnyElem && bHasUri) ){
		/* A created name that names a namespace has to be a QName -- and under
		 * validate-and-extract it has to be one whether or not a namespace came
		 * with it. */
		if( xmlValidateQName((const xmlChar *)zQname,0) != 0 ){
			return iBadName;
		}
	}
	pOut->zLocal = xmlSplitQName2((const xmlChar *)zQname,&pOut->zPrefix);
	if( pOut->zLocal == 0 ){
		/* No prefix -- or a name that BEGINS with the colon, which libxml hands
		 * back whole and php then writes literally (`:x`) as long as no
		 * namespace came with it. */
		pOut->zLocal = xmlStrdup((const xmlChar *)zQname);
		if( pOut->zLocal == 0 ){
			return DOM_ERR_NAMESPACE;
		}
	}
	if( iMode == DOM_QN_SET || (bAnyElem && !bHasUri) ){
		/* The SET side separates the two failures php separates. A name with a
		 * PREFIX is judged as two NCNames and every failure there is the
		 * Namespace Error; an unprefixed one is judged as a plain Name, and a
		 * name libxml will not take at all is the Invalid Character Error. A
		 * namespace then demands that the local part be an NCName too, which is
		 * what refuses `:x` once a URI comes with it. */
		if( pOut->zPrefix ){
			if( xmlValidateNCName(pOut->zPrefix,0) != 0
			 || xmlValidateNCName(pOut->zLocal,0) != 0 ){
				DomQNameRelease(pOut);
				return iBadName;
			}
		}else if( xmlValidateName((const xmlChar *)zQname,0) != 0 ){
			DomQNameRelease(pOut);
			return DOM_ERR_INVALID_CHAR;
		}
		if( bHasUri && xmlValidateNCName(pOut->zLocal,0) != 0 ){
			DomQNameRelease(pOut);
			return DOM_ERR_NAMESPACE;
		}
	}
	bXmlnsName = pOut->zPrefix == 0 && xmlStrEqual(pOut->zLocal,(const xmlChar *)"xmlns");
	if( pOut->zPrefix && !bHasUri ){
		/* A prefix names a namespace, so there has to be one. (Whether the
		 * prefix may be USED is the resolution's question, not the grammar's:
		 * php reuses a binding the document already has whatever prefix was
		 * asked for, and only refuses when it would have to declare one.) */
		DomQNameRelease(pOut);
		return DOM_ERR_NAMESPACE;
	}
	if( bSpec && pOut->zPrefix
	 && xmlStrEqual(pOut->zPrefix,(const xmlChar *)"xml")
	 && !DomUriIs(zUri,DOM_XML_NS_URI) ){
		DomQNameRelease(pOut);
		return DOM_ERR_NAMESPACE;
	}
	if( bSpec ){
		/* The DOM spec's pairing, which php applies to a created ATTRIBUTE: the
		 * xmlns namespace may only be spelled by an xmlns name, and an xmlns
		 * name may name nothing else. */
		int bXmlnsPrefix = pOut->zPrefix != 0
			&& xmlStrEqual(pOut->zPrefix,(const xmlChar *)"xmlns");
		if( (bXmlnsName || bXmlnsPrefix) != DomUriIs(zUri,DOM_XMLNS_NS_URI) ){
			DomQNameRelease(pOut);
			return DOM_ERR_NAMESPACE;
		}
	}
	return 0;
}
/*
 * The namespace a node in zUri should carry, declared on pAnchor when the
 * document has none.  php REUSES a binding it can find by URI as long as that
 * binding has a prefix, takes the caller's prefix when it has to declare and
 * the prefix is free, and otherwise generates `default`, `default1`, ... --
 * which is why asking for a prefix another URI already owns quietly answers
 * `default:x` rather than refusing.
 *
 * bNeedPrefix is the CREATE side (`createAttributeNS`), where an unprefixed
 * name still gets a generated prefix; the SET side may declare the DEFAULT
 * namespace instead.
 */
static xmlNsPtr DomFindPrefixedNs(xmlNodePtr pNode,const char *zUri)
{
	xmlNodePtr p;
	for( p = pNode ; p ; p = p->parent ){
		xmlNsPtr pNs;
		if( p->type != XML_ELEMENT_NODE ){
			continue;
		}
		for( pNs = p->nsDef ; pNs ; pNs = pNs->next ){
			if( pNs->prefix == 0 || pNs->href == 0
			 || !xmlStrEqual(pNs->href,(const xmlChar *)zUri) ){
				continue;
			}
			/* ...and only if a nearer declaration has not taken the prefix. */
			if( xmlSearchNs(pNode->doc,pNode,pNs->prefix) == pNs ){
				return pNs;
			}
		}
	}
	return 0;
}
/*
 * Declare a binding of zUri on pAnchor under a prefix nothing there has taken:
 * zBase, then zBase1, zBase2...  php starts from `default` for a namespace
 * with no prefix of its own and from the prefix ITSELF when it is re-spelling
 * one an inner declaration has shadowed (which is where `p1` comes from).
 *
 * bScope is what "nothing there has taken" means. xmlNewNs only refuses a second
 * declaration on the SAME element, which is the whole test for a re-spelling
 * (the shadowing declaration is the one being written). An attribute ARRIVING
 * needs the stronger one -- a prefix bound anywhere in scope is taken, or the
 * declaration written here would shadow it and re-point every node under it.
 */
static xmlNsPtr DomNsGenerateEx(xmlNodePtr pAnchor,const char *zUri,const xmlChar *zBase,
	int bScope,int iFirst)
{
	xmlNsPtr pNs = 0;
	int i;
	for( i = iFirst ; i < 1000 + iFirst ; i++ ){
		char zGen[256];
		const char *zB = zBase ? (const char *)zBase : "default";
		if( SyStrlen(zB) > sizeof(zGen)-16 ){
			zB = "default";
		}
		if( i == 0 ){
			SyBufferFormat(zGen,sizeof(zGen),"%s",zB);
		}else{
			SyBufferFormat(zGen,sizeof(zGen),"%s%d",zB,i);
		}
		if( bScope && xmlSearchNs(pAnchor->doc,pAnchor,(const xmlChar *)zGen) != 0 ){
			/* Taken -- by a declaration IN SCOPE, which xmlNewNs does not see:
			 * it only refuses a second one on the same element. */
			continue;
		}
		pNs = xmlNewNs(pAnchor,(const xmlChar *)zUri,(const xmlChar *)zGen);
		if( pNs ){
			DomNsMarkMinted(pNs);
			return pNs;
		}
	}
	return 0;
}
static xmlNsPtr DomNsGenerate(xmlNodePtr pAnchor,const char *zUri,const xmlChar *zBase)
{
	return DomNsGenerateEx(pAnchor,zUri,zBase,0,0);
}
/* A binding of this URI an ATTRIBUTE can use: one that carries a prefix. */
static xmlNsPtr DomNsReuse(xmlNodePtr pAnchor,const char *zUri)
{
	xmlNsPtr pNs = xmlSearchNsByHref(pAnchor->doc,pAnchor,(const xmlChar *)zUri);
	if( pNs && pNs->prefix ){
		return pNs;   /* including libxml's implicit `xml` binding */
	}
	/* Bound, but only WITHOUT a prefix, which does not serve an attribute: a
	 * prefixed binding of the same URI further out still does. */
	return pNs ? DomFindPrefixedNs(pAnchor,zUri) : 0;
}
static xmlNsPtr DomNsResolve(xmlNodePtr pAnchor,const char *zUri,const xmlChar *zPrefix,
	int bNeedPrefix,int bModern)
{
	xmlNsPtr pNs;
	if( !bNeedPrefix ){
		pNs = DomNsReuse(pAnchor,zUri);
		if( pNs ){
			return pNs;
		}
	}
	/* The CREATE side asks libxml's own question and no more: a document that
	 * binds this URI to the default namespace AND to a prefix answers the
	 * default one there, and php then declares its own rather than looking for
	 * the prefixed binding the SET side would have found. */
	pNs = xmlSearchNsByHref(pAnchor->doc,pAnchor,(const xmlChar *)zUri);
	if( bNeedPrefix ){
		if( pNs && pNs->prefix ){
			return pNs;
		}
		pNs = 0;   /* a prefix-less binding is no use to an attribute */
	}
	/* A prefix-less binding stops php from declaring another one under the
	 * caller's prefix -- what happens then is a generated one. */
	if( pNs == 0 && (zPrefix != 0 || !bNeedPrefix) ){
		if( !bNeedPrefix && zPrefix
		 && (xmlStrEqual(zPrefix,(const xmlChar *)"xml")
		  || xmlStrEqual(zPrefix,(const xmlChar *)"xmlns")) ){
			/* A RESERVED prefix cannot be declared, and php does not paper over
			 * that with a generated one: it refuses. (Nothing is refused when
			 * the URI already had a binding -- the prefix is never consulted
			 * then, which is why `setAttributeNS($uri,'xml:id',..)` succeeds on
			 * a document that binds $uri and fails on one that does not.) */
			return 0;
		}
		pNs = xmlNewNs(pAnchor,(const xmlChar *)zUri,zPrefix);
		if( pNs ){
			DomNsMarkMinted(pNs);
			return pNs;
		}
	}
	/* The invented prefix is spelt differently by the two trees: the 2004 one
	 * writes `default`, `default1`, ... and php 8.4's writes `ns1`, `ns2`, ...
	 * -- numbered from ONE there, and only against the declarations this very
	 * element makes, so an `ns1` an ANCESTOR binds is shadowed rather than
	 * stepped over. */
	return bModern
		? DomNsGenerateEx(pAnchor,zUri,(const xmlChar *)"ns",0,1)
		: DomNsGenerate(pAnchor,zUri,0);
}
/*
 * The namespace a node CREATED in zUri carries, which is a different rule from
 * either side above and php's smallest one: a binding already in scope is used
 * whatever prefix was asked for -- for a fresh node that means only libxml's own
 * `xml` declaration, which is why every `createElementNS($XML_NS, ...)` comes
 * back spelled `xml:` -- and otherwise the node declares zUri on ITSELF under
 * the caller's prefix, with no generated prefix and no fallback: the three
 * reserved-name rules php checks here (`dom_get_ns`) are a refusal, not a
 * rename. NULL means Namespace Error.
 */
static xmlNsPtr DomNsForCreate(xmlNodePtr pNode,const char *zUri,const xmlChar *zPrefix)
{
	xmlNsPtr pNs = xmlSearchNsByHref(pNode->doc,pNode,(const xmlChar *)zUri);
	if( pNs ){
		return pNs;
	}
	if( zPrefix != 0
	 && ((xmlStrEqual(zPrefix,(const xmlChar *)"xml") && !DomUriIs(zUri,DOM_XML_NS_URI))
	  || (xmlStrEqual(zPrefix,(const xmlChar *)"xmlns") && !DomUriIs(zUri,DOM_XMLNS_NS_URI))
	  || (DomUriIs(zUri,DOM_XMLNS_NS_URI)
	   && !xmlStrEqual(zPrefix,(const xmlChar *)"xmlns"))) ){
		return 0;
	}
	pNs = xmlNewNs(pNode,(const xmlChar *)zUri,zPrefix);
	DomNsMarkMinted(pNs);
	return pNs;
}
/*
 * A declaration that lands on pElem takes the SPELLING away from every node
 * under it that reached its namespace through a declaration this one now
 * shadows -- the node still points at a binding nothing can name from there, so
 * a re-parse of the serialized document reads it in the wrong namespace (or in
 * none).  php re-points those nodes at a binding of their OWN URI: one still in
 * scope when there is one, and otherwise a fresh declaration on pElem under
 * their own prefix numbered up (`p` -> `p1`), or `default` when they had none.
 *
 * Only called when a write actually declared something, which is what keeps it
 * off the ordinary path.
 */
static int DomNsIsParked(xmlDocPtr pDoc,xmlNsPtr pNs);
static int DomNsIsFactory(xmlNsPtr pNs);
static void DomNsRespell(xmlNodePtr pNode,int bAttr,int bModern,int bWrite)
{
	xmlNsPtr pNs = pNode->ns,pAlt;
	/* php declares what it needs on the node that NEEDS it -- the element
	 * itself, or the element an attribute belongs to. */
	xmlNodePtr pSite = bAttr ? pNode->parent : pNode;
	if( pNs == 0 || pNs->href == 0 || pSite == 0 ){
		return;
	}
	if( bModern && pNs->prefix == 0 && DomNsIsParked(pNode->doc,pNs) ){
		/* php's namespaced tree re-declares no DEFAULT: a binding it left
		 * declared nowhere -- one the factory minted (DomNsForCreateModern), or
		 * one a write removed -- has no spelling to lose, and its serializer
		 * writes nothing for it.  The 2004 tree gives every removed binding
		 * back, which is the whole difference between the two here.  A PREFIXED
		 * one is respelled on both: there the serializer must name the prefix,
		 * so php's own output carries the declaration too. */
		return;
	}
	pAlt = xmlSearchNs(pNode->doc,pNode,pNs->prefix);
	if( pAlt == pNs ){
		return;   /* the prefix still names this very binding */
	}
	/* The two doors settle a broken spelling differently, and php's answers
	 * only line up when they are asked apart.
	 *
	 * A WRITE that rebinds a prefix takes any binding of the URI still in
	 * scope, whatever its prefix -- an attribute a PREFIXED one (DomNsReuse),
	 * an element the default one as happily.
	 *
	 * A REMOVAL re-declares the node's OWN prefix instead, and reuses only a
	 * binding that is that same prefix bound to that same URI -- which is how
	 * a declaration an ancestor already makes absorbs the node, and how one
	 * that merely binds the URI under ANOTHER prefix does not. Reusing by URI
	 * there re-prefixed nodes php leaves spelled as they were written:
	 * `<r xmlns="urn:d" xmlns:q="urn:d">` losing its default read back as
	 * `<q:r>`, and its whole subtree with it. */
	if( bWrite ){
		pAlt = bAttr ? DomNsReuse(pNode,(const char *)pNs->href)
		             : xmlSearchNsByHref(pNode->doc,pNode,pNs->href);
	}else if( pAlt != 0 && !xmlStrEqual(pAlt->href,pNs->href) ){
		pAlt = 0;
	}
	if( pAlt == 0 ){
		/* A declaration that was REMOVED leaves that prefix free again, and php
		 * re-declares it unchanged on the node that still needs it. */
		pAlt = xmlNewNs(pSite,pNs->href,pNs->prefix);
		/* A re-declaration of an invented binding is invented too -- and on
		 * php 8.4's tree so is every re-declaration: php keeps declarations
		 * as attributes, adds none here, and its serializer writes this one
		 * because the node needs it, not because the map lists it. */
		if( pAlt && (bModern || !DomNsIsSpelt(pNs)) ){
			DomNsMarkMinted(pAlt);
		}
	}
	if( pAlt == 0 ){
		pAlt = DomNsGenerate(pSite,(const char *)pNs->href,pNs->prefix);
	}
	if( pAlt ){
		pNode->ns = pAlt;
	}
}
/* How many declarations this element makes. Only an element makes one, and
 * php 8.4's attribute map counts them ahead of the attributes. */
static int DomNsDefCount(xmlNodePtr pElem)
{
	xmlNsPtr pNs;
	int n = 0;
	if( pElem == 0 || pElem->type != XML_ELEMENT_NODE ){
		return 0;
	}
	for( pNs = pElem->nsDef ; pNs ; pNs = pNs->next ){
		n++;
	}
	return n;
}
static void DomNsReconcile(xmlNodePtr pElem,int bModern,int bWrite)
{
	xmlNodePtr pCur = pElem;
	while( pCur ){
		xmlAttrPtr pAttr;
		if( pCur->type == XML_ELEMENT_NODE ){
			DomNsRespell(pCur,0,bModern,bWrite);
			for( pAttr = pCur->properties ; pAttr ; pAttr = pAttr->next ){
				if( pAttr->type == XML_ATTRIBUTE_NODE ){
					DomNsRespell((xmlNodePtr)pAttr,1,bModern,bWrite);
				}
			}
		}
		pCur = DomWalkNext(pCur,pElem);
	}
}
/*
 * A declaration is freed with the element that carries it, so one REMOVED from
 * an element cannot simply be dropped: a node further down may still point at
 * it. It goes where libxml's own document teardown will free it and nothing
 * resolves through it -- `doc->oldNs`, which is what php's `dom_set_old_ns`
 * writes to.
 */
static void DomNsPark(xmlNodePtr pOwner,xmlNsPtr pNs)
{
	xmlDocPtr pDoc = pOwner->doc;
	xmlNsPtr pTail;
	pNs->next = 0;
	/* The list's HEAD must stay libxml's own `xml` declaration, because
	 * xmlSearchNs answers doc->oldNs DIRECTLY for the `xml` prefix. Asking for
	 * it is what builds it. */
	xmlSearchNs(pDoc,pOwner,(const xmlChar *)"xml");
	if( pDoc->oldNs == 0 ){
		pDoc->oldNs = pNs;
		return;
	}
	for( pTail = pDoc->oldNs ; pTail->next ; pTail = pTail->next ){}
	pTail->next = pNs;
}
/* Is pNs one of the document's PARKED bindings -- declared on no element, and
 * so resolvable from nowhere? The list is short: libxml's own `xml`
 * declaration, whatever a write removed, and the unprefixed bindings the
 * namespaced factory hands out. */
static int DomNsIsParked(xmlDocPtr pDoc,xmlNsPtr pNs)
{
	xmlNsPtr pCur;
	if( pDoc == 0 || pNs == 0 ){
		return 0;
	}
	for( pCur = pDoc->oldNs ; pCur ; pCur = pCur->next ){
		if( pCur == pNs ){
			return 1;
		}
	}
	return 0;
}
/*
 * A parked binding is the one thing libxml's reconciliation cannot cope with:
 * finding a namespace it can resolve from nowhere, it mints a declaration for
 * it on the spot under a generated prefix (`default`, then `default1`) -- and
 * that declaration is exactly what the binding must never acquire. php never
 * meets this because its namespaced tree does not reconcile at all; here the
 * walk steps over those nodes instead, by taking the namespace off them for the
 * duration and handing it back after. Nothing else about them changes: they are
 * already spelled the only way they can be spelled.
 */
typedef struct DomNsHold DomNsHold;
struct DomNsHold {
	xmlNodePtr *apNode;    /* the nodes the namespace was taken from */
	xmlNsPtr *apNs;        /* and what each one carried */
	int nUsed;
	int nAlloc;
};
static void DomNsHoldInit(DomNsHold *pHold)
{
	pHold->apNode = 0;
	pHold->apNs = 0;
	pHold->nUsed = 0;
	pHold->nAlloc = 0;
}
/* Remember what pNode carries, so it can be handed back. 0 means the memory was
 * not there: the caller stops collecting and leaves the rest of the walk alone,
 * which costs a spelling rather than the tree. */
static int DomNsHoldAdd(DomNsHold *pHold,xmlNodePtr pNode)
{
	if( pHold->nUsed == pHold->nAlloc ){
		int nNew = pHold->nAlloc ? pHold->nAlloc * 2 : 8;
		xmlNodePtr *apNode;
		xmlNsPtr *apNs;
		apNode = (xmlNodePtr *)xmlRealloc(pHold->apNode,
			(size_t)nNew * sizeof(xmlNodePtr));
		if( apNode == 0 ){
			return 0;
		}
		pHold->apNode = apNode;
		apNs = (xmlNsPtr *)xmlRealloc(pHold->apNs,(size_t)nNew * sizeof(xmlNsPtr));
		if( apNs == 0 ){
			return 0;
		}
		pHold->apNs = apNs;
		pHold->nAlloc = nNew;
	}
	pHold->apNode[pHold->nUsed] = pNode;
	pHold->apNs[pHold->nUsed] = pNode->ns;
	pHold->nUsed++;
	return 1;
}
static void DomNsHoldParked(DomNsHold *pHold,xmlNodePtr pRoot)
{
	xmlNodePtr pCur = pRoot;
	DomNsHoldInit(pHold);
	while( pCur ){
		if( pCur->type == XML_ELEMENT_NODE ){
			xmlAttrPtr pAttr;
			if( pCur->ns != 0 && pCur->ns->prefix == 0
			 && DomNsIsParked(pCur->doc,pCur->ns) ){
				if( !DomNsHoldAdd(pHold,pCur) ){
					return;
				}
				pCur->ns = 0;
			}
			/* An attribute's binding needs holding for the same reason and
			 * under any prefix -- the factory that minted it cannot declare it
			 * anywhere, so libxml would mint the declaration on every insert
			 * and php mints none, ever. Only a MINTED one: a binding parked
			 * because a write removed it is still owed a declaration. */
			for( pAttr = pCur->properties ; pAttr ; pAttr = pAttr->next ){
				if( DomNsIsFactory(pAttr->ns) ){
					if( !DomNsHoldAdd(pHold,(xmlNodePtr)pAttr) ){
						return;
					}
					pAttr->ns = 0;
				}
			}
		}
		pCur = DomWalkNext(pCur,pRoot);
	}
}
static void DomNsReleaseParked(DomNsHold *pHold)
{
	int i;
	for( i = 0 ; i < pHold->nUsed ; ++i ){
		pHold->apNode[i]->ns = pHold->apNs[i];
	}
	if( pHold->apNode ){
		xmlFree(pHold->apNode);
	}
	if( pHold->apNs ){
		xmlFree(pHold->apNs);
	}
}
/* libxml's own reconciliation, with the parked bindings held out of its way. */
static void DomReconciliateNs(xmlNodePtr pNode)
{
	DomNsHold sHold;
	DomNsHoldParked(&sHold,pNode);
	xmlReconciliateNs(pNode->doc,pNode);
	DomNsReleaseParked(&sHold);
}
/*
 * php's `dom_relink_ns_decls`, the DEFAULT-namespace half, which its namespaced
 * tree runs over the whole document before canonicalizing it and undoes after.
 *
 * An element's default namespace is not what the element POINTS at, it is what
 * the nearest `xmlns=` in scope says -- so php hands the canonicalizer the
 * declaration it would find rather than the binding the node carries, and a
 * binding declared nowhere becomes no namespace at all. Without it libxml
 * canonicalizes from the pointer, which puts an `xmlns=` on the descendants of
 * a node whose namespace the document never declares (and, for a descendant in
 * NO namespace, one that says it is).
 *
 * A declaration that IS in scope answers itself here, so the pass is a no-op on
 * every document that was parsed rather than built.
 */
/*
 * ...and the bindings a parser or factory MINTED as a default namespace (no
 * prefix, spelled by nothing): php's map has no such declaration, so to its
 * canonicalizer it is not there -- a parsed `<svg>` canonicalizes `<svg>`, no
 * `xmlns=`. They are taken off their elements for the run and put back after,
 * each where it was. A prefixed minted binding stays: an attribute it names
 * (`xlink:href`) needs its declaration, and php writes it.
 */
typedef struct DomNsHide DomNsHide;
struct DomNsHide {
	xmlNodePtr *apOwner;   /* the element a declaration came off */
	xmlNsPtr *apNs;        /* the declaration */
	xmlNsPtr *apPrev;      /* the one before it on nsDef, or 0 at the head */
	int nUsed,nAlloc;
};
static void DomC14NHideMinted(DomNsHide *pHide,xmlNodePtr pRoot)
{
	xmlNodePtr pCur = pRoot;
	SyZero(pHide,sizeof(*pHide));
	while( pCur ){
		if( pCur->type == XML_ELEMENT_NODE ){
			xmlNsPtr pPrev = 0,pNs = pCur->nsDef;
			while( pNs ){
				xmlNsPtr pNext = pNs->next;
				if( pNs->prefix == 0 && !DomNsIsSpelt(pNs) ){
					if( pHide->nUsed >= pHide->nAlloc ){
						int nNew = pHide->nAlloc ? pHide->nAlloc * 2 : 8;
						xmlNodePtr *a1 = (xmlNodePtr *)xmlRealloc(pHide->apOwner,(size_t)nNew * sizeof(xmlNodePtr));
						xmlNsPtr *a2,*a3;
						if( a1 == 0 ){
							return;
						}
						pHide->apOwner = a1;
						a2 = (xmlNsPtr *)xmlRealloc(pHide->apNs,(size_t)nNew * sizeof(xmlNsPtr));
						if( a2 == 0 ){
							return;
						}
						pHide->apNs = a2;
						a3 = (xmlNsPtr *)xmlRealloc(pHide->apPrev,(size_t)nNew * sizeof(xmlNsPtr));
						if( a3 == 0 ){
							return;
						}
						pHide->apPrev = a3;
						pHide->nAlloc = nNew;
					}
					pHide->apOwner[pHide->nUsed] = pCur;
					pHide->apNs[pHide->nUsed] = pNs;
					pHide->apPrev[pHide->nUsed] = pPrev;
					pHide->nUsed++;
					if( pPrev ){
						pPrev->next = pNext;
					}else{
						pCur->nsDef = pNext;
					}
					pNs->next = 0;
				}else{
					pPrev = pNs;
				}
				pNs = pNext;
			}
		}
		pCur = DomWalkNext(pCur,pRoot);
	}
}
static void DomC14NShowMinted(DomNsHide *pHide)
{
	int i;
	/* in reverse, so each goes back after the declaration it followed */
	for( i = pHide->nUsed - 1 ; i >= 0 ; --i ){
		xmlNsPtr pNs = pHide->apNs[i],pPrev = pHide->apPrev[i];
		if( pPrev ){
			pNs->next = pPrev->next;
			pPrev->next = pNs;
		}else{
			pNs->next = pHide->apOwner[i]->nsDef;
			pHide->apOwner[i]->nsDef = pNs;
		}
	}
	if( pHide->apOwner ){ xmlFree(pHide->apOwner); }
	if( pHide->apNs ){ xmlFree(pHide->apNs); }
	if( pHide->apPrev ){ xmlFree(pHide->apPrev); }
}
/*
 * ...and the bindings php 8.4's attribute doors park on the document
 * (setAttributeNS, createAttributeNS): declared on no element, so libxml's
 * canonicalizer writes `k2="2"` with no declaration at all. php's relink pass
 * gives every element a declaration for each of its attributes' namespaces
 * whose prefix the element does not already declare -- `xmlns="urn:b"` for an
 * unprefixed one -- so for the run each parked binding gets a copy on its
 * element, taken off and freed after.
 */
static void DomC14NDeclareParked(DomNsHide *pAdd,xmlNodePtr pRoot)
{
	xmlNodePtr pCur = pRoot;
	SyZero(pAdd,sizeof(*pAdd));
	while( pCur ){
		if( pCur->type == XML_ELEMENT_NODE ){
			xmlAttrPtr pAttr;
			for( pAttr = pCur->properties ; pAttr ; pAttr = pAttr->next ){
				xmlNsPtr pNs = pAttr->ns,pHave,pNew;
				if( pNs == 0 || pNs->href == 0 || !DomNsIsParked(pCur->doc,pNs)
				 || (pNs->prefix && xmlStrEqual(pNs->prefix,(const xmlChar *)"xml")) ){
					continue;
				}
				for( pHave = pCur->nsDef ; pHave ; pHave = pHave->next ){
					if( xmlStrEqual(pHave->prefix,pNs->prefix) ){
						break;
					}
				}
				if( pHave ){
					continue;
				}
				if( pAdd->nUsed >= pAdd->nAlloc ){
					int nNew = pAdd->nAlloc ? pAdd->nAlloc * 2 : 8;
					xmlNodePtr *a1 = (xmlNodePtr *)xmlRealloc(pAdd->apOwner,(size_t)nNew * sizeof(xmlNodePtr));
					xmlNsPtr *a2;
					if( a1 == 0 ){
						return;
					}
					pAdd->apOwner = a1;
					a2 = (xmlNsPtr *)xmlRealloc(pAdd->apNs,(size_t)nNew * sizeof(xmlNsPtr));
					if( a2 == 0 ){
						return;
					}
					pAdd->apNs = a2;
					pAdd->nAlloc = nNew;
				}
				pNew = xmlNewNs(0,pNs->href,pNs->prefix);
				if( pNew == 0 ){
					return;
				}
				/* at the head, as php's alloc does */
				pNew->next = pCur->nsDef;
				pCur->nsDef = pNew;
				pAdd->apOwner[pAdd->nUsed] = pCur;
				pAdd->apNs[pAdd->nUsed] = pNew;
				pAdd->nUsed++;
			}
		}
		pCur = DomWalkNext(pCur,pRoot);
	}
}
static void DomC14NUndeclareParked(DomNsHide *pAdd)
{
	int i;
	for( i = pAdd->nUsed - 1 ; i >= 0 ; --i ){
		xmlNodePtr pOwner = pAdd->apOwner[i];
		xmlNsPtr pNs = pAdd->apNs[i],*pp;
		for( pp = &pOwner->nsDef ; *pp ; pp = &(*pp)->next ){
			if( *pp == pNs ){
				*pp = pNs->next;
				break;
			}
		}
		xmlFreeNs(pNs);
	}
	if( pAdd->apOwner ){ xmlFree(pAdd->apOwner); }
	if( pAdd->apNs ){ xmlFree(pAdd->apNs); }
}
static void DomC14NHoldDefaults(DomNsHold *pHold,xmlNodePtr pRoot)
{
	xmlNodePtr pCur = pRoot;
	DomNsHoldInit(pHold);
	while( pCur ){
		if( pCur->type == XML_ELEMENT_NODE && pCur->ns != 0 && pCur->ns->prefix == 0 ){
			xmlNsPtr pInScope = xmlSearchNs(pCur->doc,pCur,0);
			if( pInScope != pCur->ns ){
				if( !DomNsHoldAdd(pHold,pCur) ){
					return;
				}
				pCur->ns = pInScope;
			}
		}
		pCur = DomWalkNext(pCur,pRoot);
	}
}
/*
 * The namespace a node created through the NAMESPACED factory carries, which is
 * a smaller rule than the 2004 one: php 8.4's tree binds exactly the prefix it
 * was asked for and reuses nothing -- not a declaration of the same URI already
 * in scope, and not libxml's own `xml` binding -- so on a document that binds
 * $uri to `p`, `createElementNS($uri,'x')` comes back spelled `x` where the
 * 2004 door spells it `p:x`, and `createElementNS($XML_NS,'x')` comes back
 * spelled `x` where the 2004 door spells it `xml:x`.
 *
 * And an UNPREFIXED binding is declared NOWHERE. php's namespaced tree keeps
 * its bindings off the elements entirely -- a per-document table hands them out
 * and the canonicalizer mints the declarations it needs at output time -- so a
 * default namespace out of this factory leaves no `xmlns=` behind: the element
 * canonicalizes as `<s></s>` at the node, at every ancestor and after an insert,
 * and whatever default declaration IS in scope is the one that names it. Here
 * the binding rides on `doc->oldNs`, which is where a REMOVED declaration
 * already goes: freed with the document, and resolvable from nothing.
 */
static xmlNsPtr DomNsForCreateModern(xmlNodePtr pNode,const char *zUri,
	const xmlChar *zPrefix)
{
	xmlNsPtr pNs;
	if( zPrefix != 0
	 && ((xmlStrEqual(zPrefix,(const xmlChar *)"xml") && !DomUriIs(zUri,DOM_XML_NS_URI))
	  || (xmlStrEqual(zPrefix,(const xmlChar *)"xmlns") && !DomUriIs(zUri,DOM_XMLNS_NS_URI))
	  || (DomUriIs(zUri,DOM_XMLNS_NS_URI)
	   && !xmlStrEqual(zPrefix,(const xmlChar *)"xmlns"))) ){
		return 0;
	}
	if( zPrefix != 0 ){
		if( xmlStrEqual(zPrefix,(const xmlChar *)"xml") ){
			/* libxml will not MINT a binding for the reserved prefix -- it
			 * answers NULL and the caller read that as php's refusal. php
			 * reaches the document's own built-in one instead, which is why
			 * `createElementNS($XML_NS, 'xml:y')` is an element there and was
			 * the Namespace Error here. */
			return xmlSearchNs(pNode->doc,(xmlNodePtr)pNode->doc,
				(const xmlChar *)"xml");
		}
		pNs = xmlNewNs(pNode,(const xmlChar *)zUri,zPrefix);
		DomNsMarkMinted(pNs);
		return pNs;
	}
	/* Unowned: xmlNewNs() with no element allocates without linking, and the
	 * park list owns it from there. */
	pNs = xmlNewNs(0,(const xmlChar *)zUri,0);
	if( pNs ){
		DomNsPark(pNode,pNs);
	}
	return pNs;
}
/*
 * Which parked bindings came out of the namespaced factory.
 *
 * `doc->oldNs` holds two unrelated things: a declaration a write REMOVED from
 * an element, which every reconciliation must still be free to re-declare
 * somewhere, and a binding the namespaced factory minted, which must never
 * acquire a declaration at all. Being parked does not tell them apart -- an
 * adopted node's removed `xmlns:p` is parked exactly like a minted one -- and
 * telling them apart by prefix stops working the moment an ATTRIBUTE is the
 * one being minted, because that factory parks every prefix it is given. So
 * the minted ones are marked, in the one field an xmlNs has spare.
 */
static const int DomNsFactoryTag = 0;
/*
 * ...and, beside it, which declarations the engine MINTED to bind a name
 * rather than being asked for by a program.
 *
 * php 8.4 answers a declaration from the attribute map, but only one a
 * document actually SPELLS: a parsed `xmlns:p`, or one written through the
 * `xmlns` attribute door.  The binding `createElementNS('urn:q','q:c')` or
 * `setAttributeNS('urn:p','p:z',..)` has to invent to name what it made is
 * not in the map, though it serializes exactly like one.  Being on an
 * element's nsDef does not tell the two apart, so the invented ones are
 * marked -- with their own tag, since a parked factory binding is a narrower
 * thing the reconciliation asks about by itself.
 */
static const int DomNsMintedTag = 0;
/* A declaration the modern saver minted for an ATTRIBUTE's binding, alive only
 * while the bytes are written: php writes it in the attribute list, right
 * ahead of the first attribute that uses it, not with the element's own. */
static const int DomNsAttrMintTag = 0;
static void DomNsMarkMinted(xmlNsPtr pNs)
{
	if( pNs && pNs->_private == 0 ){
		pNs->_private = (void *)&DomNsMintedTag;
	}
}
/*
 * The HTML parser mints bindings of its own for exactly the same reason, and
 * php's parser does not spell them either: an `<html>` root is in the XHTML
 * namespace, an `<svg>` subtree in SVG's and a `<math>` one in MathML's
 * whether or not the source wrote an `xmlns=`, and an `xlink:href` inside a
 * foreign element carries the xlink namespace with no `xmlns:xlink` anywhere.
 * Those bindings answer `namespaceURI` and are minted onto the output by a
 * serializer that needs them, and they are on no attribute map.
 */
PH7_PRIVATE void PH7_DomNsMarkUnspelt(xmlNsPtr pNs)
{
	DomNsMarkMinted(pNs);
}
/* ...and an ATTRIBUTE's binding the parser has to give a name no element can
 * declare (an `xmlns:xlink` naming another URI than the binding already
 * there): free-standing and parked on the document, as the factory's are. */
static xmlNsPtr DomNsForCreateModernAttr(xmlNodePtr pAttr,const char *zUri,
	const xmlChar *zPrefix);
PH7_PRIVATE xmlNsPtr PH7_DomNsForParsedAttr(xmlNodePtr pAttr,const char *zUri,const char *zPrefix)
{
	return DomNsForCreateModernAttr(pAttr,zUri,(const xmlChar *)zPrefix);
}
/* Is this a declaration the document spells, and so one php's map lists? */
static int DomNsIsSpelt(xmlNsPtr pNs)
{
	return pNs != 0
		&& pNs->_private != (void *)&DomNsFactoryTag
		&& pNs->_private != (void *)&DomNsMintedTag
		&& pNs->_private != (void *)&DomNsAttrMintTag;
}
/*
 * ...and WHERE on the map a spelt one sits.
 *
 * php's namespaced tree keeps a declaration in the element's PROPERTY chain,
 * beside the attributes, so a parsed `xmlns:p` comes before every attribute --
 * the parser hands an element's declarations over first whatever the source
 * order, which is why `<r a="1" xmlns:p="urn:p"/>` still reads `xmlns:p a` --
 * while one WRITTEN through setAttributeNS lands where it was written: after
 * the attributes the element already had, and before any written next.
 * libxml has no such chain -- a declaration is an xmlNs off nsDef and carries
 * no position at all -- so a written one remembers the attribute it was
 * written AFTER, in the same spare field the marks above use. A value that is
 * neither tag is that anchor, and no anchor is the HEAD of the map, which is
 * both where the parser's declarations sit and where one written onto an
 * element with no attributes yet sits.
 */
static void DomNsMapSetAfter(xmlNsPtr pNs,xmlAttrPtr pAttr)
{
	if( pNs && DomNsIsSpelt(pNs) ){
		pNs->_private = (void *)pAttr;
	}
}
/* The attribute a spelt declaration sits after, or NULL for the head of the
 * map. An anchor whose attribute has left the element reads as the LAST one
 * rather than as a wild pointer: every reader here asks this one question, so
 * they cannot disagree, and the map stays walkable whatever happened to the
 * attribute. */
static xmlAttrPtr DomNsMapAfter(xmlNodePtr pElem,xmlNsPtr pNs)
{
	xmlAttrPtr pAnchor,pCur,pLast = 0;
	if( pNs == 0 || pNs->_private == 0 || !DomNsIsSpelt(pNs) ){
		return 0;
	}
	pAnchor = (xmlAttrPtr)pNs->_private;
	for( pCur = DomAttrList(pElem) ; pCur ; pCur = pCur->next ){
		if( pCur == pAnchor ){
			return pAnchor;
		}
		pLast = pCur;
	}
	return pLast;
}
/* An attribute leaving its element takes no declaration with it: php's chain
 * closes over the gap, so one written after this attribute is now written
 * after the attribute before it. Every door that unlinks an attribute says so
 * before the unlink, while the anchor's predecessor can still be read. */
static void DomAttrGoing(xmlNodePtr pNode)
{
	xmlNodePtr pElem;
	xmlNsPtr pNs;
	if( pNode == 0 || pNode->type != XML_ATTRIBUTE_NODE ){
		return;
	}
	pElem = pNode->parent;
	if( pElem == 0 || pElem->type != XML_ELEMENT_NODE ){
		return;
	}
	for( pNs = pElem->nsDef ; pNs ; pNs = pNs->next ){
		if( pNs->_private == (void *)pNode && DomNsIsSpelt(pNs) ){
			DomNsMapSetAfter(pNs,((xmlAttrPtr)pNode)->prev);
		}
	}
}
/*
 * An attribute a removal verb takes off its element (php's
 * dom_remove_attribute). An attribute PHP holds is only unlinked -- its
 * wrapper's release frees it later, as every detached node is freed -- and
 * one nobody holds is freed now by the same walk, which keeps any of its text
 * children PHP still holds. xmlRemoveProp freed both outright.
 */
/*
 * xmlSetProp and xmlSetNsProp REPLACE an existing attribute's value by freeing
 * its text children, and a PHP variable may hold one of those -- `$t =
 * $attr->firstChild; $el->setAttribute(...)`. php unlinks the held ones first
 * (they read as detached afterwards) and lets libxml free the rest; these two
 * do the same, the second finding the attribute exactly as xmlSetProp does
 * (a prefixed name resolves its prefix in scope, or stays a plain name).
 */
static void DomAttrHeldChildrenOut(xmlAttrPtr pAttr)
{
	xmlNodePtr pChild,pNext;
	if( pAttr == 0 || pAttr->type != XML_ATTRIBUTE_NODE ){
		return;
	}
	for( pChild = pAttr->children ; pChild ; pChild = pNext ){
		/* A held child's wrapper names the tree it is parked on. */
		phl_domnode *pHeld = pChild->_private
			? DomResOf((ph7_class_instance *)pChild->_private) : 0;
		pNext = pChild->next;
		if( pHeld && pHeld->pShell ){
			xmlUnlinkNode(pChild);
			DomOrphanAdd(pHeld->pShell,pChild);
		}
	}
}
static void DomSetPropGoing(xmlNodePtr pElem,xmlNsPtr pNs,const xmlChar *zName)
{
	const xmlChar *zLocal = zName;
	if( pNs == 0 && zName && zName[0] ){
		int nPfx = 0;
		const xmlChar *zAfter = xmlSplitQName3(zName,&nPfx);
		if( zAfter ){
			xmlChar *zPfx = xmlStrndup(zName,nPfx);
			pNs = xmlSearchNs(pElem->doc,pElem,zPfx);
			xmlFree(zPfx);
			if( pNs ){
				zLocal = zAfter;
			}
		}
	}
	DomAttrHeldChildrenOut(xmlHasNsProp(pElem,zLocal,pNs ? pNs->href : 0));
}
static void DomAttrDispose(ph7_context *pCtx,phl_domnode *pNd,xmlAttrPtr pAttr)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_hashmap *pCache;
	DomAttrGoing((xmlNodePtr)pAttr);
	xmlUnlinkNode((xmlNodePtr)pAttr);
	pCache = DomCache(&(*pVm),PH7_NativeAttrObj(PH7_ContextThis(pCtx),DOM_DOC));
	if( pAttr->_private || pCache == 0 ){
		DomOrphanAdd(pNd->pShell,(xmlNodePtr)pAttr);
		return;
	}
	DomFreeDetached(&(*pVm),pCache,pNd->pShell,(xmlNodePtr)pAttr);
}
/*
 * A COPY carries the marks, and the positions, over.
 *
 * libxml builds every declaration on a copy with xmlNewNs, whose spare field is
 * zero, so a copied element came back claiming the engine's minted bindings
 * were spelt -- `$el->cloneNode()` listed an `xmlns:k` on the attribute map
 * that the original never listed -- and stood a written declaration back at the
 * head of the map. The copy's nsDef list is the source's, in order, with
 * anything libxml had to invent for the copy appended after it: a copy of a
 * marked declaration takes its mark, an anchor is re-read as the attribute at
 * the same position in the COPY's property list, and an invented one is a
 * binding no document spells, so it is minted.
 *
 * The children are walked in step for the same reason, and no deeper than
 * libxml's own copier already went to build them.
 */
static void DomNsCopyMarks(xmlNodePtr pSrc,xmlNodePtr pDst)
{
	xmlNodePtr pS,pD;
	if( pSrc == 0 || pDst == 0 ){
		return;
	}
	if( pSrc->type == XML_ELEMENT_NODE && pDst->type == XML_ELEMENT_NODE ){
		xmlNsPtr pSNs = pSrc->nsDef,pDNs = pDst->nsDef;
		for( ; pSNs && pDNs ; pSNs = pSNs->next,pDNs = pDNs->next ){
			if( !DomNsIsSpelt(pSNs) ){
				pDNs->_private = pSNs->_private;
				continue;
			}
			pDNs->_private = 0;
			if( DomNsMapAfter(pSrc,pSNs) ){
				xmlAttrPtr pAnchor = DomNsMapAfter(pSrc,pSNs),pCur;
				int iAt = 0;
				for( pCur = DomAttrList(pSrc) ; pCur && pCur != pAnchor ; pCur = pCur->next ){
					iAt++;
				}
				DomNsMapSetAfter(pDNs,DomAttrAt(pDst,iAt));
			}
		}
		for( ; pDNs ; pDNs = pDNs->next ){
			DomNsMarkMinted(pDNs);
		}
	}
	for( pS = pSrc->children,pD = pDst->children ; pS && pD ; pS = pS->next,pD = pD->next ){
		DomNsCopyMarks(pS,pD);
	}
}
static void DomNsMarkFactory(xmlNsPtr pNs)
{
	if( pNs ){
		pNs->_private = (void *)&DomNsFactoryTag;
	}
}
static int DomNsIsFactory(xmlNsPtr pNs)
{
	return pNs != 0 && pNs->_private == (void *)&DomNsFactoryTag;
}
/*
 * The same rule for an ATTRIBUTE out of the namespaced factory, where it is not
 * even a choice: an `xmlAttr` has no `nsDef`, so there is nowhere on the node to
 * declare anything. The binding is minted free-standing and parked, whatever
 * prefix it carries -- which is exactly what php's namespaced tree does, and
 * what makes the three answers it gives fall out: a document with no ROOT
 * ELEMENT still answers (the 2004 door declares on the root, so it cannot), the
 * prefix asked for is the prefix reported, and nothing is reused until the
 * attribute is written somewhere and a serializer resolves it.
 *
 * The `xml` prefix is the one binding that cannot be minted: libxml refuses to
 * build a second declaration of its own reserved namespace and answers NULL, so
 * ask the document for the implicit one instead.
 */
static xmlNsPtr DomNsForCreateModernAttr(xmlNodePtr pAttr,const char *zUri,
	const xmlChar *zPrefix)
{
	xmlNsPtr pNs;
	if( zPrefix != 0 && xmlStrEqual(zPrefix,(const xmlChar *)"xml")
	 && DomUriIs(zUri,DOM_XML_NS_URI) ){
		return xmlSearchNs(pAttr->doc,(xmlNodePtr)pAttr->doc,(const xmlChar *)"xml");
	}
	pNs = xmlNewNs(0,(const xmlChar *)zUri,zPrefix);
	if( pNs ){
		DomNsMarkFactory(pNs);
		DomNsPark(pAttr,pNs);
	}
	return pNs;
}
/*
 * The binding php 8.4's setAttributeNS() gives an attribute: the prefix the
 * caller wrote (none for an unprefixed name) on the URI, declared on no
 * element -- `$attr->prefix` reads it back, lookupPrefix() does not see it,
 * and the serializer declares or generates whatever the bytes need. A parked
 * factory binding of the same pair is shared (php's namespace mapper hands
 * out one per pair), so setting an attribute in a loop parks one.
 */
static xmlNsPtr DomNsForSetModernAttr(xmlNodePtr pElem,const char *zUri,
	const xmlChar *zPrefix)
{
	xmlNsPtr pNs;
	if( zPrefix != 0 && xmlStrEqual(zPrefix,(const xmlChar *)"xml")
	 && DomUriIs(zUri,DOM_XML_NS_URI) ){
		return xmlSearchNs(pElem->doc,(xmlNodePtr)pElem->doc,(const xmlChar *)"xml");
	}
	for( pNs = pElem->doc ? pElem->doc->oldNs : 0 ; pNs ; pNs = pNs->next ){
		if( DomNsIsFactory(pNs) && pNs->href && xmlStrEqual(pNs->href,(const xmlChar *)zUri)
		 && (zPrefix == 0 ? pNs->prefix == 0
		     : (pNs->prefix != 0 && xmlStrEqual(pNs->prefix,zPrefix))) ){
			return pNs;
		}
	}
	pNs = xmlNewNs(0,(const xmlChar *)zUri,zPrefix);
	if( pNs ){
		DomNsMarkFactory(pNs);
		DomNsPark(pElem,pNs);
	}
	return pNs;
}
/*
 * php's `dom_reconcile_ns`, which every mutator runs on the node it LINKED.
 * Without it a move wrote documents that are not XML in both directions:
 * appending a node whose namespace was declared on the ancestor it just left
 * emitted `<p:b k="1"/>` with the prefix bound nowhere, and appending one that
 * carries its own declaration (`createElementNS`, or a chunk `appendXML` built)
 * emitted a second copy of a declaration the new parent already makes.
 *
 * The strip is php's own test: same URI, and either the node's declaration
 * carries NO prefix -- then any binding of that URI in scope replaces it, even
 * a prefixed one, which is how an appended `createElementNS($uri,'y')` comes
 * out spelled `p:y` -- or the in-scope binding spells it the same way.
 *
 * The re-pointing after it is libxml's own `xmlReconciliateNs`, called here
 * rather than paraphrased: it re-points EVERY node of the subtree at the first
 * in-scope binding of its URI found from the inserted node -- so a URI two
 * prefixes bind is respelled to the first of them, which the setAttributeNS
 * respeller (DomNsReconcile, which only touches a node whose spelling BROKE)
 * does not do -- and declares one on the inserted node for a URI nothing in
 * scope binds any more (including one a DESCENDANT declares, since the search
 * only ever looks up).
 */
static void DomNsStrip(xmlNodePtr pNode,xmlNodePtr pScopeAt)
{
	xmlNsPtr pCur = pNode->nsDef,pPrev = 0;
	if( pNode->doc == 0 ){
		/* Nothing would own a removed declaration, and a node under it may
		 * still point at one: leave the element's list alone. */
		return;
	}
	while( pCur ){
		xmlNsPtr pNext = pCur->next;
		xmlNsPtr pScope = pCur->href
			? xmlSearchNsByHref(pNode->doc,pScopeAt,pCur->href) : 0;
		if( pScope != 0
		 && (pCur->prefix == 0
		  || (pScope->prefix != 0 && xmlStrEqual(pScope->prefix,pCur->prefix))) ){
			if( pPrev ){
				pPrev->next = pNext;
			}else{
				pNode->nsDef = pNext;
			}
			DomNsPark(pNode,pCur);
		}else{
			pPrev = pCur;
		}
		pCur = pNext;
	}
}
/*
 * php runs the strip on the node it linked and NO deeper -- a redundant
 * declaration one level down survives an `appendChild` -- but a FRAGMENT is
 * spliced by a second function that walks each moved child WHOLE, so the same
 * subtree arriving that way comes out stripped at every depth. bDeep is that
 * difference, and both halves are measurable.
 *
 * The deep walk judges every node against the same scope -- the INSERTION
 * POINT, not each node's own parent -- so a declaration duplicated inside the
 * moved subtree survives when the new parent does not make it too.
 */
/*
 * php 8.4's tree copies a node with its own helper, which points every copied
 * element and attribute at the SOURCE's binding and lets the modern
 * reconciliation map it to the same prefix and URI in the copy's document.
 * libxml's copier resolves instead: an attribute whose binding is parked (the
 * one setAttributeNS() makes) is found nowhere and arrives in no namespace,
 * an element whose unprefixed binding is parked arrives under a generated
 * `default:` prefix, and a lone attribute arrives bare.  So each node of the
 * copy is given back the source's prefix and URI -- the copy's in-scope
 * binding when that is the same, else one of its own, minted on an element
 * and parked for an attribute -- and a declaration libxml invented for the
 * copy that nothing points at any more goes.
 */
static int DomNsCopyUsed(xmlNodePtr pTop,xmlNsPtr pNs)
{
	xmlNodePtr pCur = pTop;
	while( pCur ){
		if( pCur->type == XML_ELEMENT_NODE ){
			xmlAttrPtr pAttr;
			if( pCur->ns == pNs ){
				return 1;
			}
			for( pAttr = pCur->properties ; pAttr ; pAttr = pAttr->next ){
				if( pAttr->ns == pNs ){
					return 1;
				}
			}
		}
		pCur = DomWalkNext(pCur,pTop);
	}
	return 0;
}
static int DomNsSameBinding(xmlNsPtr pA,xmlNsPtr pB)
{
	return pA != 0 && pB != 0 && xmlStrEqual(pA->prefix,pB->prefix)
		&& pA->href != 0 && pB->href != 0 && xmlStrEqual(pA->href,pB->href);
}
static void DomNsCopyModernNode(xmlNodePtr pS,xmlNodePtr pD)
{
	if( pD->type == XML_ATTRIBUTE_NODE ){
		xmlNsPtr pIn;
		if( pS->ns == 0 || pS->ns->href == 0 || DomNsSameBinding(pS->ns,pD->ns) ){
			return;
		}
		pIn = (pD->parent && pD->parent->type == XML_ELEMENT_NODE)
			? xmlSearchNs(pD->doc,pD->parent,pS->ns->prefix) : 0;
		if( pIn && pIn->href && xmlStrEqual(pIn->href,pS->ns->href) ){
			pD->ns = pIn;
		}else{
			xmlNsPtr pOwn = DomNsForCreateModernAttr(pD,(const char *)pS->ns->href,pS->ns->prefix);
			if( pOwn ){
				pD->ns = pOwn;
			}
		}
		return;
	}
	if( pD->type == XML_ELEMENT_NODE && pS->ns && pS->ns->href
	 && !DomNsSameBinding(pS->ns,pD->ns) ){
		xmlNsPtr pIn = xmlSearchNs(pD->doc,pD,pS->ns->prefix);
		if( pIn && pIn->href && xmlStrEqual(pIn->href,pS->ns->href) ){
			pD->ns = pIn;
		}else{
			xmlNsPtr pOwn = xmlNewNs(pD,pS->ns->href,pS->ns->prefix);
			if( pOwn ){
				DomNsMarkMinted(pOwn);
				pD->ns = pOwn;
			}
		}
	}
}
static void DomNsCopyModernWalk(xmlNodePtr pSrc,xmlNodePtr pDst)
{
	xmlNodePtr pS,pD;
	DomNsCopyModernNode(pSrc,pDst);
	if( pDst->type == XML_ELEMENT_NODE && pSrc->type == XML_ELEMENT_NODE ){
		xmlAttrPtr pSA,pDA;
		for( pSA = pSrc->properties,pDA = pDst->properties ; pSA && pDA ;
		     pSA = pSA->next,pDA = pDA->next ){
			DomNsCopyModernNode((xmlNodePtr)pSA,(xmlNodePtr)pDA);
		}
	}else if( pDst->type != XML_DOCUMENT_NODE && pDst->type != XML_HTML_DOCUMENT_NODE
	       && pDst->type != XML_DOCUMENT_FRAG_NODE ){
		return;
	}
	for( pS = pSrc->children,pD = pDst->children ; pS && pD ; pS = pS->next,pD = pD->next ){
		if( pS->type != pD->type ){
			break;
		}
		if( pS->type == XML_ELEMENT_NODE ){
			DomNsCopyModernWalk(pS,pD);
		}
	}
}
static void DomNsCopyModern(xmlNodePtr pSrc,xmlNodePtr pDst)
{
	xmlNodePtr pCur;
	if( pSrc == 0 || pDst == 0 || pSrc->type != pDst->type ){
		return;
	}
	DomNsCopyModernWalk(pSrc,pDst);
	if( pDst->type == XML_ATTRIBUTE_NODE ){
		return;
	}
	/* The declarations libxml added for the copy: past the source's list on
	 * each element, and marked minted by DomNsCopyMarks already. */
	for( pCur = pDst ; pCur ; pCur = DomWalkNext(pCur,pDst) ){
		xmlNsPtr pDef,pPrev = 0,pNext;
		if( pCur->type != XML_ELEMENT_NODE ){
			continue;
		}
		for( pDef = pCur->nsDef ; pDef ; pDef = pNext ){
			pNext = pDef->next;
			if( !DomNsIsSpelt(pDef) && !DomNsCopyUsed(pCur,pDef) ){
				if( pPrev ){
					pPrev->next = pNext;
				}else{
					pCur->nsDef = pNext;
				}
				DomNsPark(pCur,pDef);
			}else{
				pPrev = pDef;
			}
		}
	}
}
/*
 * php 8.4's tree reconciles nothing the 2004 way (php_dom_libxml_reconcile_
 * modern): a linked node keeps its prefix and its URI, and declarations are
 * the serializer's business.  libxml's xmlReconciliateNs judges every node of
 * the subtree from the INSERTED node's scope, so a binding a descendant
 * declares on itself -- each `createElementNS()` child, a parsed `xmlns:y`
 * two levels down -- was declared again on the inserted node and written
 * there, and an attribute whose binding was out of scope lost nothing only by
 * luck.  Here each node is judged from where it STANDS: the binding its own
 * prefix finds in scope when that is the same URI, and otherwise one of its
 * own -- a minted declaration on an element, as createElementNS() makes, and
 * a parked one for an attribute, as setAttributeNS() makes.  A minted
 * declaration the scope above already makes the same way goes, since it
 * would only be written twice; a spelt one is an attribute php keeps.
 */
static void DomNsOnInsertModern(xmlNodePtr pTop)
{
	xmlNodePtr pCur = pTop;
	xmlDocPtr pDoc = pTop->doc;
	while( pCur ){
		if( pCur->type == XML_ELEMENT_NODE ){
			xmlNsPtr pDef = pCur->nsDef,pPrev = 0;
			xmlAttrPtr pAttr;
			while( pDef ){
				xmlNsPtr pNext = pDef->next;
				xmlNsPtr pAbove = (!DomNsIsSpelt(pDef) && pDef->href && pCur->parent)
					? xmlSearchNs(pDoc,pCur->parent,pDef->prefix) : 0;
				if( pAbove && pAbove->href && xmlStrEqual(pAbove->href,pDef->href) ){
					if( pPrev ){
						pPrev->next = pNext;
					}else{
						pCur->nsDef = pNext;
					}
					DomNsPark(pCur,pDef);
				}else{
					pPrev = pDef;
				}
				pDef = pNext;
			}
			if( pCur->ns && pCur->ns->href && !DomNsIsParked(pDoc,pCur->ns) ){
				xmlNsPtr pIn = xmlSearchNs(pDoc,pCur,pCur->ns->prefix);
				xmlNsPtr pBy;
				if( pIn && pIn->href && xmlStrEqual(pIn->href,pCur->ns->href) ){
					pCur->ns = pIn;
				}else if( (pBy = xmlSearchNsByHref(pDoc,pCur,pCur->ns->href)) != 0
				       && pBy->prefix != 0 ){
					/* Its own prefix is bound to nothing here, or to another
					 * URI, but a PREFIXED binding of its URI is in scope: php's
					 * serializer writes the element under that prefix (its
					 * "preferred prefix" from the namespace prefix map). */
					pCur->ns = pBy;
				}else{
					xmlNsPtr pOwn = xmlNewNs(pCur,pCur->ns->href,pCur->ns->prefix);
					if( pOwn ){
						DomNsMarkMinted(pOwn);
						pCur->ns = pOwn;
					}
				}
			}
			for( pAttr = pCur->properties ; pAttr ; pAttr = pAttr->next ){
				xmlNsPtr pIn;
				if( pAttr->ns == 0 || pAttr->ns->href == 0 || DomNsIsParked(pDoc,pAttr->ns) ){
					continue;
				}
				pIn = xmlSearchNs(pDoc,pCur,pAttr->ns->prefix);
				if( pIn && pIn->href && xmlStrEqual(pIn->href,pAttr->ns->href) ){
					pAttr->ns = pIn;
				}else{
					xmlNsPtr pOwn = DomNsForCreateModernAttr((xmlNodePtr)pAttr,
						(const char *)pAttr->ns->href,pAttr->ns->prefix);
					if( pOwn ){
						pAttr->ns = pOwn;
					}
				}
			}
		}
		pCur = DomWalkNext(pCur,pTop);
	}
}
static void DomNsOnInsertEx(phl_xmldoc *pShell,xmlNodePtr pNode,int bDeep)
{
	DomNsHold sHold;
	if( pNode == 0 || pNode->type != XML_ELEMENT_NODE ){
		return;
	}
	if( pShell && pShell->iSxFamily == 2 && pNode->doc ){
		DomNsOnInsertModern(pNode);
		return;
	}
	/* Held BEFORE the strip, so that only bindings ALREADY unreachable are kept
	 * out of the reconciliation. One the strip is about to park is a redundant
	 * declaration, and the nodes under it must still be re-pointed at whatever
	 * replaced it -- which is the reconciliation's whole job. */
	DomNsHoldParked(&sHold,pNode);
	if( bDeep ){
		xmlNodePtr pCur = pNode,pAt = pNode->parent;
		while( pCur ){
			if( pCur->type == XML_ELEMENT_NODE ){
				DomNsStrip(pCur,pAt);
			}
			pCur = DomWalkNext(pCur,pNode);
		}
	}else{
		DomNsStrip(pNode,pNode->parent);
	}
	xmlReconciliateNs(pNode->doc,pNode);
	DomNsReleaseParked(&sHold);
}
/*
 * The namespace an attribute NODE carries once it is linked onto pElem. Its own
 * ns struct is a declaration of wherever it came FROM, and moving the node does
 * not move that: written unchanged it emitted `p:k="1"` with the prefix bound
 * NOWHERE, and -- when the target's scope binds that prefix to something else --
 * bound to the WRONG URI, which is the worse half, because those bytes parse
 * back cleanly as an attribute in a namespace the program never wrote.
 *
 * php keeps the spelling when the attribute's own declaration is still in scope
 * here, even if a nearer one binds the same URI under another prefix. Otherwise
 * it takes any binding of the URI in scope -- INCLUDING a prefix-less one, where
 * the attribute then serializes with no prefix at all and still answers the URI,
 * which is NOT how the by-NAME writes resolve (there an attribute always wants a
 * prefixed binding, DomNsReuse) -- and otherwise declares one here under the
 * attribute's own prefix, numbered up when that prefix is taken (`p` -> `p1`).
 */
static void DomNsAttrArrive(xmlNodePtr pElem,xmlAttrPtr pAttr)
{
	xmlNsPtr pNs = pAttr->ns;
	if( pNs == 0 || pNs->href == 0 ){
		return;
	}
	if( DomUriIs((const char *)pNs->href,DOM_XMLNS_NS_URI) ){
		/* An attribute in the xmlns namespace IS a declaration, and php resolves
		 * nothing for it: `xmlns="urn:z"` stays spelled that way wherever it is
		 * written, and never acquires a declaration of the xmlns namespace. */
		return;
	}
	if( DomNsIsFactory(pNs) ){
		/* Out of the namespaced factory, and declared nowhere on purpose: php
		 * resolves nothing for it on arrival either, so the attribute keeps
		 * answering the prefix it was ASKED for however the document spells
		 * that URI, and each serializer settles the spelling its own way. */
		return;
	}
	if( xmlSearchNs(pElem->doc,pElem,pNs->prefix) == pNs ){
		return;
	}
	pNs = xmlSearchNsByHref(pElem->doc,pElem,pAttr->ns->href);
	if( pNs ){
		pAttr->ns = pNs;
		return;
	}
	pNs = DomNsGenerateEx(pElem,(const char *)pAttr->ns->href,pAttr->ns->prefix,1,0);
	if( pNs == 0 ){
		return;
	}
	pAttr->ns = pNs;
	/*
	 * A declaration LANDED on this element, and php then judges its whole
	 * subtree from HERE: a descendant whose namespace is declared further down
	 * is re-pointed at a fresh declaration on this element -- even though the
	 * one it had is still in scope where it stands. That is libxml's
	 * xmlReconciliateNs, and it runs ONLY on this path: an arriving attribute
	 * that needed no declaration leaves the subtree exactly as it was, which is
	 * measurable both ways.
	 */
	DomReconciliateNs(pElem);
}
/* A namespace DECLARATION on this element: php's setAttributeNS writes one
 * when the name is `xmlns` or its prefix is, and REBINDS the one already
 * there rather than adding a second. */
static void DomNsDeclare(xmlNodePtr pElem,const xmlChar *zPrefix,const char *zHref)
{
	xmlNsPtr pNs;
	xmlAttrPtr pLast;
	for( pNs = pElem->nsDef ; pNs ; pNs = pNs->next ){
		int bSame = zPrefix == 0 ? pNs->prefix == 0
			: (pNs->prefix != 0 && xmlStrEqual(pNs->prefix,zPrefix));
		if( bSame ){
			xmlChar *zNew = xmlStrdup((const xmlChar *)zHref);
			if( zNew == 0 ){
				return;
			}
			if( pNs->href ){
				xmlFree((xmlChar *)pNs->href);
			}
			pNs->href = zNew;
			/* Writing one SPELLS it, even where the binding rebound is one the
			 * engine had minted -- the HTML parser's implied XHTML or SVG
			 * binding is the case, and after the write php lists it on the
			 * attribute map like any other. */
			if( !DomNsIsSpelt(pNs) ){
				/* ...and it is a NEW attribute to php, written after the
				 * attributes the element carries now. */
				pNs->_private = 0;
				for( pLast = DomAttrList(pElem) ; pLast && pLast->next ; pLast = pLast->next ){
					;
				}
				DomNsMapSetAfter(pNs,pLast);
			}
			return;   /* a REBIND keeps the position the declaration already had */
		}
	}
	/* A new one is written where the program writes it: after the attributes
	 * the element carries now, and before whatever is written next. */
	for( pLast = DomAttrList(pElem) ; pLast && pLast->next ; pLast = pLast->next ){
		;
	}
	DomNsMapSetAfter(xmlNewNs(pElem,(const xmlChar *)zHref,zPrefix),pLast);
}

/*
 * ===== Namespace DECLARATIONS, which php answers from the attribute surface =====
 *
 * `xmlns:x="urn:x"` is not an attribute in libxml -- it is an xmlNs on the
 * element's nsDef chain -- but php answers it from `getAttributeNode('xmlns:x')`
 * (as a DOMNameSpaceNode), from `getAttribute`, `hasAttribute`,
 * `removeAttribute`, `toggleAttribute` and `getAttributeNames`, which is how a
 * program reads or drops one.  Here every one of those said the declaration was
 * not there: `hasAttribute('xmlns:x')` was false and `getAttribute('xmlns:x')`
 * was "" on a document whose root declares it.
 *
 * The lookup is the element's OWN declarations, not the ones in scope: a child
 * answers false for a prefix its parent declared.
 */
#define DOM_XMLNS_NAME "xmlns"

/*
 * The declaration this element makes for zPrefix (NULL for the DEFAULT one),
 * and only one the document SPELLS -- every caller below is a door onto the
 * attribute surface, and a binding the engine minted is on no attribute
 * surface.  It is the HTML parser that makes the difference visible: its tree
 * is namespaced whatever the source wrote, so a bare `<html>` carries a
 * binding of the XHTML namespace and a bare `<svg>` one of SVG's, and php
 * answers `hasAttribute('xmlns')` false on both.
 */
static xmlNsPtr DomNsDeclOf(xmlNodePtr pElem,const xmlChar *zPrefix,int bAll)
{
	xmlNsPtr pNs;
	if( pElem == 0 || pElem->type != XML_ELEMENT_NODE ){
		return 0;
	}
	for( pNs = pElem->nsDef ; pNs ; pNs = pNs->next ){
		if( !bAll && !DomNsIsSpelt(pNs) ){
			continue;
		}
		if( zPrefix == 0 ? pNs->prefix == 0
		                 : (pNs->prefix != 0 && xmlStrEqual(pNs->prefix,zPrefix)) ){
			return pNs;
		}
	}
	return 0;
}
/* ...under the NAME php spells it with: `xmlns` or `xmlns:<prefix>`. */
static xmlNsPtr DomNsDeclByName(xmlNodePtr pElem,const char *zName,int bAll)
{
	sxu32 n = (sxu32)SyStrlen(DOM_XMLNS_NAME);
	if( SyStrlen(zName) < n || SyStrncmp(zName,DOM_XMLNS_NAME,n) != 0 ){
		return 0;
	}
	if( zName[n] == 0 ){
		return DomNsDeclOf(pElem,0,bAll);
	}
	if( zName[n] != ':' ){
		return 0;
	}
	return DomNsDeclOf(pElem,(const xmlChar *)(zName+n+1),bAll);
}
/*
 * php 8.4's tree answers a namespace DECLARATION through the whole attribute
 * map: `attributes` lists `xmlns:p` as a `Dom\Attr` of its own, `length` counts
 * it, and every by-name door on the map finds it.  The 2004 tree lists none --
 * it answers a declaration through DOMNameSpaceNode and nowhere else -- so this
 * is the modern branch alone, and the two shapes never meet on one document.
 *
 * What php hands back is ATTRIBUTE-shaped and not DOMNameSpaceNode's: nodeType
 * 2, `namespaceURI` the xmlns URI rather than the href being bound, `prefix`
 * `xmlns` (null for the default declaration), `localName` the prefix being
 * declared, and a `Dom\Text` child holding the URI.  libxml keeps a declaration
 * in an xmlNs, which is not a node at all -- its `_private` sits where a node's
 * `children` does, so it can never be cast to one -- so a STAND-IN attribute is
 * built per declaration and parked on the shell, the way the notation stand-ins
 * are.  It names the element as its parent but is NOT spliced into the property
 * chain, so nothing that walks or serializes an element ever meets one, while
 * every reader a wrapper asks -- name, prefix, namespaceURI, value, firstChild,
 * ownerElement, parentNode -- reads a real attribute and needs no branch of its
 * own.  One per declaration, so `$m->item(0) === $m->item(0)` holds here too.
 *
 * The declaration stays the live one, so the stand-in tracks it: an href that
 * changed underneath is copied onto the text child IN PLACE rather than by
 * rebuilding the child, which would drop a wrapper someone still holds.
 */
static xmlAttrPtr DomNsAttrFind(phl_xmldoc *pShell,xmlNsPtr pNs)
{
	xmlAttrPtr *apHave = (xmlAttrPtr *)SySetBasePtr(&pShell->aNsAttrs);
	sxu32 n;
	for( n = 0 ; n < SySetUsed(&pShell->aNsAttrs) ; ++n ){
		if( apHave[n]->psvi == (void *)pNs ){
			return apHave[n];
		}
	}
	return 0;
}
static xmlAttrPtr DomNsAttr(phl_xmldoc *pShell,xmlNodePtr pElem,xmlNsPtr pNs)
{
	xmlAttrPtr pAttr;
	xmlNodePtr pTxt;
	xmlNsPtr pOwn;
	const xmlChar *zHref;
	if( pShell == 0 || pElem == 0 || pNs == 0 ){
		return 0;
	}
	zHref = pNs->href ? pNs->href : (const xmlChar *)"";
	pAttr = DomNsAttrFind(pShell,pNs);
	if( pAttr ){
		/* Live: the URI may have been rewritten under it, and the element may
		 * be a different one after an adopt. */
		if( pAttr->children && !xmlStrEqual(pAttr->children->content,zHref) ){
			xmlNodeSetContent(pAttr->children,zHref);
		}
		pAttr->parent = pElem;
		pAttr->doc = pElem->doc;
		return pAttr;
	}
	pAttr = (xmlAttrPtr)xmlMalloc(sizeof(xmlAttr));
	pOwn = (xmlNsPtr)xmlMalloc(sizeof(xmlNs));
	if( pAttr == 0 || pOwn == 0 ){
		if( pAttr ){
			xmlFree(pAttr);
		}
		if( pOwn ){
			xmlFree(pOwn);
		}
		return 0;
	}
	SyZero(pAttr,sizeof(xmlAttr));
	SyZero(pOwn,sizeof(xmlNs));
	pOwn->type = XML_NAMESPACE_DECL;
	pOwn->href = xmlStrdup((const xmlChar *)DOM_XMLNS_NS_URI);
	/* php spells the DEFAULT declaration `xmlns` with NO prefix and a local
	 * name of `xmlns`; a prefixed one is `xmlns:p`, prefix `xmlns`, local `p`. */
	pOwn->prefix = pNs->prefix ? xmlStrdup((const xmlChar *)DOM_XMLNS_NAME) : 0;
	pAttr->type = XML_ATTRIBUTE_NODE;
	pAttr->name = xmlStrdup(pNs->prefix ? pNs->prefix : (const xmlChar *)DOM_XMLNS_NAME);
	pAttr->ns = pOwn;
	pAttr->doc = pElem->doc;
	pAttr->parent = pElem;
	pAttr->psvi = (void *)pNs;          /* the declaration this stands for */
	pTxt = xmlNewDocText(pElem->doc,zHref);
	if( pTxt ){
		pTxt->parent = (xmlNodePtr)pAttr;
		pAttr->children = pAttr->last = pTxt;
	}
	if( SySetPut(&pShell->aNsAttrs,(const void *)&pAttr) != SXRET_OK ){
		if( pTxt ){
			xmlFreeNode(pTxt);
		}
		xmlFreeNs(pOwn);
		if( pAttr->name ){
			xmlFree((xmlChar *)pAttr->name);
		}
		xmlFree(pAttr);
		return 0;
	}
	return pAttr;
}
/* Whether pNode IS one of those stand-ins: an attribute whose psvi names a
 * declaration the shell parked it for. A real attribute's psvi is libxml's
 * own and never answers this. */
static xmlNsPtr DomNsAttrStandIn(phl_xmldoc *pShell,xmlNodePtr pNode)
{
	xmlNsPtr pNs;
	if( pShell == 0 || pNode == 0 || pNode->type != XML_ATTRIBUTE_NODE
	 || ((xmlAttrPtr)pNode)->psvi == 0 ){
		return 0;
	}
	pNs = (xmlNsPtr)((xmlAttrPtr)pNode)->psvi;
	return DomNsAttrFind(pShell,pNs) == (xmlAttrPtr)pNode ? pNs : 0;
}
/*
 * ===== The one sibling chain the two halves of the map share =====
 *
 * php walks an element's declarations and its attributes as a SINGLE list, so
 * a declaration's `nextSibling` can be an attribute and an attribute's
 * `previousSibling` a declaration. The order is the one DomNsMapAfter records:
 * the declarations the map lists at its head, then every attribute, each
 * followed by the declarations written after it -- `xmlns:p` -> `a` -> `xmlns:w`
 * for a document that spells the first and a program that writes the second.
 *
 * libxml keeps declarations off `pElem->properties` entirely, and the stand-ins
 * are deliberately parked on the shell so that nothing which walks or
 * serializes an element ever meets one; splicing them in would break every one
 * of those walks. So the two READERS branch instead, and the chain exists only
 * where it is asked for -- both of them stepping through the one walk below, so
 * that the map's order and the sibling links can never disagree.
 *
 * Only the modern tree lists declarations on the attribute map at all: the
 * 2004 tree answers one through DOMNameSpaceNode, which declares no sibling
 * property and warns on the read, so its chain is libxml's untouched.
 */

/* The declarations written after pAfter (NULL for the map's head), in the order
 * the element makes them: the one after pFrom, or the first when pFrom is NULL. */
static xmlNsPtr DomNsAnchoredNext(xmlNodePtr pElem,xmlAttrPtr pAfter,xmlNsPtr pFrom)
{
	xmlNsPtr pNs;
	int bSeen = pFrom == 0;
	if( pElem == 0 || pElem->type != XML_ELEMENT_NODE ){
		return 0;
	}
	for( pNs = pElem->nsDef ; pNs ; pNs = pNs->next ){
		if( pNs == pFrom ){
			bSeen = 1;
			continue;
		}
		if( !bSeen || !DomNsIsSpelt(pNs) ){
			continue;
		}
		if( DomNsMapAfter(pElem,pNs) == pAfter ){
			return pNs;
		}
	}
	return 0;
}
/* ...the one before pFrom in that same group, and the LAST of it -- what an
 * attribute reads backwards, since the group sits between it and the attribute
 * it follows. */
static xmlNsPtr DomNsAnchoredPrev(xmlNodePtr pElem,xmlAttrPtr pAfter,xmlNsPtr pFrom)
{
	xmlNsPtr pNs,pPrev = 0;
	if( pElem == 0 || pElem->type != XML_ELEMENT_NODE ){
		return 0;
	}
	for( pNs = pElem->nsDef ; pNs ; pNs = pNs->next ){
		if( pNs == pFrom ){
			break;
		}
		if( DomNsIsSpelt(pNs) && DomNsMapAfter(pElem,pNs) == pAfter ){
			pPrev = pNs;
		}
	}
	return pPrev;
}
static xmlNsPtr DomNsAnchoredLast(xmlNodePtr pElem,xmlAttrPtr pAfter)
{
	return DomNsAnchoredPrev(pElem,pAfter,0);
}
/* One step along the merged chain. The cursor is an attribute or a declaration,
 * never both; both NULL is the end. */
static void DomMapWalkFirst(xmlNodePtr pElem,xmlAttrPtr *ppAttr,xmlNsPtr *ppNs)
{
	*ppNs = DomNsAnchoredNext(pElem,0,0);
	*ppAttr = *ppNs ? 0 : DomAttrList(pElem);
}
static void DomMapWalkNext(xmlNodePtr pElem,xmlAttrPtr *ppAttr,xmlNsPtr *ppNs)
{
	if( *ppNs ){
		xmlAttrPtr pAfter = DomNsMapAfter(pElem,*ppNs);
		xmlNsPtr pNext = DomNsAnchoredNext(pElem,pAfter,*ppNs);
		*ppNs = pNext;
		if( pNext == 0 ){
			/* The group is spent: the attribute it follows hands over to the
			 * next attribute, and the HEAD group to the first one. */
			*ppAttr = pAfter ? pAfter->next : DomAttrList(pElem);
		}
		return;
	}
	if( *ppAttr ){
		xmlNsPtr pNext = DomNsAnchoredNext(pElem,*ppAttr,0);
		if( pNext ){
			*ppNs = pNext;
			*ppAttr = 0;
			return;
		}
		*ppAttr = (*ppAttr)->next;
	}
}
static xmlNodePtr DomAttrSiblingNext(int bModern,phl_xmldoc *pShell,xmlNodePtr pNode)
{
	xmlNsPtr pDecl,pNext;
	xmlNodePtr pElem;
	xmlAttrPtr pAnchor;
	if( pNode == 0 ){
		return 0;
	}
	if( !bModern || pNode->type != XML_ATTRIBUTE_NODE ){
		return pNode->next;
	}
	pElem = pNode->parent;
	pDecl = DomNsAttrStandIn(pShell,pNode);
	if( pDecl == 0 ){
		/* A real attribute: whatever was written after it comes first. */
		pNext = DomNsAnchoredNext(pElem,(xmlAttrPtr)pNode,0);
		return pNext ? (xmlNodePtr)DomNsAttr(pShell,pElem,pNext) : pNode->next;
	}
	pAnchor = DomNsMapAfter(pElem,pDecl);
	pNext = DomNsAnchoredNext(pElem,pAnchor,pDecl);
	if( pNext ){
		return (xmlNodePtr)DomNsAttr(pShell,pElem,pNext);
	}
	return (xmlNodePtr)(pAnchor ? pAnchor->next : DomAttrList(pElem));
}
static xmlNodePtr DomAttrSiblingPrev(int bModern,phl_xmldoc *pShell,xmlNodePtr pNode)
{
	xmlNsPtr pDecl,pPrev;
	xmlNodePtr pElem;
	xmlAttrPtr pAnchor;
	if( pNode == 0 ){
		return 0;
	}
	if( !bModern || pNode->type != XML_ATTRIBUTE_NODE ){
		return pNode->prev;
	}
	pElem = pNode->parent;
	pDecl = DomNsAttrStandIn(pShell,pNode);
	if( pDecl == 0 ){
		/* A real attribute, whose predecessor is the last declaration written
		 * after the attribute BEFORE it -- and, for the element's first, the
		 * last of the head group. A detached attribute has neither. */
		pAnchor = ((xmlAttrPtr)pNode)->prev;
		if( pAnchor == 0 && DomAttrList(pElem) != (xmlAttrPtr)pNode ){
			return 0;
		}
		pPrev = DomNsAnchoredLast(pElem,pAnchor);
		return pPrev ? (xmlNodePtr)DomNsAttr(pShell,pElem,pPrev) : (xmlNodePtr)pAnchor;
	}
	pAnchor = DomNsMapAfter(pElem,pDecl);
	pPrev = DomNsAnchoredPrev(pElem,pAnchor,pDecl);
	if( pPrev ){
		return (xmlNodePtr)DomNsAttr(pShell,pElem,pPrev);
	}
	return (xmlNodePtr)pAnchor;
}
/* How many of them the attribute map lists, and the node at that position in
 * the merged order: only the declarations the document SPELLS, never a binding
 * the engine minted to name something it was asked to make. */
static int DomNsMapCount(xmlNodePtr pElem)
{
	xmlNsPtr pNs;
	int iCount = 0;
	if( pElem == 0 || pElem->type != XML_ELEMENT_NODE ){
		return 0;
	}
	for( pNs = pElem->nsDef ; pNs ; pNs = pNs->next ){
		if( DomNsIsSpelt(pNs) ){
			iCount++;
		}
	}
	return iCount;
}
static xmlNodePtr DomMapNodeAt(phl_xmldoc *pShell,xmlNodePtr pElem,int iWant)
{
	xmlAttrPtr pAttr;
	xmlNsPtr pNs;
	DomMapWalkFirst(pElem,&pAttr,&pNs);
	while( iWant > 0 && (pAttr || pNs) ){
		DomMapWalkNext(pElem,&pAttr,&pNs);
		iWant--;
	}
	if( pNs ){
		return (xmlNodePtr)DomNsAttr(pShell,pElem,pNs);
	}
	return (xmlNodePtr)pAttr;
}
/* ...and the same screen on the by-name doors, which read the whole chain. */
static xmlNsPtr DomNsMapSpelt(xmlNsPtr pNs)
{
	return DomNsIsSpelt(pNs) ? pNs : 0;
}
/* The declaration a modern by-(namespace, local name) lookup names: the local
 * name IS the prefix being declared, and `xmlns` names the default one. */
static xmlNsPtr DomNsDeclByLocal(xmlNodePtr pElem,const char *zLocal)
{
	return SyStrncmp(zLocal,DOM_XMLNS_NAME,sizeof(DOM_XMLNS_NAME)) == 0
		? DomNsDeclOf(pElem,0,0)
		: DomNsDeclOf(pElem,(const xmlChar *)zLocal,0);
}
/*
 * Dropping one: the declaration leaves the element's chain, but the xmlNs
 * itself must NOT be freed -- nodes below can still point at it, and php's own
 * answer for that case is a document that keeps saying what it said. The
 * document's oldNs chain owns it from here, so it dies with the document.
 */
static void DomNsDeclRemove(xmlNodePtr pElem,xmlNsPtr pNs)
{
	xmlNsPtr pPrev = 0,pCur;
	xmlDocPtr pDoc = pElem->doc;
	for( pCur = pElem->nsDef ; pCur ; pPrev = pCur,pCur = pCur->next ){
		if( pCur != pNs ){
			continue;
		}
		if( pPrev ){
			pPrev->next = pCur->next;
		}else{
			pElem->nsDef = pCur->next;
		}
		pCur->next = 0;
		if( pDoc == 0 ){
			return;
		}
		/* Through the parking door, which builds libxml's own `xml`
		 * declaration as the chain's HEAD first: xmlSearchNs answers the `xml`
		 * prefix from doc->oldNs directly, so a removed declaration that
		 * became the head -- and was then eliminated, its strings freed --
		 * left every `xml` lookup (the namespace:: axis's included) reading
		 * an empty binding. */
		DomNsPark(pElem,pCur);
		return;
	}
}
/*
 * The 2004 tree's harsher way to drop one.  Removing a declaration by NAME
 * leaves whatever still resolves through it a declaration closer to where it is
 * used; removing it through `removeAttributeNS(<the URI it binds>, <prefix>)`
 * does not -- the binding's own strings are freed, and every element and
 * attribute below that resolved through it is left in NO namespace at all.  So
 * `<a:c a:x="1"/>` under an eliminated `xmlns:a` reads back as `<c x="1"/>`,
 * and a declaration handle still held answers nothing.  Elimination is by
 * POINTER: a second prefix bound to the same URI is untouched.
 */
static void DomNsEliminate(xmlNodePtr pElem,xmlNsPtr pNs)
{
	xmlNodePtr pCur = pElem;
	DomNsDeclRemove(pElem,pNs);
	if( pNs->href ){
		xmlFree((xmlChar *)pNs->href);
		pNs->href = 0;
	}
	if( pNs->prefix ){
		xmlFree((xmlChar *)pNs->prefix);
		pNs->prefix = 0;
	}
	while( pCur ){
		if( pCur->type == XML_ELEMENT_NODE ){
			xmlAttrPtr pAttr;
			if( pCur->ns == pNs ){
				pCur->ns = 0;
			}
			for( pAttr = pCur->properties ; pAttr ; pAttr = pAttr->next ){
				if( pAttr->ns == pNs ){
					pAttr->ns = 0;
				}
			}
		}
		pCur = DomWalkNext(pCur,pElem);
	}
}

/*
 * php's wrapper for one: DOMNameSpaceNode, a class of its own that does NOT
 * extend DOMNode and answers ten properties.  A FRESH object every time (php's
 * two calls are never `===`), so it needs none of the identity cache.
 */
/*
 * The handle for one declaration, kept in the document's identity cache under
 * the xmlNs pointer.  php's two lookups answer two OBJECTS (`===` is false) but
 * the same declaration, and a shared handle is what makes them `==` -- and what
 * stops a loop over `getAttributeNode('xmlns:x')` from allocating one per call.
 */
static phl_domnode * DomNsRes(ph7_vm *pVm,ph7_class_instance *pDoc,phl_xmldoc *pShell,xmlNsPtr pNs)
{
	ph7_hashmap *pCache = DomCache(&(*pVm),pDoc);
	ph7_hashmap_node *pEntry = 0;
	phl_domnode *pRes;
	ph7_value sKey,sVal;
	if( pCache == 0 ){
		return DomNewRes(&(*pVm),pShell,pNs);
	}
	PH7_MemObjInitFromInt(&(*pVm),&sKey,(sxi64)(sxuptr)pNs);
	if( PH7_HashmapLookup(pCache,&sKey,&pEntry) == SXRET_OK && pEntry ){
		ph7_value *pHit = HashmapExtractNodeValue(pEntry);
		if( pHit && (pHit->iFlags & MEMOBJ_RES) ){
			PH7_MemObjRelease(&sKey);
			return (phl_domnode *)pHit->x.pOther;
		}
	}
	pRes = DomNewRes(&(*pVm),pShell,pNs);
	if( pRes ){
		PH7_MemObjInit(&(*pVm),&sVal);
		sVal.x.pOther = pRes;
		sVal.iFlags = MEMOBJ_RES;
		PH7_HashmapInsert(pCache,&sKey,&sVal);
	}
	PH7_MemObjRelease(&sKey);
	return pRes;
}
static ph7_class_instance * DomNewNsNode(ph7_vm *pVm,ph7_class_instance *pDoc,
	phl_xmldoc *pShell,xmlNsPtr pNs,xmlNodePtr pElem)
{
	ph7_class *pClass = PH7_VmExtractClass(&(*pVm),"DOMNameSpaceNode",
		(sxu32)SyStrlen("DOMNameSpaceNode"),FALSE,0);
	ph7_class_instance *pObj = pClass ? PH7_NewClassInstance(&(*pVm),pClass) : 0;
	phl_domnode *pRes = pObj ? DomNsRes(&(*pVm),pDoc,pShell,pNs) : 0;
	if( pRes == 0 ){
		if( pObj ){
			PH7_ClassInstanceUnref(pObj);
		}
		return 0;
	}
	DomSetRes(&(*pVm),pObj,pRes);
	PH7_NativeSetAttrObj(&(*pVm),pObj,DOM_DOC,pDoc);
	{
		ph7_class_instance *pOwn = DomWrap(&(*pVm),pDoc,pShell,pElem);
		PH7_NativeSetAttrObj(&(*pVm),pObj,DOM_NS_OWNER,pOwn);
		if( pOwn ){
			PH7_ClassInstanceUnref(pOwn);   /* the slot took its own */
		}
	}
	return pObj;   /* the CALLER owns this reference */
}
/* Answer one from a native method (php hands back a fresh object every time). */
static int DomResultNsNode(ph7_context *pCtx,phl_domnode *pNd,xmlNsPtr pNs,xmlNodePtr pElem)
{
	ph7_class_instance *pObj = DomNewNsNode(pCtx->pVm,DomThisDoc(pCtx),pNd->pShell,pNs,pElem);
	if( pObj == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	PH7_NativeResultObject(pCtx,pObj);
	return PH7_OK;
}

/*
 * An attribute of pElem by QUALIFIED name, php's own two-step lookup.
 *
 * libxml's xmlHasProp() matches the stored name and ignores namespaces
 * entirely, which is wrong in both directions and was the answer the whole
 * by-name surface gave: `getAttribute('x:b')` found NOTHING (the stored name is
 * `b`, the prefix lives in the node's ns) while `getAttribute('b')` found the
 * NAMESPACED one and `removeAttribute('b')` deleted it.  php looks for an
 * attribute in NO namespace under the whole name first -- which is what finds
 * one written under an unresolvable prefix, stored with the colon in its name --
 * and only then splits the prefix, resolves it in the element's scope and asks
 * again by (local name, URI).  An unresolvable prefix finds nothing.
 *
 * A DTD-declared DEFAULT is not an attribute here: xmlHasNsProp answers the
 * DECLARATION node for those, which is a different node kind entirely.
 */
static xmlAttrPtr DomAttrNoNs(xmlNodePtr pElem,const char *zName)
{
	xmlAttrPtr pAttr;
	if( pElem == 0 || pElem->type != XML_ELEMENT_NODE ){
		return 0;
	}
	pAttr = xmlHasNsProp(pElem,(const xmlChar *)zName,0);
	return (pAttr && pAttr->type == XML_ATTRIBUTE_NODE) ? pAttr : 0;
}
static xmlAttrPtr DomAttr2004(xmlNodePtr pElem,const char *zName)
{
	xmlAttrPtr pAttr = DomAttrNoNs(pElem,zName);
	if( pAttr == 0 && pElem ){
		xmlChar *zPrefix = 0;
		xmlChar *zLocal = xmlSplitQName2((const xmlChar *)zName,&zPrefix);
		if( zLocal ){
			if( zPrefix ){
				xmlNsPtr pNs = xmlSearchNs(pElem->doc,pElem,zPrefix);
				if( pNs ){
					pAttr = xmlHasNsProp(pElem,zLocal,pNs->href);
				}
				xmlFree(zPrefix);
			}
			xmlFree(zLocal);
		}
	}
	return (pAttr && pAttr->type == XML_ATTRIBUTE_NODE) ? pAttr : 0;
}
/*
 * The DTD-declared DEFAULT the 2004 by-name lookup reaches when the element
 * carries no attribute of that name: php's dom_get_attribute_or_nsdecl hands
 * back whatever xmlHasNsProp answers, and that is the ATTLIST declaration for a
 * defaulted name. php then reads it as present (hasAttribute, toggleAttribute),
 * reads its default value (getAttribute), cannot remove it (removeAttribute
 * answers false), and cannot wrap it (getAttributeNode's Error).
 */
static xmlAttributePtr DomAttrDefault2004(xmlNodePtr pElem,const char *zName)
{
	xmlAttrPtr pHit;
	if( pElem == 0 || pElem->type != XML_ELEMENT_NODE ){
		return 0;
	}
	pHit = xmlHasNsProp(pElem,(const xmlChar *)zName,0);
	if( pHit == 0 ){
		xmlChar *zPrefix = 0;
		xmlChar *zLocal = xmlSplitQName2((const xmlChar *)zName,&zPrefix);
		if( zLocal ){
			if( zPrefix ){
				xmlNsPtr pNs = xmlSearchNs(pElem->doc,pElem,zPrefix);
				if( pNs ){
					pHit = xmlHasNsProp(pElem,zLocal,pNs->href);
				}
				xmlFree(zPrefix);
			}
			xmlFree(zLocal);
		}
	}
	return (pHit && pHit->type == XML_ATTRIBUTE_DECL) ? (xmlAttributePtr)pHit : 0;
}
/*
 * ...and php 8.4's rule, which resolves NOTHING.
 *
 * The namespaced tree matches the qualified name as WRITTEN: an attribute
 * carrying a prefix answers only its own prefix and its own local name, spelled
 * exactly, and one carrying none answers only its whole stored name. So two
 * prefixes bound to the same URI are two different names here where the 2004
 * rule -- which resolves the sought prefix and then matches by (local, URI) --
 * makes them one, and that is the whole difference between the trees: on
 * `<r xmlns:p="urn:x" xmlns:q="urn:x"><e p:b="1"/>`, `hasAttribute('q:b')` is
 * true on the old tree and false on the new one.
 *
 * The walk is the property list in order, not a hash, because the question is
 * about the prefix the attribute WEARS and libxml keys its table by the local
 * name alone. php lowercases the sought name first when the element is HTML in
 * an HTML document; that branch is unreachable until the HTML parser lands, so
 * it belongs with the parser and not here.
 */
static int DomQNameIsSpec(const char *zName,xmlNodePtr pNode)
{
	const xmlChar *zLocal = pNode->name;
	if( pNode->ns && pNode->ns->prefix ){
		const char *zPrefix = (const char *)pNode->ns->prefix;
		sxu32 nPrefix = SyStrlen(zPrefix);
		/* The prefix compare stops at the sought name's own NUL when the two
		 * lengths differ, so it never reads past it. */
		if( SyMemcmp(zName,zPrefix,nPrefix) != 0 || zName[nPrefix] != ':' ){
			return 0;
		}
		return xmlStrEqual((const xmlChar *)(zName + nPrefix + 1),zLocal);
	}
	return xmlStrEqual(zLocal,(const xmlChar *)zName);
}
static xmlAttrPtr DomAttrBySpec(xmlNodePtr pElem,const char *zName)
{
	xmlAttrPtr pAttr;
	if( pElem == 0 || pElem->type != XML_ELEMENT_NODE ){
		return 0;
	}
	for( pAttr = pElem->properties ; pAttr ; pAttr = pAttr->next ){
		if( pAttr->type == XML_ATTRIBUTE_NODE && DomQNameIsSpec(zName,(xmlNodePtr)pAttr) ){
			return pAttr;
		}
	}
	return 0;
}
/* The door every by-name reader comes through: the receiver's tree picks the
 * rule, exactly as php's own one helper branches on it. */
static xmlAttrPtr DomAttrByName(xmlNodePtr pElem,const char *zName,int bModern)
{
	return bModern ? DomAttrBySpec(pElem,zName) : DomAttr2004(pElem,zName);
}
/* ...and the name it comes through WITH. Every by-name attribute door folds its
 * argument down before it looks anything up or writes anything, so an HTML
 * document answers `getAttribute('FOO')` out of the `foo` it stored and
 * `setAttribute('BAR')` writes a `bar`. The fold is the element's question, not
 * the document's alone (DomThisHtmlNames), which is why an `<svg>` in the same
 * document keeps `VIEWBOX` exactly as it was spelled. The `*NS` doors do not
 * call this. */
static const char * DomAttrFoldName(ph7_context *pCtx,xmlNodePtr pElem,const char *zName)
{
	char *zFold = DomThisHtmlNames(pCtx,pElem) ? DomAsciiFold(pCtx,zName,0) : 0;
	return zFold ? zFold : zName;
}
static xmlAttrPtr DomAttrByNs(xmlNodePtr pElem,const xmlChar *zUri,const char *zLocal)
{
	xmlAttrPtr pAttr = pElem ? xmlHasNsProp(pElem,(const xmlChar *)zLocal,zUri) : 0;
	return (pAttr && pAttr->type == XML_ATTRIBUTE_NODE) ? pAttr : 0;
}

/* DOMElement::getAttribute(string $qualifiedName): string -- "" when absent */
DOM_METHOD(vm_builtin_DOMElement_getAttribute)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pElem = pNd ? (xmlNodePtr)pNd->pNode : 0;
	const char *zName = DomAttrFoldName(pCtx,pElem,
		nArg > 0 ? ph7_value_to_string(apArg[0],0) : "");
	xmlNsPtr pDecl = DomNsDeclByName(pElem,zName,!DomThisModern(pCtx));
	xmlAttrPtr pAttr = pDecl ? 0 : DomAttrByName(pElem,zName,DomThisModern(pCtx));
	xmlChar *zVal = pAttr ? xmlNodeListGetString(pAttr->doc,pAttr->children,1) : 0;
	if( pDecl ){
		/* A declaration's "value" is the URI it binds. */
		ph7_result_string(pCtx,pDecl->href ? (const char *)pDecl->href : "",-1);
		return PH7_OK;
	}
	if( pAttr == 0 && !DomThisModern(pCtx) ){
		xmlAttributePtr pDef = DomAttrDefault2004(pElem,zName);
		if( pDef ){
			ph7_result_string(pCtx,pDef->defaultValue ? (const char *)pDef->defaultValue : "",-1);
			return PH7_OK;
		}
	}
	if( pAttr == 0 && DomThisModern(pCtx) ){
		/* php 8.4's element answers null for an attribute it does not carry,
		 * where the 2004 one answers "" -- the whole difference between a
		 * `string` return and a `?string` one, and the reason
		 * `getAttribute('x') === null` is the modern absence test. */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	ph7_result_string(pCtx,zVal ? (const char *)zVal : "",-1);
	if( zVal ){
		xmlFree(zVal);
	}
	return PH7_OK;
}
/* DOMElement::hasAttribute(string $qualifiedName): bool */
DOM_METHOD(vm_builtin_DOMElement_hasAttribute)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	const char *zName = DomAttrFoldName(pCtx,pNd ? (xmlNodePtr)pNd->pNode : 0,
		nArg > 0 ? ph7_value_to_string(apArg[0],0) : "");
	ph7_result_bool(pCtx,pNd != 0
		&& (DomAttrByName((xmlNodePtr)pNd->pNode,zName,DomThisModern(pCtx)) != 0
		 || DomNsDeclByName((xmlNodePtr)pNd->pNode,zName,!DomThisModern(pCtx)) != 0
		 || (!DomThisModern(pCtx) && DomAttrDefault2004((xmlNodePtr)pNd->pNode,zName) != 0)));
	return PH7_OK;
}
/* DOMElement::setAttribute(string $qualifiedName, string $value): DOMAttr -- php
 * answers the attribute NODE it wrote, so the write is followed by a wrap. */
DOM_METHOD(vm_builtin_DOMElement_setAttribute)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	const char *zName = DomAttrFoldName(pCtx,pNd ? (xmlNodePtr)pNd->pNode : 0,
		nArg > 1 ? ph7_value_to_string(apArg[0],0) : "");
	const char *zVal = nArg > 1 ? ph7_value_to_string(apArg[1],0) : "";
	xmlAttrPtr pAttr;
	if( pNd == 0 || xmlValidateName((const xmlChar *)zName,0) != 0 ){
		return DomThrowAlways(pCtx,DOM_ERR_INVALID_CHAR);
	}
	if( DomNsDeclByName((xmlNodePtr)pNd->pNode,zName,!DomThisModern(pCtx)) ){
		/* php will not write THROUGH a declaration this element already makes:
		 * the write is dropped and the answer is false. (A name that is not one
		 * yet becomes an ordinary attribute, colon and all.) */
		if( DomThisModern(pCtx) ){
			ph7_result_null(pCtx);
			return PH7_OK;
		}
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( !DomThisModern(pCtx) && DomNameIs(zName,DOM_XMLNS_NAME) ){
		/* The 2004 door reads the bare name as the DEFAULT declaration and
		 * writes one, so `setAttribute('xmlns','urn:z')` puts an `xmlns=` on
		 * the element and nothing on its attribute map -- and it answers a
		 * plain true rather than the attribute node every other name gets,
		 * because there is no attribute node to hand back.  The element does
		 * not MOVE into what it declares (`namespaceURI` stays null, and a
		 * child appended afterwards is in no namespace either); only the
		 * binding is written.  A PREFIXED `xmlns:p` is not this door -- php
		 * writes that one as an ordinary attribute, colon and all, which is
		 * the asymmetry the modern tree drops. */
		DomNsDeclare((xmlNodePtr)pNd->pNode,0,zVal);
		ph7_result_bool(pCtx,1);
		return PH7_OK;
	}
	DomSetPropGoing((xmlNodePtr)pNd->pNode,0,(const xmlChar *)zName);
	xmlSetProp((xmlNodePtr)pNd->pNode,(const xmlChar *)zName,(const xmlChar *)zVal);
	if( DomThisModern(pCtx) ){
		/* php 8.4 declares this one `void`: the write happens and the attribute
		 * node it wrote is not handed back. */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	pAttr = DomAttrByName((xmlNodePtr)pNd->pNode,zName,DomThisModern(pCtx));
	if( pAttr == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	return DomResultNodeOf(pCtx,pNd,(xmlNodePtr)pAttr);
}
/* The 2004 removal answers a bool; the modern one is `void`. */
static void DomResultRemoved(ph7_context *pCtx,int bModern,int bRemoved)
{
	if( bModern ){
		ph7_result_null(pCtx);
	}else{
		ph7_result_bool(pCtx,bRemoved);
	}
}
/* DOMElement::removeAttribute(string $qualifiedName): bool */
DOM_METHOD(vm_builtin_DOMElement_removeAttribute)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pElem = pNd ? (xmlNodePtr)pNd->pNode : 0;
	const char *zName = DomAttrFoldName(pCtx,pElem,
		nArg > 0 ? ph7_value_to_string(apArg[0],0) : "");
	xmlAttrPtr pAttr = DomAttrByName(pElem,zName,DomThisModern(pCtx));
	xmlNsPtr pDecl = pAttr ? 0 : DomNsDeclByName(pElem,zName,!DomThisModern(pCtx));
	/* php 8.4 declares this one `void`, so every answer below is null there --
	 * including the absent one, which is NOT a refusal in either tree. */
	int bModern = DomThisModern(pCtx);
	if( pDecl ){
		/* The declaration goes, and on the 2004 tree whatever still needs it
		 * gets it back -- php answers TRUE either way, and a binding nothing
		 * uses simply vanishes. php 8.4's tree gives back a PREFIXED one only:
		 * a node left pointing at an unprefixed binding declared nowhere still
		 * ANSWERS the namespace there, and the serializer writes nothing. */
		DomNsDeclRemove(pElem,pDecl);
		DomNsReconcile(pElem,bModern,0);
		DomResultRemoved(pCtx,bModern,1);
		return PH7_OK;
	}
	if( pAttr == 0 ){
		/* Absent (or a DTD default): php returns false */
		DomResultRemoved(pCtx,bModern,0);
		return PH7_OK;
	}
	DomAttrDispose(pCtx,pNd,pAttr);
	DomResultRemoved(pCtx,bModern,1);
	return PH7_OK;
}
/*
 * A `?string $namespace` argument as libxml wants it: NULL for php's null,
 * which is how a caller asks for the attribute in NO namespace, and the bytes
 * otherwise.  Handing libxml "" for a null instead is not the same question --
 * "" matches a namespace whose URI is the empty string, which no document has,
 * so `getAttributeNS(null, 'href')` answered "" for every plain attribute.
 */
static const xmlChar * DomArgUri(int nArg,ph7_value **apArg,int iArg)
{
	const char *z = DomArgStrOrNull(nArg,apArg,iArg);
	return (const xmlChar *)z;
}
/*
 * The same argument read on php 8.4's tree, where "no namespace" is spelled
 * two ways.  That tree's FACTORIES already normalize the empty string to null
 * -- `setAttributeNS('', 'a', 'V')` puts `a` in no namespace, not in one whose
 * URI is empty -- and its read side asks the question the same way, so
 * `getAttributeNS('', 'a')` answers what `getAttributeNS(null, 'a')` answers.
 * The 2004 tree does not normalize: there the empty string is a URI like any
 * other and matches nothing a document carries, which is why this is asked of
 * the document rather than applied to every namespace argument.  It is asked
 * only of the doors that LOOK a namespace up; `setIdAttributeNS('', ...)` is
 * Not Found on both trees and keeps the literal argument.
 */
static const xmlChar * DomArgUriLookup(ph7_context *pCtx,int nArg,ph7_value **apArg,int iArg)
{
	const xmlChar *zUri = DomArgUri(nArg,apArg,iArg);
	if( zUri != 0 && zUri[0] == 0 && DomThisModern(pCtx) ){
		return 0;
	}
	return zUri;
}
/* DOMElement::getAttributeNS(?string $namespace, string $localName): string */
DOM_METHOD(vm_builtin_DOMElement_getAttributeNS)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	const xmlChar *zUri = DomArgUriLookup(pCtx,nArg,apArg,0);
	const char *zLocal = nArg > 1 ? ph7_value_to_string(apArg[1],0) : "";
	xmlChar *zVal = pNd ? xmlGetNsProp((xmlNodePtr)pNd->pNode,(const xmlChar *)zLocal,zUri) : 0;
	if( zVal == 0 && pNd && DomUriIs((const char *)zUri,DOM_XMLNS_NS_URI) ){
		/* The other door, the one hasAttributeNS already knew about: a
		 * DECLARATION answers its URI here. `getAttributeNS($XMLNS, 'p')` was ""
		 * on an element declaring `xmlns:p`, where php answers the namespace.
		 * The local name `xmlns` names the DEFAULT declaration, but only in php
		 * 8.4's tree -- the 2004 one reads it as a prefix like any other and so
		 * answers about no element that merely carries `xmlns="..."`. */
		xmlNsPtr pDecl = DomThisModern(pCtx)
			? DomNsDeclByLocal((xmlNodePtr)pNd->pNode,zLocal)
			: DomNsDeclOf((xmlNodePtr)pNd->pNode,(const xmlChar *)zLocal,!DomThisModern(pCtx));
		if( pDecl && pDecl->href ){
			ph7_result_string(pCtx,(const char *)pDecl->href,-1);
			return PH7_OK;
		}
	}
	if( zVal == 0 && DomThisModern(pCtx) ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	ph7_result_string(pCtx,zVal ? (const char *)zVal : "",-1);
	if( zVal ){
		xmlFree(zVal);
	}
	return PH7_OK;
}
/* DOMElement::setAttributeNS(?string $namespace, string $qualifiedName, string $value): void */
DOM_METHOD(vm_builtin_DOMElement_setAttributeNS)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	const char *zUri = DomArgStrOrNull(nArg,apArg,0);
	const char *zQname = nArg > 2 ? ph7_value_to_string(apArg[1],0) : "";
	const char *zVal = nArg > 2 ? ph7_value_to_string(apArg[2],0) : "";
	int bHasUri = zUri != 0 && zUri[0] != 0;
	int bModern = DomThisModern(pCtx);
	xmlNodePtr pNode;
	xmlNsPtr pNs = 0;
	dom_qname sQ;
	int rc,bDecl,nOldDefs;
	if( pNd == 0 ){
		return DomThrowVoid(pCtx,DOM_ERR_NAMESPACE);
	}
	if( zQname[0] == 0 && !bModern ){
		/* php screens the EMPTY name at the parameter, before the DOM sees it --
		 * on the 2004 tree only, where the namespaced one lets the grammar
		 * refuse it like any other name it cannot read. */
		return PH7_VmThrowException(pCtx,"ValueError",
			"DOMElement::setAttributeNS(): Argument #2 ($qualifiedName) must not be empty");
	}
	/*
	 * The name is judged by the tree's own rules, and php 8.4's are the ones it
	 * judges a CREATED attribute by rather than the 2004 SET side's: the name
	 * must be a QName whatever namespace came with it (`:x` and the empty name
	 * are refusals here and writable names there), every grammar failure is the
	 * Invalid Character Error rather than the Namespace Error, and the DOM
	 * spec's two reserved rules -- the xmlns pairing, and the `xml` prefix's own
	 * URI -- are checked on the name instead of at the resolution, so
	 * `setAttributeNS('urn:u','xml:id',..)` is refused here even on a document
	 * that already binds `urn:u`, which the 2004 tree writes as `p:id`.
	 */
	rc = DomQNameParse(zQname,zUri,bModern ? DOM_QN_MATTR : DOM_QN_SET,&sQ);
	if( rc ){
		return DomThrowVoid(pCtx,rc);
	}
	pNode = (xmlNodePtr)pNd->pNode;
	nOldDefs = DomNsDefCount(pNode);
	/* The DECLARATION spelling is the xmlns NAMESPACE plus an xmlns name --
	 * `xmlns:z` binds z, plain `xmlns` binds the default one. Everything else
	 * is an ordinary attribute, including a bare `xmlns` under some other URI:
	 * php writes it as an ATTRIBUTE whose name happens to be `xmlns`, which
	 * serializes beside the declaration already there. */
	bDecl = DomUriIs(zUri,DOM_XMLNS_NS_URI)
		&& (sQ.zPrefix ? xmlStrEqual(sQ.zPrefix,(const xmlChar *)"xmlns")
		               : xmlStrEqual(sQ.zLocal,(const xmlChar *)"xmlns"));
	if( bHasUri && !bDecl ){
		/* An ordinary attribute: find or declare the namespace it names. The
		 * xmlns URI is not special here -- php declares it like any other,
		 * EXCEPT under a prefix, which is the one binding it will not write.
		 * The same goes for the prefix `xmlns` itself: php will REUSE a binding
		 * for it (which is how `setAttributeNS(XML_NS,'xmlns:z')` ends up as
		 * `xml:z`) and refuses to declare one. */
		if( sQ.zPrefix && DomUriIs(zUri,DOM_XMLNS_NS_URI) ){
			DomQNameRelease(&sQ);
			return DomThrowVoid(pCtx,DOM_ERR_NAMESPACE);
		}
		pNs = bModern ? DomNsForSetModernAttr(pNode,zUri,sQ.zPrefix)
			: DomNsResolve(pNode,zUri,sQ.zPrefix,0,0);
		if( pNs == 0 ){
			DomQNameRelease(&sQ);
			return DomThrowVoid(pCtx,DOM_ERR_NAMESPACE);
		}
	}
	if( bDecl ){
		/* The declaration spelling: `xmlns:z` binds z, plain `xmlns` binds the
		 * default namespace, and the VALUE is the URI being bound. */
		DomNsDeclare(pNode,sQ.zPrefix ? sQ.zLocal : 0,zVal);
	}else{
		DomSetPropGoing(pNode,pNs,sQ.zLocal);
		xmlSetNsProp(pNode,pNs,sQ.zLocal,(const xmlChar *)zVal);
	}
	/* Either path may have declared something here -- and a declaration, new or
	 * rebound, can take the spelling away from what is already below it. */
	if( bDecl || DomNsDefCount(pNode) != nOldDefs ){
		DomNsReconcile(pNode,DomThisModern(pCtx),1);
	}
	DomQNameRelease(&sQ);
	return PH7_OK;
}

/* ===== Attribute NODES ===== */

/*
 * The half of the attribute surface that hands out (and takes) the attribute
 * NODE rather than its string.  It is how a program moves an attribute between
 * elements, reads one it has held across an edit, or asks which attributes an
 * element carries at all -- and none of it existed here, so `getAttributeNode`
 * was a `Call to undefined method` and every idiom built on it stopped at the
 * first line.
 */

/* The xmlAttr a DOMAttr-typed argument stands for (already screened by ZPP:
 * anything that is not a DOMAttr never reaches the body). */
static xmlAttrPtr DomAttrArg(ph7_value *pVal)
{
	phl_domnode *pNd = DomObjArg(pVal);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	return (pNode && pNode->type == XML_ATTRIBUTE_NODE) ? (xmlAttrPtr)pNode : 0;
}
/* libxml's own name-only question, which the getAttributeNode family asks.
 * php 8.5.9's setAttributeNode asked it too; 8.5.10 matches the namespace as
 * well, so the displacement doors no longer come here. */
static xmlAttrPtr DomAttrByLocal(xmlNodePtr pElem,const char *zName)
{
	xmlAttrPtr pAttr = pElem ? xmlHasProp(pElem,(const xmlChar *)zName) : 0;
	return (pAttr && pAttr->type == XML_ATTRIBUTE_NODE) ? pAttr : 0;
}
/* Append an attribute to an element's property list. The list is its own chain
 * (pElem->properties), not the child chain, which is why DomLinkLast will not
 * do: an attribute spliced among the CHILDREN serializes inside the tag body. */
static void DomAttrLinkLast(xmlNodePtr pElem,xmlAttrPtr pAttr)
{
	xmlAttrPtr pLast = pElem->properties;
	pAttr->parent = pElem;
	pAttr->doc = pElem->doc;
	pAttr->next = 0;
	if( pLast == 0 ){
		pElem->properties = pAttr;
		pAttr->prev = 0;
		return;
	}
	while( pLast->next ){
		pLast = pLast->next;
	}
	pLast->next = pAttr;
	pAttr->prev = pLast;
}
/* ...and at a POSITION: before pRef, which must be one of pElem's own --
 * insertBefore against an attribute reference, and replaceChild's
 * attribute-for-attribute swap, the two places php lets a caller state the
 * property list's order. */
static void DomAttrLinkBefore(xmlNodePtr pElem,xmlAttrPtr pAttr,xmlAttrPtr pRef)
{
	pAttr->parent = pElem;
	pAttr->doc = pElem->doc;
	pAttr->next = pRef;
	pAttr->prev = pRef->prev;
	if( pRef->prev ){
		pRef->prev->next = pAttr;
	}else{
		pElem->properties = pAttr;
	}
	pRef->prev = pAttr;
}
/* Detach an attribute from its element (or the orphan set) without freeing it:
 * php hands the caller back the node it displaced, alive. */
static void DomAttrDetach(phl_xmldoc *pShell,xmlAttrPtr pAttr)
{
	if( pAttr->parent ){
		DomAttrGoing((xmlNodePtr)pAttr);
		xmlUnlinkNode((xmlNodePtr)pAttr);
	}else{
		DomOrphanRemove(pShell,(xmlNodePtr)pAttr);
	}
}
/* DOMElement::getAttributeNode(string $qualifiedName): DOMAttr|false -- FALSE
 * for an absent one, where the NS spelling below answers null. */
DOM_METHOD(vm_builtin_DOMElement_getAttributeNode)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pElem = pNd ? (xmlNodePtr)pNd->pNode : 0;
	const char *zName = DomAttrFoldName(pCtx,pElem,
		nArg > 0 ? ph7_value_to_string(apArg[0],0) : "");
	xmlAttrPtr pAttr = DomAttrByName(pElem,zName,DomThisModern(pCtx));
	xmlNsPtr pDecl = pAttr ? 0 : DomNsDeclByName(pElem,zName,!DomThisModern(pCtx));
	if( pDecl ){
		/* php 8.4 answers a declaration as an ATTRIBUTE, the same object its
		 * attribute map lists; the 2004 tree answers a DOMNameSpaceNode. */
		return DomThisModern(pCtx)
			? DomResultNodeOf(pCtx,pNd,(xmlNodePtr)DomNsAttr(pNd->pShell,pElem,pDecl))
			: DomResultNsNode(pCtx,pNd,pDecl,pElem);
	}
	if( pAttr == 0 && !DomThisModern(pCtx) && DomAttrDefault2004(pElem,zName) ){
		/* php reaches the ATTLIST declaration and cannot wrap that node kind. */
		return PH7_VmThrowException(pCtx,"Error","Unsupported node type: %d",
			(int)XML_ATTRIBUTE_DECL);
	}
	if( pAttr == 0 ){
		/* `DOMAttr|false` in 2004, `?Dom\Attr` in php 8.4 -- the NS spelling
		 * below already answered null in both. */
		if( DomThisModern(pCtx) ){
			ph7_result_null(pCtx);
		}else{
			ph7_result_bool(pCtx,0);
		}
		return PH7_OK;
	}
	return DomResultNodeOf(pCtx,pNd,(xmlNodePtr)pAttr);
}
/* DOMElement::getAttributeNodeNS(?string $namespace, string $localName): ?DOMAttr */
DOM_METHOD(vm_builtin_DOMElement_getAttributeNodeNS)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	const char *zLocal = nArg > 1 ? ph7_value_to_string(apArg[1],0) : "";
	const xmlChar *zUri = DomArgUriLookup(pCtx,nArg,apArg,0);
	xmlNodePtr pElem = pNd ? (xmlNodePtr)pNd->pNode : 0;
	if( pElem && DomUriIs((const char *)zUri,DOM_XMLNS_NS_URI) ){
		/* Here the LOCAL name is the prefix being declared -- and the DEFAULT
		 * declaration, whose local name would be `xmlns`, is not reachable this
		 * way at all. */
		int bModern = DomThisModern(pCtx);
		/* ...except in php 8.4's tree, where `xmlns` names the default
		 * declaration and the answer is the map's attribute. */
		xmlNsPtr pDecl;
		xmlAttrPtr pReal = bModern ? 0 : DomAttrByNs(pElem,zUri,zLocal);
		if( pReal ){
			/* The 2004 door asks the ATTRIBUTES first, as php's does: an
			 * attribute really in the xmlns namespace (setAttributeNodeNS of a
			 * createAttributeNS('<xmlns URI>', 'xmlns:q')) is the answer, and
			 * a declaration is only the fallback. */
			return DomResultNodeOf(pCtx,pNd,(xmlNodePtr)pReal);
		}
		pDecl = bModern ? DomNsDeclByLocal(pElem,zLocal)
		                : DomNsDeclOf(pElem,(const xmlChar *)zLocal,!DomThisModern(pCtx));
		if( pDecl == 0 ){
			ph7_result_null(pCtx);
			return PH7_OK;
		}
		return bModern
			? DomResultNodeOf(pCtx,pNd,(xmlNodePtr)DomNsAttr(pNd->pShell,pElem,pDecl))
			: DomResultNsNode(pCtx,pNd,pDecl,pElem);
	}
	return DomResultNodeOf(pCtx,pNd,(xmlNodePtr)DomAttrByNs(pElem,zUri,zLocal));
}
/*
 * DOMElement::setAttributeNode(DOMAttr $attr): ?DOMAttr and its NS spelling.
 *
 * php answers the attribute it DISPLACED (alive and ownerless) or null. Since
 * 8.5.10 both spellings decide "the same attribute" the same way, on the local
 * name and the namespace URI together (8.5.9's plain spelling matched the name
 * alone, so a plain `k` displaced a namespaced `p:k`).  An attribute that already belongs to
 * another element of the same document is MOVED, not copied.
 */
/*
 * A namespace DECLARATION arriving through setAttributeNode() on php 8.4's tree:
 * a stand-in the map handed out (and removeAttributeNode() took off), or an
 * attribute createAttributeNS() made in the xmlns namespace. php keeps
 * declarations as attributes, so attaching one declares its binding, and an
 * element that already declared that prefix hands the old attribute back. Here
 * a declaration is an xmlNs, so the binding is declared (or rebound in place)
 * and the arriving attribute BECOMES the stand-in for it -- the same object
 * the map answers from then on. The one it displaces keeps its own value on a
 * parked copy of the old binding. The stand-ins are the shell's: never in a
 * property chain, freed with the document. (Spliced in as a plain attribute,
 * one was written as `xmlns:xmlns="…"`, declared nothing, and was freed twice.)
 */
static int DomSetDeclAttrNode(ph7_context *pCtx,phl_domnode *pNd,xmlAttrPtr pAttr)
{
	phl_xmldoc *pShell = pNd->pShell;
	xmlNodePtr pElem = (xmlNodePtr)pNd->pNode;
	const xmlChar *zPrefix = (pAttr->ns && pAttr->ns->prefix) ? pAttr->name : 0;
	xmlChar *zHref;
	xmlNsPtr pHave,pNew;
	xmlAttrPtr pOld = 0;
	int bStandIn = DomNsAttrStandIn(pShell,(xmlNodePtr)pAttr) != 0;
	if( pAttr->parent == pElem ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	zHref = xmlNodeGetContent((xmlNodePtr)pAttr);
	pHave = DomNsDeclOf(pElem,zPrefix,0);
	if( pHave ){
		xmlNsPtr pKeep;
		pOld = DomNsAttr(pShell,pElem,pHave);
		pKeep = xmlNewNs(0,pHave->href,pHave->prefix);
		if( pOld && pKeep ){
			DomNsPark(pElem,pKeep);
			pOld->psvi = (void *)pKeep;
			pOld->parent = 0;
		}else if( pKeep ){
			xmlFreeNs(pKeep);
		}
	}
	DomNsDeclare(pElem,zPrefix,zHref ? (const char *)zHref : "");
	if( zHref ){
		xmlFree(zHref);
	}
	pNew = DomNsDeclOf(pElem,zPrefix,1);
	if( pNew ){
		if( !bStandIn ){
			/* A factory-made attribute joins the shell's stand-ins: it gets a
			 * namespace handle of its own (the stand-ins free theirs), and the
			 * orphan list no longer owns it. */
			xmlNsPtr pOwn = (xmlNsPtr)xmlMalloc(sizeof(xmlNs));
			if( pOwn == 0 ){
				return PH7_ContextMemoryError(pCtx);
			}
			SyZero(pOwn,sizeof(xmlNs));
			pOwn->type = XML_NAMESPACE_DECL;
			pOwn->href = xmlStrdup((const xmlChar *)DOM_XMLNS_NS_URI);
			pOwn->prefix = zPrefix ? xmlStrdup((const xmlChar *)DOM_XMLNS_NAME) : 0;
			if( SySetPut(&pShell->aNsAttrs,(const void *)&pAttr) != SXRET_OK ){
				xmlFreeNs(pOwn);
				return PH7_ContextMemoryError(pCtx);
			}
			DomAttrDetach(pShell,pAttr);
			DomOrphanRemove(pShell,(xmlNodePtr)pAttr);
			pAttr->ns = pOwn;
		}
		pAttr->psvi = (void *)pNew;
		pAttr->parent = pElem;
		pAttr->doc = pElem->doc;
	}
	DomNsReconcile(pElem,1,1);
	return DomResultNodeOf(pCtx,pNd,(xmlNodePtr)pOld);
}
static int DomSetAttrNode(ph7_context *pCtx,int nArg,ph7_value **apArg,int bNS)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlAttrPtr pAttr = nArg > 0 ? DomAttrArg(apArg[0]) : 0;
	xmlNodePtr pElem = pNd ? (xmlNodePtr)pNd->pNode : 0;
	xmlAttrPtr pOld;
	if( pElem == 0 || pAttr == 0 ){
		return DomThrow(pCtx,DOM_ERR_NOT_FOUND);
	}
	if( pAttr->doc != pElem->doc && pAttr->doc != 0 ){
		return DomThrow(pCtx,DOM_ERR_WRONG_DOC);
	}
	if( DomThisModern(pCtx) ){
		/* php 8.4's tree does not move an attribute another element owns: that
		 * is the Inuse Attribute refusal (the 2004 tree takes it over). */
		if( pAttr->parent != 0 && pAttr->parent != pElem ){
			return DomThrow(pCtx,DOM_ERR_INUSE_ATTR);
		}
		if( pAttr->ns && pAttr->ns->href
		 && xmlStrEqual(pAttr->ns->href,(const xmlChar *)DOM_XMLNS_NS_URI) ){
			return DomSetDeclAttrNode(pCtx,pNd,pAttr);
		}
	}
	/* A constructed, document-less attribute is ADOPTED, like every insertion
	 * door -- `$el->setAttributeNode(new DOMAttr('k','v'))` is how a built
	 * attribute reaches a real document. */
	DomAdoptIntoRecv(pCtx,apArg[0],DomObjArg(apArg[0]));
	if( !bNS && pAttr->ns && !DomThisModern(pCtx) ){
		/* The 2004 tree's plain door asks xmlHasProp(): a namespaced attribute
		 * is matched by its LOCAL name in any namespace, so a second
		 * `foo:hello` from another namespace replaces the first (and hands it
		 * back). The NS door, an attribute in no namespace, and php 8.4's tree
		 * (whose two doors are one) match the name in that namespace. A DTD
		 * default is no attribute to replace. */
		pOld = xmlHasProp(pElem,pAttr->name);
		if( pOld && pOld->type != XML_ATTRIBUTE_NODE ){
			pOld = 0;
		}
	}else{
		pOld = DomAttrByNs(pElem,pAttr->ns ? pAttr->ns->href : 0,(const char *)pAttr->name);
	}
	if( pOld == pAttr ){
		/* Already this element's, under this spelling: php does nothing at all
		 * and answers null rather than handing the node back to itself. */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	if( pOld ){
		DomAttrGoing((xmlNodePtr)pOld);
		xmlUnlinkNode((xmlNodePtr)pOld);
		DomOrphanAdd(pNd->pShell,(xmlNodePtr)pOld);
	}
	DomAttrDetach(pNd->pShell,pAttr);
	DomAttrLinkLast(pElem,pAttr);
	DomNsAttrArrive(pElem,pAttr);
	if( DomThisModern(pCtx) && pAttr->atype != XML_ATTRIBUTE_ID && pAttr->ns == 0
	 && pAttr->doc && pAttr->doc->type == XML_HTML_DOCUMENT_NODE
	 && xmlStrEqual(pAttr->name,(const xmlChar *)"id") ){
		/* php 8.4's tree flags an `id` linked into an HTML document as an ID
		 * (dom_check_register_attribute_id) -- the flag alone, which
		 * getElementById's walk reads. setAttribute()'s doors get it from
		 * libxml's own xmlSetProp in such a document. */
		pAttr->atype = XML_ATTRIBUTE_ID;
	}
	return DomResultNodeOf(pCtx,pNd,(xmlNodePtr)pOld);
}
DOM_METHOD(vm_builtin_DOMElement_setAttributeNode)
{
	return DomSetAttrNode(pCtx,nArg,apArg,0);
}
DOM_METHOD(vm_builtin_DOMElement_setAttributeNodeNS)
{
	return DomSetAttrNode(pCtx,nArg,apArg,1);
}
/* DOMElement::removeAttributeNode(DOMAttr $attr): DOMAttr -- an attribute that
 * is not THIS element's is php's Not Found, whichever element owns it. */
DOM_METHOD(vm_builtin_DOMElement_removeAttributeNode)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlAttrPtr pAttr = nArg > 0 ? DomAttrArg(apArg[0]) : 0;
	xmlNodePtr pElem = pNd ? (xmlNodePtr)pNd->pNode : 0;
	xmlNsPtr pDecl;
	if( pElem == 0 || pAttr == 0 || pAttr->parent != pElem ){
		return DomThrow(pCtx,DOM_ERR_NOT_FOUND);
	}
	pDecl = DomNsAttrStandIn(pNd->pShell,(xmlNodePtr)pAttr);
	if( pDecl ){
		/* php 8.4's map hands a DECLARATION out as an attribute, and removing
		 * that attribute removes the declaration -- what still needs the
		 * binding gets it back, as removeAttribute('xmlns:p') does. The
		 * stand-in is the shell's, never in any property chain: it only
		 * loses its owner (an xmlUnlinkNode left it parentless and still
		 * listed, so its wrapper freed it and the teardown freed it again). */
		int bModern = DomThisModern(pCtx);
		DomNsDeclRemove(pElem,pDecl);
		DomNsReconcile(pElem,bModern,0);
		pAttr->parent = 0;
		return DomResultNodeOf(pCtx,pNd,(xmlNodePtr)pAttr);
	}
	DomAttrGoing((xmlNodePtr)pAttr);
	xmlUnlinkNode((xmlNodePtr)pAttr);
	DomOrphanAdd(pNd->pShell,(xmlNodePtr)pAttr);
	return DomResultNodeOf(pCtx,pNd,(xmlNodePtr)pAttr);
}
/* The qualified name a serializer would write for an attribute. */
static int DomAttrQName(xmlAttrPtr pAttr,SyBlob *pOut)
{
	if( pAttr->ns && pAttr->ns->prefix ){
		SyBlobAppend(pOut,(const void *)pAttr->ns->prefix,SyStrlen((const char *)pAttr->ns->prefix));
		SyBlobAppend(pOut,(const void *)":",sizeof(char));
	}
	SyBlobAppend(pOut,(const void *)pAttr->name,SyStrlen((const char *)pAttr->name));
	return PH7_OK;
}
/* DOMElement::getAttributeNames(): array -- the qualified names, in document
 * order, as a LIST (php re-keys from zero). */
DOM_METHOD(vm_builtin_DOMElement_getAttributeNames)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	ph7_value *pArray = ph7_context_new_array(pCtx);
	ph7_value *pVal = ph7_context_new_scalar(pCtx);
	xmlAttrPtr pAttr;
	xmlNsPtr pNs;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pArray == 0 || pVal == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	/* php lists the element's own DECLARATIONS first, in the order it makes
	 * them, and the attributes after. php 8.4's tree lists the ones the
	 * document SPELLS, so a tree the HTML parser namespaced on its own lists
	 * nothing here; the 2004 tree lists every declaration the element carries,
	 * the one a namespaced constructor or factory made for it included. */
	int bAll = !DomThisModern(pCtx);
	xmlNodePtr pOwn = pNd ? (xmlNodePtr)pNd->pNode : 0;
	for( pNs = pOwn == 0 ? 0 : bAll ? (pOwn->type == XML_ELEMENT_NODE ? pOwn->nsDef : 0)
	                               : DomNsSpeltFirst(pOwn) ; pNs ; pNs = pNs->next ){
		SyBlob sName;
		if( !bAll && !DomNsIsSpelt(pNs) ){
			continue;
		}
		SyBlobInit(&sName,&pCtx->pVm->sAllocator);
		SyBlobAppend(&sName,(const void *)DOM_XMLNS_NAME,SyStrlen(DOM_XMLNS_NAME));
		if( pNs->prefix ){
			SyBlobAppend(&sName,(const void *)":",sizeof(char));
			SyBlobAppend(&sName,(const void *)pNs->prefix,SyStrlen((const char *)pNs->prefix));
		}
		ph7_value_string_format(pVal,"%.*s",(int)SyBlobLength(&sName),(const char *)SyBlobData(&sName));
		ph7_array_add_elem(pArray,0,pVal);
		ph7_value_reset_string_cursor(pVal);
		SyBlobRelease(&sName);
	}
	for( pAttr = DomAttrList(pNd ? (xmlNodePtr)pNd->pNode : 0) ; pAttr ; pAttr = pAttr->next ){
		SyBlob sName;
		if( pAttr->type != XML_ATTRIBUTE_NODE ){
			continue;
		}
		SyBlobInit(&sName,&pCtx->pVm->sAllocator);
		DomAttrQName(pAttr,&sName);
		ph7_value_string_format(pVal,"%.*s",(int)SyBlobLength(&sName),(const char *)SyBlobData(&sName));
		ph7_array_add_elem(pArray,0,pVal);
		ph7_value_reset_string_cursor(pVal);
		SyBlobRelease(&sName);
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/* DOMElement::hasAttributeNS(?string $namespace, string $localName): bool */
DOM_METHOD(vm_builtin_DOMElement_hasAttributeNS)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	const char *zLocal = nArg > 1 ? ph7_value_to_string(apArg[1],0) : "";
	const xmlChar *zUri = DomArgUriLookup(pCtx,nArg,apArg,0);
	xmlNodePtr pElem = pNd ? (xmlNodePtr)pNd->pNode : 0;
	if( pElem && DomUriIs((const char *)zUri,DOM_XMLNS_NS_URI) ){
		/*
		 * Two doors onto that namespace, and php answers about EITHER: a
		 * DECLARATION, which is not an attribute in libxml at all, and a real
		 * attribute in it -- which is what `createAttributeNS($XMLNS, ...)`
		 * makes, and which this only asked the first door about. (A DEFAULT
		 * declaration is the third, and only in php 8.4's tree, where the local
		 * name `xmlns` names it; the 2004 tree reads that name as a prefix and
		 * answers false.)
		 */
		ph7_result_bool(pCtx,DomAttrByNs(pElem,zUri,zLocal) != 0
			|| (DomThisModern(pCtx) ? DomNsDeclByLocal(pElem,zLocal)
			                        : DomNsDeclOf(pElem,(const xmlChar *)zLocal,!DomThisModern(pCtx))) != 0);
		return PH7_OK;
	}
	ph7_result_bool(pCtx,DomAttrByNs(pElem,zUri,zLocal) != 0);
	return PH7_OK;
}
/*
 * DOMElement::removeAttributeNS(?string $namespace, string $localName): void --
 * an absent one is silence, as php's is.
 *
 * The two trees address a DECLARATION here by opposite halves of the pair.  php
 * 8.4's element carries its declarations as attributes in the xmlns namespace,
 * so it is named `($XMLNS, <prefix>)` -- and `($XMLNS, 'xmlns')` names the
 * default one.  The 2004 element carries none, so the pair it answers to is
 * `(<the URI the prefix binds>, <prefix>)`, with the EMPTY local name naming
 * the default one; asking that tree for the xmlns namespace names nothing.
 * There the lookup also SCREENS: a local name this element declares and a URI
 * that is not what it binds stops the call dead, so the attribute the same pair
 * names is left in place too.
 */
DOM_METHOD(vm_builtin_DOMElement_removeAttributeNS)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	const char *zLocal = nArg > 1 ? ph7_value_to_string(apArg[1],0) : "";
	const xmlChar *zUri = DomArgUriLookup(pCtx,nArg,apArg,0);
	xmlNodePtr pElem = pNd ? (xmlNodePtr)pNd->pNode : 0;
	xmlAttrPtr pAttr = DomAttrByNs(pElem,zUri,zLocal);
	if( pElem == 0 ){
		return PH7_OK;
	}
	if( DomThisModern(pCtx) ){
		xmlNsPtr pDecl = DomUriIs((const char *)zUri,DOM_XMLNS_NS_URI)
			? DomNsDeclByLocal(pElem,zLocal) : 0;
		if( pDecl ){
			/* The declaration goes and whatever still needs it gets it back,
			 * exactly as removing it under its written name does. */
			DomNsDeclRemove(pElem,pDecl);
			DomNsReconcile(pElem,1,0);
			return PH7_OK;
		}
	}else{
		xmlNsPtr pDecl = zLocal[0] == 0 ? DomNsDeclOf(pElem,0,!DomThisModern(pCtx))
			: DomNsDeclOf(pElem,(const xmlChar *)zLocal,!DomThisModern(pCtx));
		if( pDecl ){
			if( !xmlStrEqual(zUri,pDecl->href) ){
				return PH7_OK;
			}
			DomNsEliminate(pElem,pDecl);
		}
	}
	if( pAttr ){
		DomAttrDispose(pCtx,pNd,pAttr);
	}
	return PH7_OK;
}
/*
 * DOMElement::toggleAttribute(string $qualifiedName, ?bool $force = null): bool
 *
 * php's 8.3 verb: with no $force it flips (removing answers false, adding a
 * value-less attribute answers true), and with one it only ADDS or only
 * REMOVES -- an add that finds the attribute already there leaves its value
 * alone.  The name is validated first, so a bad one is refused before the
 * element is touched.
 */
DOM_METHOD(vm_builtin_DOMElement_toggleAttribute)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pElem = pNd ? (xmlNodePtr)pNd->pNode : 0;
	const char *zName = DomAttrFoldName(pCtx,pElem,
		nArg > 0 ? ph7_value_to_string(apArg[0],0) : "");
	int bForceGiven = nArg > 1 && !ph7_value_is_null(apArg[1]);
	int bForce = bForceGiven && ph7_value_to_bool(apArg[1]);
	xmlAttrPtr pAttr;
	xmlNsPtr pDecl;
	if( pElem == 0 || xmlValidateName((const xmlChar *)zName,0) != 0 ){
		return DomThrowAlways(pCtx,DOM_ERR_INVALID_CHAR);
	}
	if( !DomThisModern(pCtx) && pElem->doc && pElem->doc->type == XML_HTML_DOCUMENT_NODE
	 && pElem->ns == 0 ){
		/* The one 2004 door that folds: php's toggleAttribute lowercases the
		 * name on an un-namespaced element of an HTML document (loadHTML's),
		 * where getAttribute and setAttribute take it as spelled. */
		char *zFold = DomAsciiFold(pCtx,zName,0);
		if( zFold ){
			zName = zFold;
		}
	}
	pAttr = DomAttrByName(pElem,zName,DomThisModern(pCtx));
	pDecl = pAttr ? 0 : DomNsDeclByName(pElem,zName,!DomThisModern(pCtx));
	if( pAttr == 0 && pDecl == 0 && !DomThisModern(pCtx) && DomAttrDefault2004(pElem,zName) ){
		/* A DTD default is PRESENT to php's toggle and cannot be removed: the
		 * remove step fails, so either way the answer is true and nothing
		 * changes. */
		ph7_result_bool(pCtx,1);
		return PH7_OK;
	}
	if( bForceGiven ? bForce : (pAttr == 0 && pDecl == 0) ){
		if( pAttr == 0 && pDecl == 0 ){
			sxu32 nXmlns = (sxu32)SyStrlen(DOM_XMLNS_NAME);
			int bXmlnsName = SyStrlen(zName) >= nXmlns
				&& SyStrncmp(zName,DOM_XMLNS_NAME,nXmlns) == 0
				&& (zName[nXmlns] == 0 || zName[nXmlns] == ':');
			if( bXmlnsName && !DomThisModern(pCtx) ){
				/* On the 2004 tree an xmlns name toggled ON becomes a
				 * DECLARATION bound to the empty URI, not an attribute -- and
				 * it is written like one, so it comes out where a written
				 * declaration comes out.  php 8.4's tree does NOT read the
				 * name: `toggleAttribute('xmlns')` there writes an ordinary
				 * attribute in NO namespace, the same one `setAttribute` on
				 * that tree writes, so the two doors agree with each other and
				 * the element declares nothing. */
				DomNsDeclare(pElem,zName[nXmlns] == ':' ? (const xmlChar *)(zName+nXmlns+1) : 0,"");
			}else{
				xmlSetProp(pElem,(const xmlChar *)zName,(const xmlChar *)"");
			}
		}
		ph7_result_bool(pCtx,1);
		return PH7_OK;
	}
	if( pAttr ){
		DomAttrDispose(pCtx,pNd,pAttr);
	}else if( pDecl ){
		DomNsDeclRemove(pElem,pDecl);
		DomNsReconcile(pElem,DomThisModern(pCtx),0);
	}
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * The ID three.  php's `setIdAttribute*` is what makes an attribute the one
 * `getElementById()` answers by, in a document with no DTD to say so, and
 * `DOMAttr::isId()` is how a caller reads the flag back.  All three refuse a
 * name the element does not carry with Not Found -- including an attribute that
 * belongs to a DIFFERENT element, which is why the node spelling checks the
 * owner rather than trusting the argument.
 */
static int DomMarkId(xmlAttrPtr pAttr,int bIsId)
{
	if( bIsId ){
		if( pAttr->atype != XML_ATTRIBUTE_ID ){
			xmlChar *zVal = xmlNodeListGetString(pAttr->doc,pAttr->children,1);
			if( zVal ){
				xmlAddID(0,pAttr->doc,zVal,pAttr);
				xmlFree(zVal);
			}
		}
		pAttr->atype = XML_ATTRIBUTE_ID;
	}else{
		if( pAttr->atype == XML_ATTRIBUTE_ID ){
			xmlRemoveID(pAttr->doc,pAttr);
		}
		pAttr->atype = (xmlAttributeType)0;
	}
	return PH7_OK;
}
DOM_METHOD(vm_builtin_DOMElement_setIdAttribute)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	const char *zName = nArg > 1 ? ph7_value_to_string(apArg[0],0) : "";
	/* php's ID lookup is the STRICT one -- the whole name in NO namespace, with
	 * no prefix resolution, so `setIdAttribute('p:k')` is Not Found even on an
	 * element that carries `p:k`. */
	xmlAttrPtr pAttr = pNd ? DomAttrNoNs((xmlNodePtr)pNd->pNode,zName) : 0;
	if( pAttr == 0 ){
		return DomThrowVoid(pCtx,DOM_ERR_NOT_FOUND);
	}
	return DomMarkId(pAttr,nArg > 1 && ph7_value_to_bool(apArg[1]));
}
/* php's second parameter is spelled $qualifiedName and matched as a LOCAL one:
 * the namespace decides the rest. */
DOM_METHOD(vm_builtin_DOMElement_setIdAttributeNS)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	const char *zLocal = nArg > 2 ? ph7_value_to_string(apArg[1],0) : "";
	const xmlChar *zUri = DomArgUri(nArg,apArg,0);
	xmlAttrPtr pAttr;
	/* Unlike getAttributeNS(), where a null namespace asks for the attribute in
	 * NO namespace, php matches this one as a URI only: a null is the empty
	 * URI, which nothing carries, so `setIdAttributeNS(null,'a',true)` is Not
	 * Found even on an element that has `a`. php 8.4's row is the only one that
	 * can ask -- the 2004 row still declares a plain `string`. */
	if( zUri == 0 ){
		zUri = (const xmlChar *)"";
	}
	pAttr = pNd ? DomAttrByNs((xmlNodePtr)pNd->pNode,zUri,zLocal) : 0;
	if( pAttr == 0 ){
		return DomThrowVoid(pCtx,DOM_ERR_NOT_FOUND);
	}
	return DomMarkId(pAttr,nArg > 2 && ph7_value_to_bool(apArg[2]));
}
DOM_METHOD(vm_builtin_DOMElement_setIdAttributeNode)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlAttrPtr pAttr = nArg > 1 ? DomAttrArg(apArg[0]) : 0;
	if( pNd == 0 || pAttr == 0 || pAttr->parent != (xmlNodePtr)pNd->pNode ){
		return DomThrowVoid(pCtx,DOM_ERR_NOT_FOUND);
	}
	return DomMarkId(pAttr,nArg > 1 && ph7_value_to_bool(apArg[1]));
}
/* DOMAttr::isId(): bool */
DOM_METHOD(vm_builtin_DOMAttr_isId)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	ph7_result_bool(pCtx,pNode != 0 && pNode->type == XML_ATTRIBUTE_NODE
		&& ((xmlAttrPtr)pNode)->atype == XML_ATTRIBUTE_ID);
	return PH7_OK;
}
/*
 * The namespace a RENAMED element carries.  Neither create rule fits: the
 * create side keys on the URI and takes any binding already in scope for it,
 * which would answer `xml:` for a rename into the XML namespace and `p:` for a
 * rename that asked for `q:`.  php honours the prefix asked for exactly, so
 * this one keys on the PREFIX -- a declaration in scope that already spells
 * this URI that way is reused, and anything else is declared on the element
 * itself, shadowing an outer binding of the same prefix when there is one.
 */
static xmlNsPtr DomNsForRename(xmlNodePtr pNode,const char *zUri,const xmlChar *zPrefix)
{
	xmlNsPtr pNs = xmlSearchNs(pNode->doc,pNode,zPrefix);
	if( pNs && pNs->href && xmlStrEqual(pNs->href,(const xmlChar *)zUri) ){
		return pNs;
	}
	pNs = xmlNewNs(pNode,(const xmlChar *)zUri,zPrefix);
	if( pNs == 0 ){
		/* The element ALREADY declares this prefix, for another URI -- the one
		 * case xmlNewNs refuses.  That declaration is not the rename's to
		 * change: a spelt one is an xmlns attribute php leaves as it is, and a
		 * minted one may be what a descendant resolves through.  The element
		 * takes a free-standing binding of the prefix it asked for, parked on
		 * the document, and the serializer spells it the way php's does (the
		 * old minted one goes once nothing points at it, in the caller). */
		pNs = xmlNewNs(0,(const xmlChar *)zUri,zPrefix);
		if( pNs ){
			DomNsMarkMinted(pNs);
			DomNsPark(pNode,pNs);
		}
		return pNs;
	}
	DomNsMarkMinted(pNs);
	return pNs;
}
/*
 * ===== The namespaces in scope on an element =====
 *
 * php 8.4's two namespace walks -- and the only producers of
 * `Dom\NamespaceInfo`, whose constructor is private and whose every field is
 * readonly, so an instance a program holds came from one of these two. php's
 * XPath evaluator points at them by name in place of the namespace axis the
 * namespaced tree dropped.
 *
 * The set is XPath's "namespace nodes of an element": every declaration on the
 * element and on its ancestors, the NEAREST binding of a prefix winning.
 * `xmlGetNsList()` computes that same set and is still not usable here, because
 * php's ORDER is neither libxml's nor a sorted one.
 *
 * php walks the element upward and, at each element, its declarations
 * BACKWARDS, keeping the first record it meets per prefix, then emits the table
 * in reverse. Read forwards that is: ancestors outermost-first, declarations in
 * document order, and a re-declaration MOVES its prefix to the end of the list
 * instead of overwriting it in place. So a child that re-binds a prefix its
 * parent already bound reports that prefix last -- even when it re-binds it to
 * the very same URI, which is a case no sorted comparison against php can see.
 *
 * Two entries never appear. `xmlns=""` un-declares the default namespace, and
 * php drops it by name ("the value of the xmlns attribute for the nearest such
 * element is non-empty"), so an element under one reports no default binding
 * rather than a binding to "". And the implicit `xml` prefix is a declaration
 * on nothing, so `xml:lang` adds no row to any list.
 *
 * `element` is the RECEIVER, never the ancestor a declaration was written on.
 * That is what separates the two walks: `getDescendantNamespaces()` is this
 * list for the element followed by this list for every descendant element in
 * document order, and the inherited rows it repeats differ only in the element
 * they name.
 */
static int DomNsPrefixIs(const xmlChar *zA,const xmlChar *zB)
{
	if( zA == 0 || *zA == '\0' ){
		return zB == 0 || *zB == '\0';
	}
	if( zB == 0 || *zB == '\0' ){
		return 0;
	}
	return xmlStrEqual(zA,zB) != 0;
}
/* Append pElem's in-scope namespace records to pOut, in php's order. */
static void DomNsInScope(ph7_context *pCtx,ph7_value *pOut,phl_domnode *pNd,
	xmlNodePtr pElem)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class *pClass;
	SySet sChain,sDecl;
	xmlNodePtr *apChain;
	xmlNsPtr *apDecl;
	xmlNodePtr pCur;
	sxu32 n,i,j;
	if( pElem == 0 || pElem->type != XML_ELEMENT_NODE ){
		return;
	}
	pClass = PH7_VmExtractClass(pVm,"Dom\\NamespaceInfo",
		sizeof("Dom\\NamespaceInfo")-1,FALSE,0);
	if( pClass == 0 ){
		return;
	}
	SySetInit(&sChain,&pVm->sAllocator,sizeof(xmlNodePtr));
	SySetInit(&sDecl,&pVm->sAllocator,sizeof(xmlNsPtr));
	for( pCur = pElem ; pCur ; pCur = pCur->parent ){
		if( pCur->type == XML_ELEMENT_NODE ){
			SySetPut(&sChain,(const void *)&pCur);
		}
	}
	/* Outermost element first: the chain was collected bottom-up. */
	apChain = (xmlNodePtr *)SySetBasePtr(&sChain);
	for( n = SySetUsed(&sChain) ; n > 0 ; --n ){
		xmlNsPtr pNs;
		for( pNs = apChain[n-1]->nsDef ; pNs ; pNs = pNs->next ){
			/* php reads the xmlns ATTRIBUTES, and only those: a binding
			 * minted to name an element (createElementNS, createDocument,
			 * the HTML parser's) is no declaration there. */
			if( DomNsIsSpelt(pNs) ){
				SySetPut(&sDecl,(const void *)&pNs);
			}
		}
	}
	apDecl = (xmlNsPtr *)SySetBasePtr(&sDecl);
	for( i = 0 ; i < SySetUsed(&sDecl) ; ++i ){
		xmlNsPtr pNs = apDecl[i];
		ph7_class_instance *pInfo,*pOwner;
		ph7_value sElem;
		int bShadowed = 0;
		/* A later row for the same prefix is the nearer binding, and it is
		 * that row's POSITION the list reports the prefix at. */
		for( j = i + 1 ; j < SySetUsed(&sDecl) ; ++j ){
			if( DomNsPrefixIs(pNs->prefix,apDecl[j]->prefix) ){
				bShadowed = 1;
				break;
			}
		}
		if( bShadowed ){
			continue;
		}
		if( (pNs->prefix == 0 || *pNs->prefix == '\0')
		 && (pNs->href == 0 || *pNs->href == '\0') ){
			continue;                    /* `xmlns=""`: no default is in scope */
		}
		pInfo = PH7_NewClassInstance(pVm,pClass);
		if( pInfo == 0 ){
			break;
		}
		/* A prefix-less default binding reports `prefix` NULL, not "" -- and
		 * php writes the same null for a prefix bound to an empty URI, which
		 * only a hand-built tree can produce. The null goes in through the
		 * object setter with no object: every slot is declared without a
		 * default, so an unwritten one would read as uninitialized. */
		if( pNs->prefix && *pNs->prefix ){
			PH7_NativeSetAttrStr(pVm,pInfo,"prefix",(const char *)pNs->prefix,
				(int)SyStrlen((const char *)pNs->prefix));
		}else{
			PH7_NativeSetAttrObj(pVm,pInfo,"prefix",0);
		}
		if( pNs->href && *pNs->href ){
			PH7_NativeSetAttrStr(pVm,pInfo,"namespaceURI",(const char *)pNs->href,
				(int)SyStrlen((const char *)pNs->href));
		}else{
			PH7_NativeSetAttrObj(pVm,pInfo,"namespaceURI",0);
		}
		pOwner = DomWrap(pVm,DomThisDoc(pCtx),pNd->pShell,pElem);
		if( pOwner ){
			PH7_NativeSetAttrObj(pVm,pInfo,"element",pOwner);
			PH7_ClassInstanceUnref(pOwner);
		}
		PH7_MemObjInit(pVm,&sElem);
		sElem.x.pOther = pInfo;
		sElem.iFlags = MEMOBJ_OBJ;
		ph7_array_add_elem(pOut,0,&sElem);   /* takes its own reference */
		PH7_ClassInstanceUnref(pInfo);       /* ...and ours goes back */
	}
	SySetRelease(&sChain);
	SySetRelease(&sDecl);
}
/* Dom\Element::getInScopeNamespaces(): array */
DOM_METHOD(vm_builtin_Dom_getInScopeNamespaces)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	ph7_value *pArray = ph7_context_new_array(pCtx);
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pArray == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	if( pNd ){
		DomNsInScope(pCtx,pArray,pNd,(xmlNodePtr)pNd->pNode);
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/* Dom\Element::getDescendantNamespaces(): array */
DOM_METHOD(vm_builtin_Dom_getDescendantNamespaces)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	ph7_value *pArray = ph7_context_new_array(pCtx);
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pArray == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	if( pNd ){
		xmlNodePtr pRoot = (xmlNodePtr)pNd->pNode;
		xmlNodePtr pCur;
		DomNsInScope(pCtx,pArray,pNd,pRoot);
		for( pCur = pRoot->children ; pCur ; pCur = DomWalkNext(pCur,pRoot) ){
			if( pCur->type == XML_ELEMENT_NODE ){
				DomNsInScope(pCtx,pArray,pNd,pCur);
			}
		}
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * Dom\Element::rename(?string $namespaceURI, string $qualifiedName): void
 * Dom\Attr::rename(?string $namespaceURI, string $qualifiedName): void
 *
 * php 8.4's one way to change a node's name AND its namespace at once -- the
 * 2004 tree has no door for it at all, which is why a program that wants one
 * there rebuilds the node and moves every child by hand.
 *
 * The name is judged exactly as the namespaced attribute FACTORY judges one
 * (DOM_QN_MATTR), on both receivers: a QName always, so `:z`, `z:` and `a:b:c`
 * are the Invalid Character Error even on an element, where the namespaced
 * element factory would have written `:z` literally; and every rule ABOUT a
 * namespace -- a prefix with none, the `xml` prefix off its own URI, the xmlns
 * pairing -- is still the Namespace Error.
 *
 * What the two receivers do NOT share is where the binding goes. An element
 * DECLARES it (DomNsForRename), so a child renamed into a namespace re-points
 * what its own descendants resolve. An attribute declares nothing: like the
 * namespaced factory it carries a free-standing binding parked on the document
 * (DomNsForCreateModernAttr), and the prefix a serializer writes is that
 * serializer's decision -- `saveXml` takes an in-scope prefix for the URI or
 * invents `ns1`, which is why renaming an attribute into a URI the document
 * already binds comes out under the document's prefix and not the one asked
 * for, while `prefix` still reads back the one asked for.
 *
 * An attribute is the only receiver that can COLLIDE, and php's refusal there
 * is prose rather than one of the level-2 names: code 13 under a sentence. It
 * is asked of the owner element, so a detached attribute never collides, and
 * renaming an attribute to the name it already has is not a collision with
 * itself.
 */
DOM_METHOD(vm_builtin_Dom_rename)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	const char *zUri = DomArgStrOrNull(nArg,apArg,0);
	const char *zQname = nArg > 1 ? ph7_value_to_string(apArg[1],0) : "";
	xmlNsPtr pNs = 0;
	dom_qname sQ;
	int rc;
	if( pNode == 0 ){
		return DomThrowAlways(pCtx,DOM_ERR_NAMESPACE);
	}
	if( zUri != 0 && zUri[0] == 0 ){
		zUri = 0;   /* the empty namespace is no namespace, as everywhere here */
	}
	rc = DomQNameParse(zQname,zUri,DOM_QN_MATTR,&sQ);
	if( rc ){
		return DomThrowAlways(pCtx,rc);
	}
	if( pNode->type == XML_ATTRIBUTE_NODE ){
		if( pNode->parent ){
			xmlAttrPtr pHave = zUri
				? DomAttrByNs(pNode->parent,(const xmlChar *)zUri,(const char *)sQ.zLocal)
				: DomAttrNoNs(pNode->parent,(const char *)sQ.zLocal);
			if( pHave != 0 && pHave != (xmlAttrPtr)pNode ){
				DomQNameRelease(&sQ);
				return DomThrowSentence(pCtx,13,
					"An attribute with the given name in the given namespace already exists");
			}
		}
		if( zUri != 0 ){
			pNs = DomNsForCreateModernAttr(pNode,zUri,sQ.zPrefix);
			if( pNs == 0 ){
				DomQNameRelease(&sQ);
				return PH7_ContextMemoryError(pCtx);
			}
		}
	}else{
		/* php's two refusals for an ELEMENT: the HTML namespace is tied to the
		 * HTMLElement class, so nothing moves into or out of it; and a
		 * template hosts a document fragment, so it keeps its name. Both
		 * leave the element as it was. */
		int bNowHtml = DomNodeIsHtmlNs(pNode);
		int bWillHtml = zUri != 0 && DomNameIs(zUri,DOM_XHTML_NS);
		if( bNowHtml != bWillHtml ){
			DomQNameRelease(&sQ);
			return DomThrowSentence(pCtx,13,bNowHtml
				? "It is not possible to move an element out of the HTML namespace because the HTML namespace is tied to the HTMLElement class"
				: "It is not possible to move an element into the HTML namespace because the HTML namespace is tied to the HTMLElement class");
		}
		if( bNowHtml && xmlStrEqual(pNode->name,(const xmlChar *)"template")
		 && !xmlStrEqual((const xmlChar *)sQ.zLocal,(const xmlChar *)"template") ){
			DomQNameRelease(&sQ);
			return DomThrowSentence(pCtx,13,
				"It is not possible to rename the template element because it hosts a document fragment");
		}
		if( zUri != 0 ){
			pNs = DomNsForRename(pNode,zUri,sQ.zPrefix);
			if( pNs == 0 ){
				DomQNameRelease(&sQ);
				return PH7_ContextMemoryError(pCtx);
			}
		}
	}
	{
		xmlNsPtr pWas = pNode->ns;
		xmlNodeSetName(pNode,sQ.zLocal);
		xmlSetNs(pNode,pNs);
		if( pNode->type == XML_ELEMENT_NODE && pWas && pWas != pNs && !DomNsIsSpelt(pWas) ){
			/* The binding an earlier name minted on the element is no
			 * declaration of php's: once nothing in the subtree points at it,
			 * it must not go on answering for the prefix (and a serializer
			 * would take it for one in scope). */
			xmlNsPtr *ppNs;
			for( ppNs = &pNode->nsDef ; *ppNs ; ppNs = &(*ppNs)->next ){
				if( *ppNs == pWas ){
					if( !DomNsCopyUsed(pNode,pWas) ){
						*ppNs = pWas->next;
						DomNsPark(pNode,pWas);
					}
					break;
				}
			}
		}
	}
	DomQNameRelease(&sQ);
	return PH7_OK;
}
/*
 * DOMDocument::getElementById(string $elementId): ?DOMElement
 *
 * The other half of the ID three: what `setIdAttribute()` is FOR. libxml keeps
 * the table (a DTD `ATTLIST ... ID` fills it at parse time, `xmlAddID` fills it
 * when a program marks one), and php answers the attribute's element -- but
 * only while that element is still IN the document, so an element removed from
 * the tree stops being findable even though its attribute still carries the
 * flag. A DTD-declared DEFAULT has no attribute node behind it and libxml says
 * so with its own sentinel.
 */
/* Does this attribute's CURRENT value read zId? (php's dom_compare_value) */
static int DomAttrValueIs(xmlAttrPtr pAttr,const xmlChar *zId)
{
	xmlChar *zVal = xmlNodeListGetString(pAttr->doc,pAttr->children,1);
	int bSame = xmlStrEqual(zVal ? zVal : (const xmlChar *)"",zId);
	if( zVal ){
		xmlFree(zVal);
	}
	return bSame;
}
DOM_METHOD(vm_builtin_DOMDocument_getElementById)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	const char *zId = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	xmlAttrPtr pAttr = pNd ? xmlGetID((xmlDocPtr)pNd->pNode,(const xmlChar *)zId) : 0;
	xmlNodePtr pBase,pCur;
	if( pNd == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	if( pAttr && pAttr != (xmlAttrPtr)-1 && pAttr->type == XML_ATTRIBUTE_NODE
	 && pAttr->atype == XML_ATTRIBUTE_ID && pAttr->parent && DomIsConnected(pAttr->parent)
	 && DomAttrValueIs(pAttr,(const xmlChar *)zId) ){
		return DomResultNodeOf(pCtx,pNd,pAttr->parent);
	}
	/* libxml's table is only as fresh as the last parse: it keeps an ID under
	 * the value it was registered with after the value changes, and a removed
	 * element in it. php stops trusting it once the document is modified and
	 * WALKS the tree in order for an element carrying an ID-typed attribute of
	 * that value; a stale or missing table answer takes the same walk here. */
	pBase = (xmlNodePtr)pNd->pNode;
	for( pCur = pBase->children ; pCur ; ){
		if( pCur->type == XML_ELEMENT_NODE ){
			xmlAttrPtr pProp;
			for( pProp = pCur->properties ; pProp ; pProp = pProp->next ){
				if( pProp->atype == XML_ATTRIBUTE_ID && DomAttrValueIs(pProp,(const xmlChar *)zId) ){
					return DomResultNodeOf(pCtx,pNd,pCur);
				}
			}
			if( pCur->children ){
				pCur = pCur->children;
				continue;
			}
		}
		while( pCur && pCur->next == 0 ){
			pCur = pCur->parent;
			if( pCur == pBase ){
				pCur = 0;
			}
		}
		if( pCur ){
			pCur = pCur->next;
		}
	}
	ph7_result_null(pCtx);
	return PH7_OK;
}
/* DOMDocument::createAttribute(string $localName): DOMAttr -- ownerless: php
 * gives it this document but NO element until it is set on one. */
DOM_METHOD(vm_builtin_DOMDocument_createAttribute)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	const char *zName = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	xmlAttrPtr pAttr;
	if( pNd == 0 || xmlValidateName((const xmlChar *)zName,0) != 0 ){
		return DomThrow(pCtx,DOM_ERR_INVALID_CHAR);
	}
	if( DomDocFlag(PH7_ContextThis(pCtx),DOM_F_HTML) ){
		/* an HTML document's factory folds the name to ASCII lowercase, as
		 * setAttribute() on its elements does (`TITLE` is `title`) */
		xmlChar *zLow = xmlStrdup((const xmlChar *)zName);
		xmlChar *z;
		if( zLow == 0 ){
			return PH7_ContextMemoryError(pCtx);
		}
		for( z = zLow ; *z ; z++ ){
			if( *z >= 'A' && *z <= 'Z' ){
				*z = (xmlChar)(*z + ('a' - 'A'));
			}
		}
		pAttr = xmlNewDocProp((xmlDocPtr)pNd->pNode,zLow,0);
		xmlFree(zLow);
	}else{
		pAttr = xmlNewDocProp((xmlDocPtr)pNd->pNode,(const xmlChar *)zName,0);
	}
	if( pAttr == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	DomOrphanAdd(pNd->pShell,(xmlNodePtr)pAttr);
	return DomResultNodeOf(pCtx,pNd,(xmlNodePtr)pAttr);
}
/*
 * DOMDocument::createAttributeNS(?string $namespace, string $qualifiedName): DOMAttr
 * Dom\Document::createAttributeNS(?string $namespace, string $qualifiedName): Dom\Attr
 *
 * Two factories, not one retyped: php's namespaced tree keeps its bindings off
 * the tree entirely, and that changes every answer this door gives.
 *
 * On the 2004 door the namespace is declared on the document's ROOT ELEMENT,
 * not on the attribute -- which is why a document that has no root element yet
 * cannot answer at all, and says so with php's warning and a false, and why the
 * prefix asked for is replaced by any the root already binds to that URI.
 *
 * The namespaced one declares nothing (DomNsForCreateModernAttr): the binding
 * rides on the attribute as a free-standing declaration parked on the document,
 * so a rootless document answers, the prefix asked for is the prefix reported,
 * and no reuse happens at all -- not on create and not on insert. What a
 * serializer then writes is its own decision, and the two disagree: `saveXml`
 * takes an in-scope prefix for that URI or invents `ns1`, while `C14N` puts the
 * default declaration on it. Its grammar failures are the Invalid Character
 * Error rather than the Namespace Error (DOM_QN_MATTR), and an EMPTY-STRING
 * namespace is simply no namespace, both exactly as the element factory splits
 * them.
 */
DOM_METHOD(vm_builtin_DOMDocument_createAttributeNS)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	const char *zUri = DomArgStrOrNull(nArg,apArg,0);
	const char *zQname = nArg > 1 ? ph7_value_to_string(apArg[1],0) : "";
	int bModern = DomThisModern(pCtx);
	xmlNodePtr pRoot;
	xmlAttrPtr pAttr;
	dom_qname sQ;
	int rc;
	if( pNd == 0 ){
		return DomThrow(pCtx,DOM_ERR_NAMESPACE);
	}
	if( bModern && zUri != 0 && zUri[0] == 0 ){
		zUri = 0;
	}
	rc = DomQNameParse(zQname,zUri,bModern ? DOM_QN_MATTR : DOM_QN_ATTR,&sQ);
	if( rc ){
		return DomThrow(pCtx,rc);
	}
	if( bModern ){
		pAttr = xmlNewDocProp((xmlDocPtr)pNd->pNode,sQ.zLocal,0);
		if( pAttr == 0 ){
			DomQNameRelease(&sQ);
			return PH7_ContextMemoryError(pCtx);
		}
		if( zUri != 0 ){
			xmlNsPtr pNs = DomNsForCreateModernAttr((xmlNodePtr)pAttr,zUri,sQ.zPrefix);
			if( pNs == 0 ){
				DomQNameRelease(&sQ);
				xmlFreeProp(pAttr);   /* never handed out, never an orphan */
				return PH7_ContextMemoryError(pCtx);
			}
			xmlSetNs((xmlNodePtr)pAttr,pNs);
		}
		DomQNameRelease(&sQ);
		DomOrphanAdd(pNd->pShell,(xmlNodePtr)pAttr);
		return DomResultNodeOf(pCtx,pNd,(xmlNodePtr)pAttr);
	}
	pRoot = xmlDocGetRootElement((xmlDocPtr)pNd->pNode);
	if( pRoot == 0 ){
		DomQNameRelease(&sQ);
		/* The context prints php's `DOMDocument::createAttributeNS(): ` itself. */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Document Missing Root Element");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pAttr = xmlNewDocProp((xmlDocPtr)pNd->pNode,sQ.zLocal,0);
	if( pAttr == 0 ){
		DomQNameRelease(&sQ);
		return PH7_ContextMemoryError(pCtx);
	}
	if( zUri && zUri[0] && sQ.zPrefix ){
		xmlSetNs((xmlNodePtr)pAttr,DomNsResolve(pRoot,zUri,sQ.zPrefix,1,0));
	}else if( zUri && zUri[0]
	 && xmlStrEqual(sQ.zLocal,(const xmlChar *)DOM_XMLNS_NAME) ){
		/*
		 * The unprefixed `xmlns` -- the only name the grammar lets through with
		 * the xmlns namespace, and the name a DEFAULT declaration is written
		 * with. It IS in that namespace and php answers so, but nothing is
		 * DECLARED for it: the binding is the attribute's alone, so it is parked
		 * on the document, which is what frees it. Without this the attribute
		 * answered namespaceURI null, `hasAttributeNS($XMLNS, 'xmlns')` was
		 * false for it once written, and `getAttribute('xmlns')` -- a by-NAME
		 * lookup, which skips a namespaced attribute -- answered its value where
		 * php answers "".
		 */
		xmlNsPtr pNs = DomNsReuse(pRoot,zUri);
		if( pNs == 0 ){
			pNs = xmlNewNs(0,(const xmlChar *)zUri,0);
			if( pNs ){
				DomNsPark((xmlNodePtr)pAttr,pNs);
			}
		}
		if( pNs ){
			xmlSetNs((xmlNodePtr)pAttr,pNs);
		}
	}else if( zUri && zUri[0] ){
		xmlSetNs((xmlNodePtr)pAttr,DomNsResolve(pRoot,zUri,0,1,0));
	}
	DomQNameRelease(&sQ);
	DomOrphanAdd(pNd->pShell,(xmlNodePtr)pAttr);
	return DomResultNodeOf(pCtx,pNd,(xmlNodePtr)pAttr);
}

/* ===== the ordered-set parser =====
 *
 * Two surfaces read a whitespace-separated set of tokens out of one string:
 * `Dom\TokenList`, which is the `class` attribute seen as a set, and
 * `getElementsByClassName`, whose ARGUMENT is one. They agree on the split
 * rule because it is one rule, so it is written once here rather than beside
 * either of them.
 */
/* php's "ASCII whitespace", which is not C's isspace(): no vertical tab. */
static int DomTokIsWs(int c)
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r';
}
/* One step of the ordered-set parser: settle on the token at or after *pOff.
 * Answers 0 once the value holds no more. */
static int DomTokNext(const char *zVal,int nVal,int *pOff,const char **pzTok,int *pnTok)
{
	int i = *pOff;
	while( i < nVal && DomTokIsWs(zVal[i]) ){
		++i;
	}
	if( i >= nVal ){
		*pOff = i;
		return 0;
	}
	*pzTok = &zVal[i];
	while( i < nVal && !DomTokIsWs(zVal[i]) ){
		++i;
	}
	*pnTok = (int)(&zVal[i] - *pzTok);
	*pOff = i;
	return 1;
}
/*
 * Membership. The set is walked rather than indexed, which is what lets the
 * same test run against a serialized unique set and against an element's raw
 * attribute bytes -- neither has to be normalized first.
 */
static int DomTokHas(const char *zSet,int nSet,const char *zTok,int nTok)
{
	const char *zCur;
	int nCur,iOff = 0;
	while( DomTokNext(zSet,nSet,&iOff,&zCur,&nCur) ){
		if( nCur == nTok && SyMemcmp(zCur,zTok,(sxu32)nTok) == 0 ){
			return 1;
		}
	}
	return 0;
}

/* ===== getElementsByTagName (live) ===== */

/* Length-carrying: the name comes from a declared string SLOT, whose bytes are
 * NOT NUL-terminated (PH7_NativeAttrStr borrows the blob as-is). */
static int DomLenEq(const xmlChar *zHave,const char *zWant,int nWant)
{
	return zHave != 0 && (int)SyStrlen((const char *)zHave) == nWant
		&& SyMemcmp((const void *)zHave,(const void *)zWant,(sxu32)nWant) == 0;
}
/*
 * One element against a (namespace, local name) pair. nUri < 0 is the name-only
 * query, `getElementsByTagName` -- the sentinel is the LENGTH and not the
 * pointer because an empty declared string slot reads back as a NULL one, which
 * is exactly the namespace-aware "in NO namespace" case. Under the
 * namespace-aware query php's three cases are NOT symmetric, and that asymmetry
 * is the whole content of the rule:
 *
 *   `*`          every element, in a namespace or in none
 *   null or ""   only the elements in NO namespace (php maps its null argument
 *                and the empty string to the same question)
 *   a URI        only the elements in it
 *
 * The local name is `*` for every name, and an exact match otherwise -- against
 * libxml's `name`, which is the LOCAL name, so a prefix never enters into it.
 */
/*
 * ...on the 2004 tree. php 8.4's `getElementsByTagName` asks the QUALIFIED name
 * instead -- `a` finds only the unprefixed `a` there and `p:a` finds the
 * prefixed one, where the 2004 query answers all three for `a` and nothing at
 * all for `p:a`. Only the name-only query differs: `getElementsByTagNameNS`
 * takes a LOCAL name on both trees, and `*` is the wildcard on both (a `p:*`
 * is a name like any other and matches nothing).
 */
static int DomGebtnNameEq(xmlNodePtr pNode,const char *zName,int nName,int bQName)
{
	const xmlChar *zPrefix = (bQName && pNode->ns) ? pNode->ns->prefix : 0;
	int nPrefix;
	if( zPrefix == 0 ){
		return DomLenEq(pNode->name,zName,nName);
	}
	nPrefix = (int)SyStrlen((const char *)zPrefix);
	return nName > nPrefix + 1 && zName[nPrefix] == ':'
		&& SyMemcmp((const void *)zPrefix,(const void *)zName,(sxu32)nPrefix) == 0
		&& DomLenEq(pNode->name,zName+nPrefix+1,nName-nPrefix-1);
}
static int DomGebtnMatch(xmlNodePtr pNode,const char *zUri,int nUri,
	const char *zName,int nName,int bQName)
{
	if( pNode->type != XML_ELEMENT_NODE ){
		return 0;
	}
	if( !(nName == 1 && zName[0] == '*') && !DomGebtnNameEq(pNode,zName,nName,bQName) ){
		return 0;
	}
	if( nUri < 0 || (nUri == 1 && zUri[0] == '*') ){
		return 1;
	}
	if( nUri == 0 ){
		return pNode->ns == 0;
	}
	return pNode->ns != 0 && DomLenEq(pNode->ns->href,zUri,nUri);
}
/* The list is LIVE: nothing is snapshotted, both queries re-walk the subtree
 * every time DOMNodeList asks. Passing iWant < 0 counts instead of indexing. */
static xmlNodePtr DomGebtnWalk(xmlNodePtr pRoot,const char *zUri,int nUri,
	const char *zName,int nName,int bQName,int iWant,int *pnCount)
{
	xmlNodePtr pCur = pRoot ? pRoot->children : 0;
	int iCount = 0;
	while( pCur ){
		if( DomGebtnMatch(pCur,zUri,nUri,zName,nName,bQName) ){
			if( iWant >= 0 && iCount == iWant ){
				return pCur;
			}
			iCount++;
		}
		pCur = DomWalkNext(pCur,pRoot);
	}
	if( pnCount ){
		*pnCount = iCount;
	}
	return 0;
}

/* ===== getElementsByClassName (live) ===== */

/*
 * php 8.4's third live lookup, and the only one whose argument is a SET rather
 * than a name: the query is split on ASCII whitespace and an element answers
 * when its own `class` holds EVERY token -- in any order, and however many
 * times each appears on either side. `"a b"`, `"b a"` and `"a  a  b"` are one
 * question, and a query holding no token at all (`""`, or nothing but
 * whitespace) matches NOTHING rather than everything.
 *
 * The attribute is the no-namespace `class`, which is where the rule stops
 * being about names: an `x:class` bound elsewhere is not this query's
 * attribute, while a namespaced ELEMENT carrying a plain `class` is found like
 * any other. Matching is byte-exact -- `A` does not find `class="a"` -- because
 * the case-insensitive half of the standard's rule belongs to a quirks-mode
 * HTML document, and neither document this tree can build is one.
 *
 * The value is read through libxml's resolving getter, so a `class="&e;"`
 * standing for two tokens is two tokens.
 */
static int DomGebcnMatch(xmlNodePtr pNode,const char *zQuery,int nQuery)
{
	xmlChar *zVal;
	const char *zTok,*zSet;
	int nTok,iOff = 0,nSeen = 0,bAll = 1,nSet;
	if( pNode->type != XML_ELEMENT_NODE ){
		return 0;
	}
	zVal = xmlGetNoNsProp(pNode,(const xmlChar *)"class");
	zSet = zVal ? (const char *)zVal : "";
	nSet = zVal ? (int)SyStrlen(zSet) : 0;
	while( DomTokNext(zQuery,nQuery,&iOff,&zTok,&nTok) ){
		++nSeen;
		if( !DomTokHas(zSet,nSet,zTok,nTok) ){
			bAll = 0;
			break;
		}
	}
	if( zVal ){
		xmlFree(zVal);
	}
	return nSeen > 0 && bAll;
}
/* Live, and the receiver is never in it -- the same subtree walk the two
 * name lookups make. iWant < 0 counts instead of indexing. */
static xmlNodePtr DomGebcnWalk(xmlNodePtr pRoot,const char *zQuery,int nQuery,
	int iWant,int *pnCount)
{
	xmlNodePtr pCur = pRoot ? pRoot->children : 0;
	int iCount = 0;
	while( pCur ){
		if( DomGebcnMatch(pCur,zQuery,nQuery) ){
			if( iWant >= 0 && iCount == iWant ){
				return pCur;
			}
			iCount++;
		}
		pCur = DomWalkNext(pCur,pRoot);
	}
	if( pnCount ){
		*pnCount = iCount;
	}
	return 0;
}

/* ===== DOMDocument ===== */

/*
 * DOMDocument::__construct(string $version = '1.0', string $encoding = '')
 *
 * The chunk reached the document through `parent::__construct(__dom_doc_new(..))`;
 * a native constructor writes its own two slots, and $__doc is the document
 * ITSELF (php's ownerDocument is null on a document, which __get answers).
 */
DOM_METHOD(vm_builtin_DOMDocument_construct)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	const char *zVersion = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "1.0";
	const char *zEncoding = nArg > 1 ? ph7_value_to_string(apArg[1],0) : "";
	xmlDocPtr pDoc;
	phl_xmldoc *pShell;
	phl_domnode *pRes;
	if( pThis == 0 ){
		return PH7_OK;
	}
	/* The version goes through as WRITTEN -- `new DOMDocument('')` is a document
	 * whose `version` reads "" and whose declaration says `version=""`, which is
	 * php's answer (only an omitted argument takes the "1.0" default, and that
	 * one is the signature's). */
	pDoc = xmlNewDoc((const xmlChar *)zVersion);
	if( pDoc == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	if( zEncoding[0] ){
		pDoc->encoding = xmlStrdup((const xmlChar *)zEncoding);
	}
	pShell = PH7_LibxmlNewDoc(pVm,pDoc);
	pRes = pShell ? DomNewRes(pVm,pShell,pDoc) : 0;
	if( pRes == 0 ){
		if( pShell == 0 ){
			xmlFreeDoc(pDoc);
		}
		return PH7_ContextMemoryError(pCtx);
	}
	DomSetRes(pVm,pThis,pRes);
	PH7_NativeSetAttrObj(pVm,pThis,DOM_DOC,pThis);
	return PH7_OK;
}
/*
 * The URI php stamps on a document parsed from MEMORY.
 *
 * A file parse takes its URI from the file; a memory parse has none, and php
 * gives it the process's CURRENT DIRECTORY with a trailing separator so that a
 * relative `xml:base` (and every `baseURI` under it) resolves against the same
 * place a relative include would. The path is the bytes getcwd() answers, not a
 * URI: a space stays a space. Asks the VFS rather than the C library so the
 * win32 backend answers its own spelling.
 *
 * The answer travels through the context's RESULT slot, which is where the VFS
 * writes it -- every caller sets its own return value afterwards.
 */
static void DomCwdUri(ph7_context *pCtx,SyBlob *pOut)
{
	const ph7_vfs *pVfs = pCtx->pVm->pEngine->pVfs;
	SyBlobInit(pOut,&pCtx->pVm->sAllocator);
	PH7_MemObjRelease(pCtx->pRet);
	if( pVfs && pVfs->xGetcwd && pVfs->xGetcwd(pCtx) == PH7_OK
	 && (pCtx->pRet->iFlags & MEMOBJ_STRING) != 0 ){
		const char *zDir = (const char *)SyBlobData(&pCtx->pRet->sBlob);
		sxu32 nDir = SyBlobLength(&pCtx->pRet->sBlob);
		SyBlobAppend(pOut,zDir,nDir);
		if( nDir < 1 || (zDir[nDir - 1] != '/' && zDir[nDir - 1] != '\\') ){
			SyBlobAppend(pOut,"/",sizeof(char));
		}
	}
	PH7_MemObjRelease(pCtx->pRet);
	SyBlobNullAppend(pOut);
}
/* Stamp it, unless the parse already gave the document one. */
static void DomStampCwd(ph7_context *pCtx,xmlDocPtr pDoc)
{
	SyBlob sDir;
	if( pDoc == 0 || pDoc->URL ){
		return;
	}
	DomCwdUri(pCtx,&sDir);
	if( SyBlobLength(&sDir) > 0 ){
		pDoc->URL = xmlStrdup((const xmlChar *)SyBlobData(&sDir));
	}
	SyBlobRelease(&sDir);
}
/*
 * The parse options one of php's load methods actually runs with: the caller's
 * `$options`, OR'd with what the document's own directives ask for.
 *
 *   preserveWhiteSpace = false  ->  NOBLANKS   (drop ignorable whitespace)
 *   substituteEntities = true   ->  NOENT      (expand entity references)
 *   validateOnParse    = true   ->  DTDVALID   (validate against the DTD)
 *   resolveExternals   = true   ->  DTDATTR    (apply the DTD's default
 *                                               attributes -- which is also
 *                                               what makes libxml LOAD an
 *                                               external subset)
 *   recover            = true   ->  RECOVER    (keep what parsed)
 *
 * The two directions never cancel: a directive can only ADD to the argument,
 * which is why `loadXML($s, LIBXML_NOENT)` expands entities on a document whose
 * `substituteEntities` is false.
 */
static int DomParseOptions(ph7_class_instance *pThis,int iOpts)
{
	if( pThis == 0 ){
		return iOpts;
	}
	if( !DomDocFlag(pThis,DOM_F_PRESERVE_WS) ){
		iOpts |= XML_PARSE_NOBLANKS;
	}
	if( DomDocFlag(pThis,DOM_F_SUBST_ENT) ){
		iOpts |= XML_PARSE_NOENT;
	}
	if( DomDocFlag(pThis,DOM_F_VALIDATE) ){
		iOpts |= XML_PARSE_DTDVALID;
	}
	if( DomDocFlag(pThis,DOM_F_RESOLVE_EXT) ){
		iOpts |= XML_PARSE_DTDATTR;
	}
	if( DomDocFlag(pThis,DOM_F_RECOVER) ){
		iOpts |= XML_PARSE_RECOVER;
	}
	return iOpts;
}
/*
 * A RECOVERING parse reports its diagnostics whatever `error_reporting()` says.
 *
 * php forces E_WARNING back into the mask for the duration of a parse it is
 * recovering from -- the point being that a document which came back DAMAGED
 * must not do so in silence, however the script has configured reporting. It
 * forces that one level only: a libxml WARNING (an E_NOTICE) stays suppressed.
 * Answers the previous state, which the caller restores.
 */
typedef struct { sxi32 iMask; int bOn; } phl_dom_errsave;
static phl_dom_errsave DomForceWarnings(ph7_vm *pVm,int bRecover)
{
	phl_dom_errsave sSave;
	sSave.iMask = pVm->iErrMask;
	sSave.bOn = pVm->bErrReport;
	if( bRecover ){
		pVm->iErrMask |= E_WARNING;
		pVm->bErrReport = 1;
	}
	return sSave;
}
static void DomRestoreWarnings(ph7_vm *pVm,phl_dom_errsave sSave)
{
	pVm->iErrMask = sSave.iMask;
	pVm->bErrReport = sSave.bOn;
}
/*
 * Can php's dom_get_valid_file_path resolve this name at all? A plain path (or
 * a file: URL, once its prefix is off) goes through realpath and then
 * expand_filepath, and both refuse a name of MAXPATHLEN-1 bytes or more --
 * counted with the working directory joined in front for a relative one. A
 * URL of any other scheme is handed to libxml untouched and always passes.
 * load() answers false in silence for an unresolvable name; the schema doors
 * say "Invalid Schema file source" / "Invalid RelaxNG file source".
 */
static int DomPathResolvable(ph7_context *pCtx,const char *zFile,int nFile)
{
	int nScheme = PH7_VmUrlSchemeLen(zFile,nFile);
	int nMax = PHL_DIR_RECORD - 1;   /* php's MAXPATHLEN */
	int bAbs;
	if( nScheme > 0 ){
		if( !(nScheme == (int)sizeof("file")-1 && SyStrnicmp(zFile,"file",sizeof("file")-1) == 0) ){
			return 1;
		}
		if( nFile >= (int)sizeof("file:///")-1 && SyStrnicmp(zFile,"file:///",sizeof("file:///")-1) == 0 ){
			zFile += sizeof("file://")-1;
			nFile -= (int)sizeof("file://")-1;
		}else if( nFile >= (int)sizeof("file://localhost/")-1
		 && SyStrnicmp(zFile,"file://localhost/",sizeof("file://localhost/")-1) == 0 ){
			zFile += sizeof("file://localhost")-1;
			nFile -= (int)sizeof("file://localhost")-1;
		}
	}
	if( nFile >= nMax - 1 ){
		return 0;
	}
	bAbs = zFile[0] == '/' || zFile[0] == '\\' || (nFile > 1 && zFile[1] == ':');
	if( !bAbs ){
		SyBlob sDir;
		int nDir;
		DomCwdUri(pCtx,&sDir);
		nDir = (int)SyBlobLength(&sDir);   /* the directory and its separator */
		SyBlobRelease(&sDir);
		if( nDir + nFile >= nMax - 1 ){
			return 0;
		}
	}
	return 1;
}
/*
 * php_is_stream_path: a name whose scheme is followed by `://` -- or the one
 * scheme that is not, `data:` -- is a stream's own name.
 */
static int DomIsStreamPath(const char *z)
{
	int n = 0;
	if( z == 0 ){
		return 0;
	}
	while( (z[n] >= 'a' && z[n] <= 'z') || (z[n] >= 'A' && z[n] <= 'Z')
	    || (z[n] >= '0' && z[n] <= '9') || z[n] == '+' || z[n] == '-' || z[n] == '.' ){
		n++;
	}
	return z[n] == ':' && n > 1
		&& ((z[n+1] == '/' && z[n+2] == '/') || (n == 4 && SyStrnicmp(z,"data",4) == 0));
}
/*
 * The modern documents' URI is a URI: php puts `file://` in front of the name
 * libxml gave a file the parser read, unless it is already one or names a
 * stream of its own. (php's own form on Windows is `file:///` + the drive.)
 */
static xmlChar * DomFileUri(const xmlChar *zName)
{
	xmlChar *zOut;
	if( zName == 0 || DomIsStreamPath((const char *)zName)
	 || xmlStrncmp(zName,(const xmlChar *)"file:/",6) == 0 ){
		return zName ? xmlStrdup(zName) : 0;
	}
#if defined(__WINNT__) || defined(_WIN32)
	zOut = xmlStrdup((const xmlChar *)"file:///");
#else
	zOut = xmlStrdup((const xmlChar *)"file://");
#endif
	return zOut ? xmlStrcat(zOut,zName) : 0;
}
/*
 * The path php names a loaded file by: the VFS's canonical absolute name, or
 * the working directory joined to it when the file does not exist and there is
 * nothing to canonicalize. Answers it NUL-terminated in *pOut.
 */
static void DomAbsPath(ph7_context *pCtx,const char *zFile,SyBlob *pOut)
{
	const ph7_vfs *pVfs = pCtx->pVm->pEngine->pVfs;
	int bAbs = zFile[0] == '/' || zFile[0] == '\\'
		|| (zFile[0] && zFile[1] == ':');   /* the win32 spelling */
	SyBlobInit(pOut,&pCtx->pVm->sAllocator);
	PH7_MemObjRelease(pCtx->pRet);
	if( pVfs && pVfs->xRealpath && pVfs->xRealpath(zFile,pCtx) == PH7_OK
	 && (pCtx->pRet->iFlags & MEMOBJ_STRING) != 0
	 && SyBlobLength(&pCtx->pRet->sBlob) > 0 ){
		SyBlobAppend(pOut,SyBlobData(&pCtx->pRet->sBlob),SyBlobLength(&pCtx->pRet->sBlob));
	}else{
		/* Not there to canonicalize -- but php still resolves the part that IS
		 * there (expand_filepath walks each existing component through its
		 * links), so a missing file under a linked directory is named by the
		 * directory's real path; on macOS every temp path is one (/var ->
		 * /private/var). The longest existing prefix is resolved and the missing
		 * tail kept as written. A bare drive ("C:") is never a prefix: it would
		 * resolve to that drive's working directory. */
		SyBlob sFull,sPre;
		const char *zFull;
		sxu32 nFull,i,nTail = 0;
		SyBlobInit(&sFull,&pCtx->pVm->sAllocator);
		SyBlobInit(&sPre,&pCtx->pVm->sAllocator);
		if( !bAbs ){
			SyBlob sDir;
			DomCwdUri(pCtx,&sDir);
			SyBlobAppend(&sFull,SyBlobData(&sDir),SyBlobLength(&sDir));
			SyBlobRelease(&sDir);
		}
		SyBlobAppend(&sFull,zFile,(sxu32)SyStrlen(zFile));
		SyBlobNullAppend(&sFull);
		zFull = (const char *)SyBlobData(&sFull);
		nFull = (sxu32)SyStrlen(zFull);
		for( i = nFull ; i > 1 && pVfs && pVfs->xRealpath ; --i ){
			if( (zFull[i-1] != '/' && zFull[i-1] != '\\') || zFull[i-2] == ':' ){
				continue;
			}
			SyBlobReset(&sPre);
			SyBlobAppend(&sPre,zFull,i-1);
			SyBlobNullAppend(&sPre);
			PH7_MemObjRelease(pCtx->pRet);
			if( pVfs->xRealpath((const char *)SyBlobData(&sPre),pCtx) == PH7_OK
			 && (pCtx->pRet->iFlags & MEMOBJ_STRING) != 0
			 && SyBlobLength(&pCtx->pRet->sBlob) > 0 ){
				SyBlobAppend(pOut,SyBlobData(&pCtx->pRet->sBlob),SyBlobLength(&pCtx->pRet->sBlob));
				nTail = nFull - (i-1);
				break;
			}
		}
		if( nTail > 0 ){
			SyBlobAppend(pOut,zFull + (nFull - nTail),nTail);
		}else{
			SyBlobAppend(pOut,zFull,nFull);
		}
		SyBlobRelease(&sPre);
		SyBlobRelease(&sFull);
	}
	PH7_MemObjRelease(pCtx->pRet);
	SyBlobNullAppend(pOut);
}
/*
 * Point the receiver at a freshly parsed tree, as both load methods do: the
 * document object keeps its identity and everything under the OLD tree becomes
 * stale, so the per-document wrapper cache is dropped with it. Answers 0 when
 * there is no tree to install, which is each method's `false`; the previous
 * tree is left alone in that case, as php leaves it.
 */
static int DomInstallParsed(ph7_context *pCtx,ph7_class_instance *pThis,xmlDocPtr pDoc)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_xmldoc *pShell = pDoc ? PH7_LibxmlNewDoc(pVm,pDoc) : 0;
	phl_domnode *pRes = pShell ? DomNewRes(pVm,pShell,pDoc) : 0;
	ph7_value *pNodes;
	if( pRes == 0 ){
		if( pDoc && pShell == 0 ){
			xmlFreeDoc(pDoc);
		}
		return 0;
	}
	DomSetRes(pVm,pThis,pRes);
	pNodes = PH7_NativeAttr(pThis,DOM_NODES);
	if( pNodes ){
		PH7_MemObjRelease(pNodes);
		PH7_MemObjToHashmap(pNodes);
	}
	return 1;
}
/* DOMDocument::loadXML(string $source, int $options = 0): bool -- the receiver
 * is REPOINTED at a new tree, so its identity cache is dropped with it. */
DOM_METHOD(vm_builtin_DOMDocument_loadXML)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	int nLen = 0;
	const char *zSrc = nArg > 0 ? ph7_value_to_string(apArg[0],&nLen) : "";
	int iOpts = nArg > 1 ? ph7_value_to_int(apArg[1]) : 0;
	phl_dom_errsave sErr;
	xmlDocPtr pDoc;
	sxu32 nMark;
	if( pThis == 0 ){
		return PH7_OK;
	}
	if( nLen < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"DOMDocument::loadXML(): Argument #1 ($source) must not be empty");
	}
	iOpts = DomParseOptions(pThis,iOpts);
	sErr = DomForceWarnings(pVm,(iOpts & XML_PARSE_RECOVER) != 0);
	nMark = PH7_LibxmlCaptureBegin(pVm);
	pDoc = xmlReadMemory(zSrc,nLen,0,0,iOpts);
	PH7_LibxmlCaptureEndOpts(pVm,nMark,"DOMDocument::loadXML",iOpts);
	DomRestoreWarnings(pVm,sErr);
	DomStampCwd(pCtx,pDoc);
	ph7_result_bool(pCtx,DomInstallParsed(pCtx,pThis,pDoc));
	return PH7_OK;
}
/*
 * DOMDocument::load(string $filename, int $options = 0): bool
 *
 * The same parse as loadXML from a FILE, and php reads that file through its
 * own stream layer (which is what makes a wrapper and a userland stream valid
 * destinations there, and what this does too) while letting libxml word the
 * failure. What only a differential decides:
 *
 *   * a file that is not THERE is libxml's own `I/O warning : failed to load
 *     external entity "<path>"` and nothing else, while one that exists and
 *     cannot be opened ALSO gets php's stream warning in front of it;
 *   * the document's URI is the RESOLVED absolute path -- so `load('a/../b.xml')`
 *     answers the canonical name -- and it is a URI, not a path: a space in it
 *     comes back as `%20`;
 *   * a failed load leaves the receiver's previous tree exactly where it was.
 */
/*
 * Read a file for one of the two file-loading methods: the bytes into *pBody,
 * the name libxml is to know it by into *pPath. Answers 0 when the file could
 * not be read at all, with php's diagnostics already raised -- the receiver is
 * left alone then, and the method answers false.
 */
static int DomReadFileAs(ph7_context *pCtx,const char *zFile,int nFile,const char *zFn,
	SyBlob *pBody,SyBlob *pPath,int bVerbatim);
PH7_PRIVATE int PH7_DomReadFile(ph7_context *pCtx,const char *zFile,int nFile,const char *zFn,
	SyBlob *pBody,SyBlob *pPath,int bVerbatim)
{
	return DomReadFileAs(pCtx,zFile,nFile,zFn,pBody,pPath,bVerbatim);
}
/*
 * bVerbatim: libxml is to know the file by the path AS WRITTEN rather than by
 * its canonical absolute name -- loadHTMLFile's rule (see its call).
 */
static int DomReadFileAs(ph7_context *pCtx,const char *zFile,int nFile,const char *zFn,
	SyBlob *pBody,SyBlob *pPath,int bVerbatim)
{
	ph7_vm *pVm = pCtx->pVm;
	const ph7_io_stream *pStream;
	void *pHandle;
	int bBasedir,bAbsent = 0;
	int nScheme = PH7_VmUrlSchemeLen(zFile,nFile);
	if( !bVerbatim && nFile >= (int)sizeof("file:///")-1
	 && SyStrnicmp(zFile,"file:///",sizeof("file:///")-1) == 0 ){
		/* php's _dom_get_valid_file_path: a LOCAL file uri names the path it
		 * carries, resolved like any other -- `file:///a/b` is `/a/b` */
		DomAbsPath(pCtx,zFile + sizeof("file://")-1,pPath);
	}else if( !bVerbatim && nFile >= (int)sizeof("file://localhost/")-1
	 && SyStrnicmp(zFile,"file://localhost/",sizeof("file://localhost/")-1) == 0 ){
		DomAbsPath(pCtx,zFile + sizeof("file://localhost")-1,pPath);
	}else if( bVerbatim || nScheme > 0 || DomIsStreamPath(zFile) ){
		/* (a url is libxml's name for itself, never a path to make absolute --
		 * a file uri naming another host included) */
		SyBlobInit(pPath,&pVm->sAllocator);
		SyBlobAppend(pPath,zFile,(sxu32)nFile);
		SyBlobNullAppend(pPath);
	}else{
		DomAbsPath(pCtx,zFile,pPath);
	}
	{
		/* php's libxml opener stats a READ quietly before it opens anything, through
		 * the wrapper's own url_stat(): a userland wrapper that answers no is a file
		 * that is not there -- libxml's warning alone, no open -- one without the
		 * method is php's `is not implemented!` and the same, and one that throws
		 * ends the load with nothing more said. (Not the stat family's call: it
		 * neither reads nor fills the stat cache.) The name is copied first: the
		 * wrapper is php code, and running it can move the value zFile is in. */
		ph7_int64 aVal[13];
		SyBlob sAsked;
		int rcU;
		SyBlobInit(&sAsked,&pVm->sAllocator);
		SyBlobAppend(&sAsked,zFile,(sxu32)nFile);
		SyBlobNullAppend(&sAsked);
		rcU = PH7_StreamUserUrlStat(pCtx,(const char *)SyBlobData(&sAsked),PH7_URL_STAT_QUIET,aVal);
		SyBlobRelease(&sAsked);
		if( PH7_CALLBACK_UNWOUND(rcU) ){
			SyBlobRelease(pPath);
			return 0;
		}
		bAbsent = rcU == PHL_URLSTAT_FAIL;
	}
	/* (and a scheme no wrapper answers to is named, the plain files taking it) */
	pStream = PH7_VfsStreamDeviceOrFile(pCtx,&zFile,nFile);
	/* php hands its document loaders the context libxml_set_streams_context()
	 * left, which is what lets a `load('http://…')` carry a script's own headers
	 * and user agent. The slot was stored and answered and READ BY NOTHING until
	 * there was an http:// wrapper to read it; a file:// open ignores it exactly
	 * as php's does. */
	{
		/* ...and when none was set, the DEFAULT context, made on demand: php's
		 * opener asks php_stream_context_from_zval(NULL), so a userland wrapper
		 * always sees a context, stream_context_set_default()'s options in it. */
		phl_stream_ctx *pXmlCtx = PH7_StreamCtxFromValue(&pVm->sXmlStreamsCtx);
		PH7_StreamCtxArm(pVm,pXmlCtx ? pXmlCtx : PH7_StreamCtxDefault(pVm));
	}
	/* php's libxml opener stats a plain name QUIETLY first, so a name
	 * open_basedir refuses reads as one that is not there */
	bBasedir = pStream == pVm->pDefStream && !PH7_VmBasedirAllows(pVm,zFile);
	pHandle = (pStream && pStream->xRead && !bBasedir && !bAbsent) ? PH7_StreamOpenHandle(pVm,pStream,zFile,
		PH7_IO_OPEN_RDONLY,FALSE,0,FALSE,0,ph7_function_name(pCtx)) : 0;
	if( pHandle == 0 ){
		/* php's stream layer says nothing about a file that is simply absent --
		 * only libxml does, in its own words and with no source location. A file
		 * that IS there and would not open (a mode, a lock) gets both, and so does
		 * any wrapper but the plain files' that refused the open. */
		const ph7_vfs *pVfs = pVm->pEngine->pVfs;
		SyBlob sMsg;
		sxu32 nMark;
		if( !bBasedir && !bAbsent && pStream && pStream != pVm->pDefStream ){
			VfsThrowOpenWarning(pCtx,zFile);
		}else if( !bBasedir && !bAbsent && pVfs && pVfs->xFileExists && pVfs->xFileExists(zFile) == PH7_OK ){
			VfsThrowOpenWarning(pCtx,zFile);
		}
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobFormat(&sMsg,"failed to load external entity \"%s\"\n",
			(const char *)SyBlobData(pPath));
		SyBlobNullAppend(&sMsg);
		/* Both of libxml's channels, as php feeds them: the structured copy is
		 * what `libxml_get_errors()`/`libxml_get_last_error()` answer (level
		 * WARNING, no file, no line), and the generic one is the text that gets
		 * PRINTED -- with the severity spelled into it and at E_WARNING. */
		nMark = PH7_LibxmlCaptureBegin(pVm);
		PH7_LibxmlQueueError(pVm,XML_ERR_WARNING,XML_IO_LOAD_ERROR,0,0,
			(const char *)SyBlobData(&sMsg),0);
		if( pVm->bLibxmlInternalErr ){
			xmlSetStructuredErrorFunc(0,0);   /* nothing to drain: it stays queued */
		}else{
			SyBlob sGen;
			PH7_LibxmlDropErrors(pVm,nMark);
			SyBlobInit(&sGen,&pVm->sAllocator);
			SyBlobFormat(&sGen,"I/O warning : %s",(const char *)SyBlobData(&sMsg));
			SyBlobNullAppend(&sGen);
			PH7_LibxmlRaiseGeneric(pVm,zFn,(const char *)SyBlobData(&sGen));
			SyBlobRelease(&sGen);
		}
		SyBlobRelease(&sMsg);
		SyBlobRelease(pPath);
		return 0;
	}
	SyBlobInit(pBody,&pVm->sAllocator);
	PH7_StreamReadWholeFile(pHandle,pStream,pBody);
	PH7_StreamCloseHandle(pStream,pHandle);
	return 1;
}
DOM_METHOD(vm_builtin_DOMDocument_load)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	const char *zFile;
	int nFile = 0;
	int iOpts = nArg > 1 ? ph7_value_to_int(apArg[1]) : 0;
	phl_dom_errsave sErr;
	SyBlob sBody,sPath;
	xmlDocPtr pDoc;
	sxu32 nMark;
	zFile = nArg > 0 ? ph7_value_to_string(apArg[0],&nFile) : "";
	if( pThis == 0 ){
		return PH7_OK;
	}
	if( nFile != (int)SyStrlen(zFile) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"DOMDocument::load(): Argument #1 ($filename) must not contain any null bytes");
	}
	if( nFile < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"DOMDocument::load(): Argument #1 ($filename) must not be empty");
	}
	if( !DomPathResolvable(pCtx,zFile,nFile)
	 || !PH7_DomReadFile(pCtx,zFile,nFile,"DOMDocument::load",&sBody,&sPath,0) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( SyBlobLength(&sBody) < 1 ){
		/* libxml's memory parser will not even start on nothing, so the error
		 * php's FILE parser raises there is queued by hand -- same level, same
		 * code, same wording, so `libxml_get_errors()` reports what php's does
		 * and the drain prints php's sentence. */
		nMark = PH7_LibxmlCaptureBegin(pVm);
		PH7_LibxmlQueueError(pVm,XML_ERR_FATAL,XML_ERR_DOCUMENT_EMPTY,1,1,
			"Document is empty\n",(const char *)SyBlobData(&sPath));
		PH7_LibxmlCaptureEnd(pVm,nMark,"DOMDocument::load");
		SyBlobRelease(&sBody);
		SyBlobRelease(&sPath);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	iOpts = DomParseOptions(pThis,iOpts);
	sErr = DomForceWarnings(pVm,(iOpts & XML_PARSE_RECOVER) != 0);
	nMark = PH7_LibxmlCaptureBegin(pVm);
	/* The path is the parse's URL: libxml turns it into the document's URI and
	 * names it in every diagnostic the parse raises. */
	pDoc = xmlReadMemory((const char *)SyBlobData(&sBody),(int)SyBlobLength(&sBody),
		(const char *)SyBlobData(&sPath),0,iOpts);
	PH7_LibxmlCaptureEndOpts(pVm,nMark,"DOMDocument::load",iOpts);
	DomRestoreWarnings(pVm,sErr);
	SyBlobRelease(&sBody);
	SyBlobRelease(&sPath);
	ph7_result_bool(pCtx,DomInstallParsed(pCtx,pThis,pDoc));
	return PH7_OK;
}
/*
 * DOMDocument::loadHTML(string $source, int $options = 0): bool
 * DOMDocument::loadHTMLFile(string $filename, int $options = 0): bool
 *
 * The other parser: HTML is not XML and libxml has a second one for it, which
 * closes what the markup left open, supplies the `html`/`body` php's
 * `LIBXML_HTML_NOIMPLIED` asks it not to, and stamps the DTD
 * `LIBXML_HTML_NODEFDTD` asks it not to. What comes out is an HTML DOCUMENT --
 * node type 13, its own serializer -- and the differences from the XML side are
 * measured ones: the document's own directives reach NOTHING here (only
 * `$options` does), a document parsed from a STRING is given no URI at all
 * (where loadXML stamps the working directory), and there is no well-formedness
 * to fail on, so the answer is true for anything that is not empty.
 */
/*
 * php's sequence for an HTML parse, not htmlReadMemory(): a context made over
 * the bytes, the options applied only when there are any, then
 * htmlParseDocument(). The two disagree on a document that declares no charset:
 * libxml 2.9's reader takes its non-ASCII bytes as UTF-8, while php's sequence
 * reads them as ISO-8859-1, so `<p>é</p>` is `Ã©` in php. (php also resets the
 * context's inherited parser flags first; nothing here moves libxml's global
 * defaults, so a fresh context already holds them.) A file's path is the
 * input's name, which is what stamps the document's URI.
 */
static xmlDocPtr DomHtmlParse(const char *zSrc,int nSrc,const char *zUrl,int iOpts)
{
	htmlParserCtxtPtr pParser = htmlCreateMemoryParserCtxt(zSrc,nSrc);
	xmlDocPtr pDoc;
	if( pParser == 0 ){
		return 0;
	}
	if( zUrl && pParser->input && pParser->input->filename == 0 ){
		pParser->input->filename = (char *)xmlStrdup((const xmlChar *)zUrl);
	}
	if( iOpts ){
		htmlCtxtUseOptions(pParser,iOpts);
	}
	htmlParseDocument(pParser);
	pDoc = pParser->myDoc;
	pParser->myDoc = 0;
	htmlFreeParserCtxt(pParser);
	return pDoc;
}
static int DomLoadHtml(ph7_context *pCtx,int nArg,ph7_value **apArg,int bFile)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	const char *zFn = bFile ? "DOMDocument::loadHTMLFile" : "DOMDocument::loadHTML";
	const char *zArg = bFile ? "filename" : "source";
	const char *zSrc;
	int nSrc = 0;
	int iOpts = nArg > 1 ? ph7_value_to_int(apArg[1]) : 0;
	SyBlob sBody,sPath;
	xmlDocPtr pDoc;
	sxu32 nMark;
	zSrc = nArg > 0 ? ph7_value_to_string(apArg[0],&nSrc) : "";
	if( pThis == 0 ){
		return PH7_OK;
	}
	if( bFile && nSrc != (int)SyStrlen(zSrc) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #1 ($filename) must not contain any null bytes",zFn);
	}
	if( nSrc < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #1 ($%s) must not be empty",zFn,zArg);
	}
	if( bFile ){
		/* loadHTMLFile hands libxml the path AS WRITTEN -- php's
		 * htmlCreateFileParserCtxt(source): no working directory joined and no
		 * link resolved, unlike load(), which canonicalizes first. It is the name
		 * the document's URI and every diagnostic carry. */
		if( !DomReadFileAs(pCtx,zSrc,nSrc,zFn,&sBody,&sPath,1) ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}else{
		/* A string has no URI: php leaves the document's null. */
		SyBlobInit(&sBody,&pVm->sAllocator);
		SyBlobAppend(&sBody,zSrc,(sxu32)nSrc);
		SyBlobInit(&sPath,&pVm->sAllocator);
		SyBlobNullAppend(&sPath);
	}
	nMark = PH7_LibxmlCaptureBegin(pVm);
	if( SyBlobLength(&sBody) > 0 ){
		pDoc = DomHtmlParse((const char *)SyBlobData(&sBody),(int)SyBlobLength(&sBody),
			bFile ? (const char *)SyBlobData(&sPath) : 0,iOpts);
	}else{
		/* An empty FILE is still a document here, unlike on the XML side: php's
		 * HTML parser says `Document is empty` and hands back the DTD-only
		 * document `htmlNewDoc` builds. libxml's memory parser will not start on
		 * nothing, so both halves are made by hand. (An empty STRING never gets
		 * this far -- it is the ValueError above.) */
		PH7_LibxmlQueueError(pVm,XML_ERR_ERROR,XML_ERR_DOCUMENT_EMPTY,1,1,
			"Document is empty\n",(const char *)SyBlobData(&sPath));
		pDoc = htmlNewDoc(0,0);
		if( pDoc ){
			pDoc->URL = xmlStrdup((const xmlChar *)SyBlobData(&sPath));
		}
	}
	PH7_LibxmlCaptureEndOpts(pVm,nMark,zFn,iOpts);
	SyBlobRelease(&sBody);
	SyBlobRelease(&sPath);
	ph7_result_bool(pCtx,DomInstallParsed(pCtx,pThis,pDoc));
	return PH7_OK;
}
DOM_METHOD(vm_builtin_DOMDocument_loadHTML)
{
	return DomLoadHtml(pCtx,nArg,apArg,FALSE);
}
DOM_METHOD(vm_builtin_DOMDocument_loadHTMLFile)
{
	return DomLoadHtml(pCtx,nArg,apArg,TRUE);
}
/*
 * The two save options php reads, and what they mean to libxml.
 *
 * `LIBXML_NOEMPTYTAG` turns `<e/>` into `<e></e>` and reaches BOTH dumps -- a
 * node's as much as a document's -- while `LIBXML_NOXMLDECL` only reaches the
 * whole-document one (a node's output has no declaration to drop). Every other
 * bit of `$options` is ignored, unknown ones included. php spells the first one
 * with libxml's library-wide switch; this file asks for it per dump instead,
 * which says the same thing without touching global state -- except where the
 * document itself is the node (DomDumpDocAsNode), whose call has no save
 * context to ask, and which sets the switch around it with the deprecation
 * warning silenced.
 *
 * Both dumps therefore run through libxml's save API. The DOCUMENT's goes out
 * in the encoding its declaration names -- which is also how a document whose
 * encoding has no converter fails, with no context to write through -- and a
 * NODE's is always UTF-8, as php's is.
 */
#define DOM_SAVE_NOXMLDECL  2
#define DOM_SAVE_NOEMPTYTAG 4
static int DomSaveFlags(int bFormat,int iOpts,int bDoc)
{
	/* AS_XML because the receiver may be an HTML document (`loadHTML` makes
	 * one): libxml's save context would hand such a document to the HTML
	 * serializer, and php's XML savers write XML whatever the document is --
	 * declaration, `<br/>` and all. */
	int iSave = XML_SAVE_AS_XML | (bFormat ? XML_SAVE_FORMAT : 0);
	if( iOpts & DOM_SAVE_NOEMPTYTAG ){
		iSave |= XML_SAVE_NO_EMPTY;
	}
	if( bDoc && (iOpts & DOM_SAVE_NOXMLDECL) ){
		iSave |= XML_SAVE_NO_DECL;
	}
	return iSave;
}
/*
 * Serialize a whole document (pNode == 0) or one node the way php's savers do.
 * Answers the bytes in *pzOut (xmlFree'd by the caller) and their count, or -1.
 */
/*
 * php 8.4's tree parks an attribute's binding on the DOCUMENT rather than
 * declaring it (DomNsForCreateModernAttr), so an attribute made by
 * `createAttributeNS`, or renamed into a URI, carries a prefix nothing on its
 * element declares. libxml's saver writes that prefix literally and declares
 * nothing, which is not namespace-well-formed -- our own parser refuses to read
 * the bytes back with `Namespace prefix p for foo on r is not defined`. php
 * mints the declaration as it writes, and the prefix it writes is the
 * serializer's choice rather than the attribute's:
 *
 *   an in-scope PREFIXED binding of the URI      -- write under that prefix
 *   else the attribute's own prefix, when this
 *     element does not itself declare it         -- declare it here
 *   else                                         -- declare `ns1`, `ns2`, ...
 *
 * A DEFAULT declaration is never reused and never satisfies one, on either
 * side of the test: an unprefixed attribute name is in no namespace whatever is
 * in scope, so an attribute in a URI the default binds still gets `ns1`. An
 * ancestor's binding of the prefix is SHADOWED rather than stepped over -- the
 * collision that forces `ns1` is one on this very element, which is exactly the
 * only collision `xmlNewNs` itself refuses.
 *
 * "In scope" is counted from the node being DUMPED, not from the root: a
 * `saveXml($node)` whose subtree binds nothing mints its own declaration even
 * when an ancestor of $node binds that URI, and the same document saved whole
 * writes the ancestor's prefix instead. That is why the search is bounded here
 * rather than left to xmlSearchNs.
 *
 * The tree itself does not change -- `$attr->prefix` reads back the prefix it
 * was made with whatever the bytes say -- so every retarget and every minted
 * declaration is undone once the bytes are out.
 */
typedef struct dom_ns_fix dom_ns_fix;
struct dom_ns_fix {
	xmlAttrPtr pAttr;    /* the attribute whose binding was retargeted, or 0 for a
	                      * declaration minted for an ELEMENT's own binding, which
	                      * is never retargeted */
	xmlNsPtr pOld;       /* what it was bound to before */
	xmlNodePtr pElem;    /* element a declaration was minted on, or 0 */
	xmlNsPtr pMint;      /* that declaration */
	xmlNodePtr pRet;     /* an ELEMENT whose binding was retargeted, or 0 */
	xmlNsPtr pRetOld;    /* what it was bound to before */
	xmlNsPtr pAside;     /* a spelt declaration taken off pRet's list for the
	                      * bytes, or 0 -- and the one it followed (0: head) */
	xmlNsPtr pAsideAfter;
	dom_ns_fix *pNext;
};
/* A declaration of zPrefix in scope at pElem, looking no further out than
 * pStop (0 = as far as the tree goes). A prefix of 0 asks for the default. */
static xmlNsPtr DomNsScopePrefix(xmlNodePtr pElem,xmlNodePtr pStop,const xmlChar *zPrefix)
{
	xmlNodePtr pCur;
	for( pCur = pElem ; pCur && pCur->type == XML_ELEMENT_NODE ; pCur = pCur->parent ){
		xmlNsPtr pNs;
		for( pNs = pCur->nsDef ; pNs ; pNs = pNs->next ){
			if( zPrefix == 0 ? pNs->prefix == 0
			  : (pNs->prefix != 0 && xmlStrEqual(pNs->prefix,zPrefix)) ){
				return pNs;
			}
		}
		if( pCur == pStop ){
			break;
		}
	}
	return 0;
}
/* The nearest PREFIXED binding of zHref in that same scope -- the only kind an
 * attribute can be written under. */
static xmlNsPtr DomNsScopeHref(xmlNodePtr pElem,xmlNodePtr pStop,const xmlChar *zHref)
{
	xmlNodePtr pCur;
	for( pCur = pElem ; pCur && pCur->type == XML_ELEMENT_NODE ; pCur = pCur->parent ){
		xmlNsPtr pNs;
		for( pNs = pCur->nsDef ; pNs ; pNs = pNs->next ){
			if( pNs->prefix != 0 && pNs->href != 0 && xmlStrEqual(pNs->href,zHref) ){
				return pNs;
			}
		}
		if( pCur == pStop ){
			break;
		}
	}
	return 0;
}
/* The nearest PREFIXED binding of zHref whose prefix still names it at pElem. */
static xmlNsPtr DomNsScopeHrefLive(xmlNodePtr pElem,xmlNodePtr pStop,const xmlChar *zHref)
{
	xmlNodePtr pCur;
	for( pCur = pElem ; pCur && pCur->type == XML_ELEMENT_NODE ; pCur = pCur->parent ){
		xmlNsPtr pNs;
		for( pNs = pCur->nsDef ; pNs ; pNs = pNs->next ){
			if( pNs->prefix != 0 && pNs->href != 0 && xmlStrEqual(pNs->href,zHref)
			 && DomNsScopePrefix(pElem,pStop,pNs->prefix) == pNs ){
				return pNs;
			}
		}
		if( pCur == pStop ){
			break;
		}
	}
	return 0;
}
static int DomNsFixRecord(dom_ns_fix **ppFix,xmlAttrPtr pAttr,xmlNsPtr pOld,
	xmlNodePtr pElem,xmlNsPtr pMint)
{
	dom_ns_fix *pRec = (dom_ns_fix *)xmlMalloc(sizeof(dom_ns_fix));
	if( pRec == 0 ){
		return -1;
	}
	pRec->pAttr = pAttr;
	pRec->pOld = pOld;
	pRec->pElem = pMint ? pElem : 0;
	pRec->pMint = pMint;
	pRec->pRet = 0;
	pRec->pRetOld = 0;
	pRec->pAside = 0;
	pRec->pAsideAfter = 0;
	pRec->pNext = *ppFix;
	*ppFix = pRec;
	return 0;
}
/* Retarget an ELEMENT for the bytes (pMint: a declaration minted on it for
 * them, or 0) and remember what it carried. */
static int DomNsFixElem(dom_ns_fix **ppFix,xmlNodePtr pElem,xmlNsPtr pUse,xmlNsPtr pMint)
{
	if( DomNsFixRecord(ppFix,0,0,pElem,pMint) ){
		return -1;
	}
	(*ppFix)->pRet = pElem;
	(*ppFix)->pRetOld = pElem->ns;
	pElem->ns = pUse;
	return 0;
}
/*
 * The prefix php's serializer writes an ELEMENT under (xml_serializer.c, the
 * DOM Parsing algorithm's steps 11 and 12), chosen from what its namespace
 * prefix map holds: the xmlns attributes the dump has written so far and the
 * declarations the serializer itself wrote on the way down.  Here that is any
 * declaration on an ANCESTOR inside the dump (a minted one there is written
 * once something points at it, which the retargets below make sure of) and
 * only the SPELT ones on the element itself -- the binding an element minted
 * for its own name is no attribute php's map has heard of yet.
 */
static xmlNsPtr DomNsMapPrefix(xmlNodePtr pElem,xmlNodePtr pStop,const xmlChar *zPrefix)
{
	xmlNodePtr pCur;
	for( pCur = pElem ; pCur && pCur->type == XML_ELEMENT_NODE ; pCur = pCur->parent ){
		xmlNsPtr pNs;
		for( pNs = pCur->nsDef ; pNs ; pNs = pNs->next ){
			if( pCur == pElem && !DomNsIsSpelt(pNs) ){
				continue;
			}
			if( zPrefix == 0 ? pNs->prefix == 0
			  : (pNs->prefix != 0 && xmlStrEqual(pNs->prefix,zPrefix)) ){
				return pNs;
			}
		}
		if( pCur == pStop ){
			break;
		}
	}
	return 0;
}
/* php's "retrieve a preferred prefix": of the prefixes the map holds for the
 * URI, the element's own when it is one of them, else the one added LAST --
 * the innermost declaration, and on one element the last written. */
static xmlNsPtr DomNsMapPreferred(xmlNodePtr pElem,xmlNodePtr pStop,const xmlChar *zHref,
	const xmlChar *zPrefix)
{
	xmlNodePtr pCur;
	xmlNsPtr pLast = 0;
	if( zPrefix ){
		xmlNsPtr pOwn = DomNsMapPrefix(pElem,pStop,zPrefix);
		if( pOwn && pOwn->href && xmlStrEqual(pOwn->href,zHref) ){
			return pOwn;
		}
	}
	for( pCur = pElem ; pCur && pCur->type == XML_ELEMENT_NODE ; pCur = pCur->parent ){
		xmlNsPtr pNs;
		for( pNs = pCur->nsDef ; pNs ; pNs = pNs->next ){
			if( pCur == pElem && !DomNsIsSpelt(pNs) ){
				continue;
			}
			/* ...skipping one a nearer declaration re-binds (php: a prefix
			 * that conflicts with the element's local prefixes map) */
			if( pNs->prefix != 0 && pNs->href != 0 && xmlStrEqual(pNs->href,zHref)
			 && DomNsMapPrefix(pElem,pStop,pNs->prefix) == pNs ){
				pLast = pNs;
			}
		}
		if( pLast || pCur == pStop ){
			break;
		}
	}
	return pLast;
}
static int DomNsSaveElemBinding(xmlNodePtr pCur,xmlNodePtr pStop,xmlNsPtr pOwn,
	dom_ns_fix **ppFix,int *piGen)
{
	xmlNsPtr pUse,pMint;
	/* 11: the default the parent leaves in force IS this namespace -- the
	 * element is written by its local name, whatever prefix it carries. */
	xmlNsPtr pDef = (pCur != pStop && pCur->parent && pCur->parent->type == XML_ELEMENT_NODE)
		? DomNsScopePrefix(pCur->parent,pStop,0) : 0;
	if( pDef && pDef->href && pDef->href[0] && xmlStrEqual(pDef->href,pOwn->href)
	 && DomNsScopePrefix(pCur,pCur,0) == 0 ){
		return pDef != pOwn ? DomNsFixElem(ppFix,pCur,pDef,0) : 0;
	}
	/* 12.2: a prefix the map already holds for the URI */
	pUse = DomNsMapPreferred(pCur,pStop,pOwn->href,pOwn->prefix);
	if( pUse ){
		return pUse != pOwn ? DomNsFixElem(ppFix,pCur,pUse,0) : 0;
	}
	/* 12.5 / 12.6: declared here, under its own prefix -- or the default */
	for( pMint = pCur->nsDef ; pMint ; pMint = pMint->next ){
		if( xmlStrEqual(pMint->prefix,pOwn->prefix) ){
			break;
		}
	}
	if( pMint != 0 ){
		if( pMint->href && xmlStrEqual(pMint->href,pOwn->href) ){
			/* this element's own declaration of exactly that */
			return pMint != pOwn ? DomNsFixElem(ppFix,pCur,pMint,0) : 0;
		}
		if( pOwn->prefix == 0 ){
			/* 12.6: its own xmlns attribute binds the default ELSEWHERE (a
			 * rename moved the element out of what the source declared).
			 * php writes `xmlns="<its URI>"` and skips the attribute -- the
			 * ignore-namespace-definition-attribute flag -- so the spelt
			 * declaration is set aside for the bytes and one of the
			 * element's own stands in its place; a child still bound to the
			 * set-aside one then declares it again for itself. */
			xmlNsPtr pAfter = 0,pAt;
			for( pAt = pCur->nsDef ; pAt && pAt != pMint ; pAt = pAt->next ){
				pAfter = pAt;
			}
			if( pAfter ){
				pAfter->next = pMint->next;
			}else{
				pCur->nsDef = pMint->next;
			}
			pMint->next = 0;
			{
				xmlNsPtr pNew = xmlNewNs(pCur,pOwn->href,0);
				if( pNew == 0 ){
					/* put it straight back: nothing was recorded yet */
					if( pAfter ){
						pMint->next = pAfter->next;
						pAfter->next = pMint;
					}else{
						pMint->next = pCur->nsDef;
						pCur->nsDef = pMint;
					}
					return -1;
				}
				DomNsMarkMinted(pNew);
				if( DomNsFixElem(ppFix,pCur,pNew,pNew) ){
					return -1;
				}
				(*ppFix)->pAside = pMint;
				(*ppFix)->pAsideAfter = pAfter;
			}
			return 0;
		}
		/* 12.5.1: the prefix is in the element's local map, for another URI */
		pMint = 0;
		while( pMint == 0 && *piGen < 1000000 ){
			char zGen[32];
			SyBufferFormat(zGen,sizeof(zGen),"ns%d",*piGen);
			(*piGen)++;
			pMint = xmlNewNs(pCur,pOwn->href,(const xmlChar *)zGen);
		}
		if( pMint == 0 ){
			return -1;
		}
		DomNsMarkMinted(pMint);
		return DomNsFixElem(ppFix,pCur,pMint,pMint);
	}
	pMint = xmlNewNs(pCur,pOwn->href,pOwn->prefix);
	if( pMint == 0 ){
		return -1;
	}
	DomNsMarkMinted(pMint);
	return DomNsFixElem(ppFix,pCur,pMint,pMint);
}
/* Give every element and every attribute under pRoot a prefix the bytes will
 * actually declare. *piGen is php's "prefix index": ONE counter for the whole
 * serialization, so the second element that needs a generated prefix writes
 * `ns2` even where the first one's `ns1` is out of scope; a candidate is only
 * stepped over when this very element already declares it (an ancestor's is
 * shadowed). */
static int DomNsSaveReconcile(xmlNodePtr pRoot,xmlNodePtr pStop,dom_ns_fix **ppFix,int *piGen)
{
	xmlNodePtr pCur = pRoot;
	while( pCur ){
		if( pCur->type == XML_ELEMENT_NODE ){
			xmlNsPtr pOwn = pCur->ns;
			xmlAttrPtr pAttr;
			/* The element's OWN binding first. libxml writes the prefix the
			 * node carries and declares nothing for it, so a subtree whose
			 * root is bound by an ancestor OUTSIDE the dump goes out naming a
			 * prefix the bytes never bind -- and re-parsing those bytes loses
			 * the namespace the nodes came from. php materialises the binding
			 * on whichever element needs it: the dumped root, and equally an
			 * element deeper in whose only declaration is out of the dump.
			 *
			 * A DEFAULT binding is materialised the same way, as `xmlns=`;
			 * `xml` is bound everywhere and declared nowhere. Unlike an
			 * attribute nothing is RETARGETED here -- the element keeps the
			 * very binding it was made with and only the bytes gain a
			 * declaration -- so the element pass is also what lets the
			 * attribute pass below reuse it rather than mint a second one. */
			if( pOwn != 0 && pOwn->href != 0
			 && !(pOwn->prefix != 0
			   && xmlStrEqual(pOwn->prefix,(const xmlChar *)"xml")) ){
				if( DomNsSaveElemBinding(pCur,pStop,pOwn,ppFix,piGen) ){
					return -1;
				}
			}else if( pOwn == 0 ){
				/* The other face of the same question, and the one a WHOLE
				 * document asks too: an element in NO namespace under bytes
				 * whose default binding is somebody else's is read back INTO
				 * that namespace unless the declaration is cancelled here.
				 * php writes `xmlns=""` for it -- which is exactly what a
				 * parsed one already carries on its own nsDef, so the two
				 * arrive at the same bytes from opposite directions. */
				xmlNsPtr pHave = DomNsScopePrefix(pCur,pStop,0);
				/* ...from an ANCESTOR. xmlNewNs refuses a second default only
				 * when it binds the same URI, so an element carrying a default
				 * declaration of its own -- which only a written `xmlns` can
				 * make, the parser having put the element IN it -- would take
				 * a second one beside it and go out with two. That tree is
				 * already saying two things and says them whole-document too;
				 * cancelling here would only add a third. */
				if( pHave != 0 && pHave->href != 0 && pHave->href[0] != 0
				 && DomNsScopePrefix(pCur,pCur,0) == 0 ){
					xmlNsPtr pMint = xmlNewNs(pCur,(const xmlChar *)"",0);
					if( pMint != 0 ){
						DomNsMarkMinted(pMint);
						if( DomNsFixRecord(ppFix,0,0,pCur,pMint) ){
							return -1;
						}
					}
				}
			}
			for( pAttr = pCur->properties ; pAttr ; pAttr = pAttr->next ){
				xmlNsPtr pNs = pAttr->ns, pUse, pMint = 0;
				if( pNs == 0 || pNs->href == 0
				 || xmlStrEqual(pNs->href,(const xmlChar *)DOM_XMLNS_NS_URI) ){
					/* ...and an attribute IN the xmlns namespace (one the
					 * HTML parser kept as an attribute) is bound by name,
					 * as `xml:` is: written `xmlns:<local>` or `xmlns` */
					continue;
				}
				if( pNs->prefix != 0 ){
					/* libxml writes pNs->prefix; when that prefix already binds
					 * this URI here the bytes are right as they stand. The `xml`
					 * prefix is bound everywhere and declared nowhere. */
					xmlNsPtr pHave = DomNsScopePrefix(pCur,pStop,pNs->prefix);
					if( pHave != 0 && xmlStrEqual(pHave->href,pNs->href) ){
						/* ...pointed at for the bytes, as the element is */
						if( pHave != pNs ){
							if( DomNsFixRecord(ppFix,pAttr,pNs,pCur,0) ){
								return -1;
							}
							pAttr->ns = pHave;
						}
						continue;
					}
					if( xmlStrEqual(pNs->prefix,(const xmlChar *)"xml") ){
						continue;
					}
				}
				pUse = DomNsScopeHref(pCur,pStop,pNs->href);
				if( pUse != 0 && DomNsScopePrefix(pCur,pStop,pUse->prefix) != pUse ){
					/* that prefix is re-bound nearer -- on this very element,
					 * by its own name's binding -- so it no longer names the
					 * URI here: php's map skips it as a local conflict */
					pUse = DomNsScopeHrefLive(pCur,pStop,pNs->href);
				}
				if( pUse == 0 ){
					if( pNs->prefix != 0 ){
						/* Refused only by a declaration on THIS element, which
						 * is the collision php spells `ns1` for. */
						pMint = xmlNewNs(pCur,pNs->href,pNs->prefix);
					}
					while( pMint == 0 && *piGen < 1000000 ){
						char zGen[32];
						SyBufferFormat(zGen,sizeof(zGen),"ns%d",*piGen);
						(*piGen)++;
						pMint = xmlNewNs(pCur,pNs->href,(const xmlChar *)zGen);
					}
					if( pMint == 0 ){
						return -1;
					}
					pMint->_private = (void *)&DomNsAttrMintTag;
					pUse = pMint;
				}
				if( DomNsFixRecord(ppFix,pAttr,pNs,pCur,pMint) ){
					return -1;
				}
				pAttr->ns = pUse;
			}
		}
		/* Iterative: a document deep enough to matter must not cost stack. And
		 * an entity reference is a LEAF here, for the reason DomWalkNext states:
		 * its `children` is the declaration in the DTD, so descending leaves the
		 * subtree and rings for ever. Nothing is lost by stopping -- the
		 * replacement content carries no binding of this tree's, and the
		 * serializer writes the reference by name rather than its content. */
		if( pCur->children && pCur->type != XML_ENTITY_REF_NODE ){
			pCur = pCur->children;
			continue;
		}
		while( pCur != pRoot && pCur->next == 0 ){
			pCur = pCur->parent;
		}
		if( pCur == pRoot ){
			break;
		}
		pCur = pCur->next;
	}
	return 0;
}
/* Put every attribute back on the binding it was made with and drop the
 * declarations minted for the bytes -- retargets first, so nothing points at a
 * declaration by the time it is freed. */
static void DomNsSaveRestore(dom_ns_fix *pFix)
{
	dom_ns_fix *pRec;
	for( pRec = pFix ; pRec ; pRec = pRec->pNext ){
		if( pRec->pAttr ){
			pRec->pAttr->ns = pRec->pOld;
		}
		if( pRec->pRet ){
			pRec->pRet->ns = pRec->pRetOld;
		}
	}
	/* the declarations set aside go back where they stood, before any mint is
	 * unlinked (the list is newest-first, so later asides come back first) */
	for( pRec = pFix ; pRec ; pRec = pRec->pNext ){
		if( pRec->pAside ){
			if( pRec->pAsideAfter ){
				pRec->pAside->next = pRec->pAsideAfter->next;
				pRec->pAsideAfter->next = pRec->pAside;
			}else{
				pRec->pAside->next = pRec->pRet->nsDef;
				pRec->pRet->nsDef = pRec->pAside;
			}
		}
	}
	while( pFix ){
		dom_ns_fix *pNext = pFix->pNext;
		if( pFix->pMint ){
			xmlNsPtr *ppNs = &pFix->pElem->nsDef;
			while( *ppNs ){
				if( *ppNs == pFix->pMint ){
					*ppNs = pFix->pMint->next;
					xmlFreeNs(pFix->pMint);
					break;
				}
				ppNs = &(*ppNs)->next;
			}
		}
		xmlFree(pFix);
		pFix = pNext;
	}
}
/*
 * php 8.4's namespaced tree does not hand its tree to libxml's saver the way the
 * 2004 tree does: it walks the W3C XML serialization algorithm itself. Every
 * node type below is written here rather than by libxml, and the bytes differ
 * from libxml's on three rows.
 *
 * An EMPTY ELEMENT is the first, and it is three answers rather than one. An
 * element in the XHTML namespace with no children whose local name is one of
 * the nineteen VOID names writes `<br />` -- a space before the slash, which
 * libxml never writes -- while one whose name is not void writes a real end tag,
 * `<div></div>`. An element in any OTHER namespace, or in none, keeps libxml's
 * `<path/>`. `LIBXML_NOEMPTYTAG` overrides all three and writes the end tag
 * everywhere, void names included. The void list is NOT the HTML serializer's:
 * it is those eighteen names plus `menuitem`, which php carries here and not
 * there, so the two tables stay apart (azDomHtmlVoid is the other one).
 *
 * A TEXT node is the second: it escapes `&`, `<` and `>` and NOTHING else, so a
 * carriage return in text goes out as the raw byte where libxml spells it
 * `&#13;`. An ATTRIBUTE VALUE is the other face of that question and keeps all
 * three as numeric references, so the two tables differ by exactly the rows a
 * value must not lose to attribute-value normalisation.
 *
 * An ATTRIBUTE handed in on its own is the third. libxml only ever writes an
 * attribute from inside a start tag, so its dump carries the separating space
 * that belongs to the tag -- `saveXML($attr)` on the 2004 tree really does
 * answer ` y="2"`, and that stays. php's own writer starts at the name, takes
 * the prefix from the attribute's BINDING rather than from its spelling,
 * declares nothing (an attribute whose prefix only the document parks still
 * comes out bare), and escapes `>` alongside `&`, `<` and `"` -- which libxml
 * does not do in an attribute. An entity reference inside the value is written
 * back as the reference.
 *
 * Everything the algorithm does NOT name is still libxml's: a DOCTYPE and the
 * declaration nodes inside one go out through the save context, and a DOCTYPE
 * gains a newline of its own behind it. The DECLARATION is libxml's too -- it is
 * got by emptying the document's child list and asking the document saver for
 * what is left, which is the declaration and the newline behind it. Only the
 * joins between the children are php's, and libxml's own joins are why the two
 * disagree on every document with a prolog PI or a trailing comment.
 *
 * Both writers therefore share one sink, and each flushes before the other
 * writes so the bytes keep their order. The sink carries the document's
 * ENCODER: a node's dump goes out in the document's declared encoding here, not
 * in UTF-8, which is the one place this tree differs from the 2004 one -- there
 * a node's dump really is UTF-8 whatever the document declares.
 */
/* The nineteen HTML elements this writer opens and never closes. */
static const char *azDomXmlVoid[] = {
	"area","base","basefont","bgsound","br","col","embed","frame","hr","img",
	"input","keygen","link","menuitem","meta","param","source","track","wbr"
};
static int DomHtmlNameIn(const char **apList,int nList,const xmlChar *zName);
static int DomModernPutRaw(xmlOutputBufferPtr pOut,const char *zIn,int nIn)
{
	return (nIn > 0 && xmlOutputBufferWrite(pOut,nIn,zIn) < 0) ? -1 : 0;
}
static int DomModernPut(xmlOutputBufferPtr pOut,const xmlChar *zIn)
{
	return DomModernPutRaw(pOut,(const char *)zIn,zIn ? xmlStrlen(zIn) : 0);
}
/* The two escape tables. `bAttr` picks: a value spells a tab, a newline and a
 * carriage return as numeric references and escapes the quote, where TEXT keeps
 * all four bytes and escapes `&`, `<` and `>` alone. */
static int DomModernPutEscaped(xmlOutputBufferPtr pOut,const xmlChar *zIn,int bAttr)
{
	const char *zRun = (const char *)zIn,*zCur = zRun;
	if( zIn == 0 ){
		return 0;
	}
	for( ; zCur[0] != 0 ; zCur++ ){
		const char *zRep;
		switch( zCur[0] ){
			case '&':  zRep = "&amp;";  break;
			case '<':  zRep = "&lt;";   break;
			case '>':  zRep = "&gt;";   break;
			case '"':  zRep = "&quot;"; break;
			case '\t': zRep = "&#9;";   break;
			case '\n': zRep = "&#10;";  break;
			case '\r': zRep = "&#13;";  break;
			default:   continue;
		}
		if( !bAttr && zCur[0] != '&' && zCur[0] != '<' && zCur[0] != '>' ){
			continue;
		}
		if( DomModernPutRaw(pOut,zRun,(int)(zCur - zRun))
		 || DomModernPut(pOut,(const xmlChar *)zRep) ){
			return -1;
		}
		zRun = zCur + 1;
	}
	return DomModernPutRaw(pOut,zRun,(int)(zCur - zRun));
}
static int DomModernPutAttrText(xmlOutputBufferPtr pOut,const xmlChar *zIn)
{
	return DomModernPutEscaped(pOut,zIn,1);
}
static int DomModernPutText(xmlOutputBufferPtr pOut,const xmlChar *zIn)
{
	return DomModernPutEscaped(pOut,zIn,0);
}
static int DomModernDumpAttr(xmlOutputBufferPtr pOut,xmlAttrPtr pAttr)
{
	xmlNodePtr pChild;
	if( pAttr->ns && pAttr->ns->prefix
	 && (DomModernPut(pOut,pAttr->ns->prefix)
	  || DomModernPut(pOut,(const xmlChar *)":")) ){
		return -1;
	}
	if( DomModernPut(pOut,pAttr->name)
	 || DomModernPut(pOut,(const xmlChar *)"=\"") ){
		return -1;
	}
	for( pChild = pAttr->children ; pChild ; pChild = pChild->next ){
		if( pChild->type == XML_TEXT_NODE ){
			if( DomModernPutAttrText(pOut,pChild->content) ){
				return -1;
			}
		}else if( pChild->type == XML_ENTITY_REF_NODE ){
			if( DomModernPut(pOut,(const xmlChar *)"&")
			 || DomModernPutAttrText(pOut,pChild->name)
			 || DomModernPut(pOut,(const xmlChar *)";") ){
				return -1;
			}
		}
	}
	return DomModernPut(pOut,(const xmlChar *)"\"");
}
/*
 * The walk itself. `pOut` is where its own bytes go and `pSave` is libxml's
 * writer over the very same buffer, so each is flushed before the other writes.
 */
typedef struct dom_xml_ser dom_xml_ser;
struct dom_xml_ser {
	xmlOutputBufferPtr pOut;   /* this writer's sink, carrying the encoder */
	xmlSaveCtxtPtr pSave;      /* libxml's, for the declaration and a DOCTYPE */
	int bNoEmpty;              /* LIBXML_NOEMPTYTAG: an end tag everywhere */
	xmlNodePtr pRoot;          /* the node being dumped: php's prefix map starts here */
};
static int DomXmlSerNode(dom_xml_ser *p,xmlNodePtr pNode,int iIndent);
/* An element is laid out over lines only when every one of its children is an
 * element -- one text, CDATA or entity-reference child and the whole content
 * goes out on one line, because indenting it would change what it says. */
static int DomXmlShouldFormat(xmlNodePtr pElem)
{
	xmlNodePtr pKid;
	for( pKid = pElem->children ; pKid ; pKid = pKid->next ){
		if( pKid->type == XML_TEXT_NODE
		 || pKid->type == XML_ENTITY_REF_NODE
		 || pKid->type == XML_CDATA_SECTION_NODE ){
			return 0;
		}
	}
	return 1;
}
static int DomXmlIndent(xmlOutputBufferPtr pOut,int iIndent)
{
	int i;
	if( DomModernPut(pOut,(const xmlChar *)"\n") ){
		return -1;
	}
	for( i = 0 ; i < iIndent ; ++i ){
		if( DomModernPut(pOut,(const xmlChar *)"  ") ){
			return -1;
		}
	}
	return 0;
}
/* The name an element prints under. Every prefix the bytes name is one the
 * reconcile pass has already declared, so this is the spelling and nothing
 * more. */
static int DomXmlQName(xmlOutputBufferPtr pOut,xmlNsPtr pNs,const xmlChar *zName)
{
	if( pNs && pNs->prefix
	 && (DomModernPut(pOut,pNs->prefix)
	  || DomModernPut(pOut,(const xmlChar *)":")) ){
		return -1;
	}
	return DomModernPut(pOut,zName);
}
/*
 * One declaration, unless php's prefix map already holds it. That map is built
 * down from the node being dumped, one entry per prefix a namespace was
 * declared under -- with no notion of shadowing -- so a PREFIXED declaration
 * an element above makes for the same URI is "found" and this one is not
 * written, even where a declaration in between rebinds the prefix (the DOM
 * Parsing algorithm's own reading, and php's bytes). A default declaration is
 * never in that map and always goes out.
 */
static int DomXmlSerDecl(dom_xml_ser *p,xmlNodePtr pElem,xmlNsPtr pNs)
{
	if( pNs->prefix && pElem != p->pRoot ){
		xmlNodePtr pUp;
		for( pUp = pElem->parent ; pUp && pUp->type == XML_ELEMENT_NODE ; pUp = pUp->parent ){
			xmlNsPtr pHave;
			for( pHave = pUp->nsDef ; pHave ; pHave = pHave->next ){
				if( pHave->prefix && xmlStrEqual(pHave->prefix,pNs->prefix)
				 && xmlStrEqual(pHave->href,pNs->href) ){
					return 0;
				}
			}
			if( pUp == p->pRoot ){
				break;
			}
		}
	}
	if( DomModernPut(p->pOut,(const xmlChar *)" xmlns") ){
		return -1;
	}
	if( pNs->prefix
	 && (DomModernPut(p->pOut,(const xmlChar *)":")
	  || DomModernPut(p->pOut,pNs->prefix)) ){
		return -1;
	}
	return DomModernPut(p->pOut,(const xmlChar *)"=\"")
		|| DomModernPutAttrText(p->pOut,pNs->href)
		|| DomModernPut(p->pOut,(const xmlChar *)"\"") ? -1 : 0;
}
/* Is pNs the declaration of pElem's OWN binding -- the one it points at, a
 * copy the saver minted for the bytes, or the `xmlns=""` that takes an element
 * in no namespace out of an inherited default? */
static int DomXmlSerOwnDecl(xmlNodePtr pElem,xmlNsPtr pNs)
{
	if( pElem->ns == 0 ){
		return pNs->prefix == 0 && (pNs->href == 0 || pNs->href[0] == 0);
	}
	return pElem->ns == pNs
		|| (xmlStrEqual(pElem->ns->prefix,pNs->prefix)
		 && xmlStrEqual(pElem->ns->href,pNs->href));
}
/* ...or a minted one this element's attributes use, which php writes in the
 * attribute list ahead of the first of them. */
static int DomXmlSerAttrDecl(xmlNodePtr pElem,xmlNsPtr pNs)
{
	xmlAttrPtr pAttr;
	if( pNs->prefix == 0 || DomXmlSerOwnDecl(pElem,pNs)
	 || (pNs->href && xmlStrEqual(pNs->href,(const xmlChar *)DOM_XMLNS_NS_URI)) ){
		return 0;   /* (the xmlns namespace is bound by name, never declared) */
	}
	for( pAttr = pElem->properties ; pAttr ; pAttr = pAttr->next ){
		if( pAttr->ns == pNs ){
			return 1;
		}
	}
	return 0;
}
static int DomXmlSerElem(dom_xml_ser *p,xmlNodePtr pElem,int iIndent)
{
	int bFormat = iIndent >= 0 && pElem->children && DomXmlShouldFormat(pElem);
	int bSkipEnd = 0;
	xmlNodePtr pKid;
	xmlNsPtr pNs;
	xmlAttrPtr pAttr;
	if( DomModernPut(p->pOut,(const xmlChar *)"<")
	 || DomXmlQName(p->pOut,pElem->ns,pElem->name) ){
		return -1;
	}
	/* php keeps declarations IN the attribute list, so the order is the map's:
	 * the declarations made for the element's own binding (which php writes
	 * with the element's name), then the spelt ones the map puts at its head,
	 * then each attribute followed by the ones written after it. The ones the
	 * saver minted for an attribute go out right ahead of it, below. */
	for( pNs = pElem->nsDef ; pNs ; pNs = pNs->next ){
		if( pNs->_private == (void *)&DomNsAttrMintTag || DomNsIsSpelt(pNs) ){
			continue;
		}
		/* A minted declaration is no attribute of php's: it is written only
		 * where something needs it.  The element's own binding goes here; one
		 * only this element's ATTRIBUTES use goes ahead of the first of them,
		 * below; one nothing in the subtree points at (`addChild('p:f', ..,
		 * '')` declares an empty `p`) is not written at all. */
		if( !DomXmlSerOwnDecl(pElem,pNs) ){
			if( DomXmlSerAttrDecl(pElem,pNs) || !DomNsCopyUsed(pElem,pNs) ){
				continue;
			}
		}
		if( DomXmlSerDecl(p,pElem,pNs) ){
			return -1;
		}
	}
	for( pNs = DomNsAnchoredNext(pElem,0,0) ; pNs ; pNs = DomNsAnchoredNext(pElem,0,pNs) ){
		if( DomXmlSerDecl(p,pElem,pNs) ){
			return -1;
		}
	}
	for( pAttr = pElem->properties ; pAttr ; pAttr = pAttr->next ){
		pNs = pAttr->ns;
		if( pNs && pNs->_private != (void *)&DomNsAttrMintTag && pNs->prefix
		 && !DomNsIsSpelt(pNs) && DomXmlSerAttrDecl(pElem,pNs) ){
			/* a minted declaration only attributes use: ahead of the first
			 * of them, and -- as any declaration -- not when the scope the
			 * bytes already wrote binds it the same way */
			xmlAttrPtr pPrev;
			for( pPrev = pElem->properties ; pPrev != pAttr && pPrev->ns != pNs ; pPrev = pPrev->next );
			if( pPrev == pAttr && DomXmlSerDecl(p,pElem,pNs) ){
				return -1;
			}
		}else if( pNs && pNs->_private == (void *)&DomNsAttrMintTag && pNs->prefix ){
			/* ahead of the FIRST attribute that uses it, and of no other --
			 * and only on the element it was minted on: a descendant's
			 * attribute that reuses it is in its scope already */
			xmlAttrPtr pPrev;
			xmlNsPtr pOn;
			for( pOn = pElem->nsDef ; pOn && pOn != pNs ; pOn = pOn->next );
			for( pPrev = pElem->properties ; pPrev != pAttr && pPrev->ns != pNs ; pPrev = pPrev->next );
			if( pOn && pPrev == pAttr
			 && (DomModernPut(p->pOut,(const xmlChar *)" xmlns:")
			  || DomModernPut(p->pOut,pNs->prefix)
			  || DomModernPut(p->pOut,(const xmlChar *)"=\"")
			  || DomModernPutAttrText(p->pOut,pNs->href)
			  || DomModernPut(p->pOut,(const xmlChar *)"\"")) ){
				return -1;
			}
		}
		if( DomModernPut(p->pOut,(const xmlChar *)" ")
		 || DomModernDumpAttr(p->pOut,pAttr) ){
			return -1;
		}
		for( pNs = DomNsAnchoredNext(pElem,pAttr,0) ; pNs ; pNs = DomNsAnchoredNext(pElem,pAttr,pNs) ){
			if( DomXmlSerDecl(p,pElem,pNs) ){
				return -1;
			}
		}
	}
	/* The three answers an element with no children has. A template asks this
	 * of its OWN children, not of the content it will actually write -- so a
	 * `<template>` an XML document parsed, which has children and no content
	 * fragment, takes neither the self-closing form nor its children. */
	if( pElem->children == 0 && !p->bNoEmpty ){
		if( !DomNodeIsHtmlNs(pElem) ){
			if( DomModernPut(p->pOut,(const xmlChar *)"/") ){
				return -1;
			}
			bSkipEnd = 1;
		}else if( DomHtmlNameIn(azDomXmlVoid,SX_ARRAYSIZE(azDomXmlVoid),pElem->name) ){
			if( DomModernPut(p->pOut,(const xmlChar *)" /") ){
				return -1;
			}
			bSkipEnd = 1;
		}
	}
	if( DomModernPut(p->pOut,(const xmlChar *)">") ){
		return -1;
	}
	if( bSkipEnd ){
		return 0;
	}
	/* A template writes its CONTENT and never its children; one with no
	 * fragment writes nothing at all, whatever it holds. */
	pKid = pElem->children;
	if( DomIsTemplate(pElem) ){
		xmlNodePtr pFrag = DomTemplateContent(pElem);
		pKid = pFrag ? pFrag->children : 0;
	}
	for( ; pKid ; pKid = pKid->next ){
		if( bFormat && DomXmlIndent(p->pOut,iIndent + 1) ){
			return -1;
		}
		if( DomXmlSerNode(p,pKid,bFormat ? iIndent + 1 : -1) ){
			return -1;
		}
	}
	if( bFormat && DomXmlIndent(p->pOut,iIndent) ){
		return -1;
	}
	return DomModernPut(p->pOut,(const xmlChar *)"</")
		|| DomXmlQName(p->pOut,pElem->ns,pElem->name)
		|| DomModernPut(p->pOut,(const xmlChar *)">") ? -1 : 0;
}
/* A document is the declaration libxml writes for an EMPTY document -- which is
 * the declaration and nothing behind it -- and then each child, joined by
 * nothing at all. */
static int DomXmlSerDoc(dom_xml_ser *p,xmlDocPtr pDoc,int iIndent)
{
	xmlNodePtr pKid = pDoc->children;
	int rc;
	pDoc->children = 0;
	rc = (xmlOutputBufferFlush(p->pOut) < 0
	   || xmlSaveDoc(p->pSave,pDoc) < 0
	   || xmlSaveFlush(p->pSave) < 0) ? -1 : 0;
	pDoc->children = pKid;
	for( ; rc == 0 && pKid ; pKid = pKid->next ){
		rc = DomXmlSerNode(p,pKid,iIndent);
	}
	return rc;
}
static int DomXmlSerNode(dom_xml_ser *p,xmlNodePtr pNode,int iIndent)
{
	xmlNodePtr pKid;
	switch( pNode->type ){
	case XML_ELEMENT_NODE:
		return DomXmlSerElem(p,pNode,iIndent);
	case XML_DOCUMENT_NODE:
	case XML_HTML_DOCUMENT_NODE:
		return DomXmlSerDoc(p,(xmlDocPtr)pNode,iIndent);
	case XML_DOCUMENT_FRAG_NODE:
		for( pKid = pNode->children ; pKid ; pKid = pKid->next ){
			if( DomXmlSerNode(p,pKid,iIndent) ){
				return -1;
			}
		}
		return 0;
	case XML_TEXT_NODE:
		return DomModernPutText(p->pOut,pNode->content);
	case XML_CDATA_SECTION_NODE:
		return DomModernPut(p->pOut,(const xmlChar *)"<![CDATA[")
			|| DomModernPut(p->pOut,pNode->content)
			|| DomModernPut(p->pOut,(const xmlChar *)"]]>") ? -1 : 0;
	case XML_COMMENT_NODE:
		return DomModernPut(p->pOut,(const xmlChar *)"<!--")
			|| DomModernPut(p->pOut,pNode->content)
			|| DomModernPut(p->pOut,(const xmlChar *)"-->") ? -1 : 0;
	case XML_PI_NODE:
		return DomModernPut(p->pOut,(const xmlChar *)"<?")
			|| DomModernPut(p->pOut,pNode->name)
			|| DomModernPut(p->pOut,(const xmlChar *)" ")
			|| DomModernPut(p->pOut,pNode->content)
			|| DomModernPut(p->pOut,(const xmlChar *)"?>") ? -1 : 0;
	case XML_ATTRIBUTE_NODE:
		return DomModernDumpAttr(p->pOut,(xmlAttrPtr)pNode);
	default:
		/* Everything the algorithm does not name -- a DOCTYPE, an entity
		 * reference, the declaration nodes inside a subset -- stays libxml's,
		 * and a DOCTYPE takes a newline of its own behind it. */
		if( xmlOutputBufferFlush(p->pOut) < 0
		 || xmlSaveTree(p->pSave,pNode) < 0
		 || xmlSaveFlush(p->pSave) < 0 ){
			return -1;
		}
		if( pNode->type == XML_DTD_NODE ){
			return DomModernPut(p->pOut,(const xmlChar *)"\n");
		}
		return 0;
	}
}
/* The sink both writers share: the caller's buffer, wearing the encoder the
 * document's declaration names. */
static xmlOutputBufferPtr DomModernOutBuf(xmlBufferPtr pBuf,const char *zEnc)
{
	xmlCharEncodingHandlerPtr pEnc = zEnc ? xmlFindCharEncodingHandler(zEnc) : 0;
	xmlOutputBufferPtr pOut = xmlOutputBufferCreateBuffer(pBuf,pEnc);
	if( pOut == 0 && pEnc ){
		xmlCharEncCloseFunc(pEnc);
	}
	return pOut;
}
/*
 * saveXML($doc) on the 2004 tree -- the document named as the node to dump --
 * is php's NODE path, not saveXML()'s: xmlNodeDumpOutput() over a buffer with
 * no encoder, told the document's encoding. So the declaration always names
 * one (the document's, else UTF-8), the bytes stay UTF-8 whatever it names,
 * and LIBXML_NOXMLDECL, a save-context option that call has no slot for, is
 * ignored. LIBXML_NOEMPTYTAG reaches it the way php hands it over: through
 * libxml's thread-local switch, which libxml 2.12+ marks deprecated.
 */
static int DomDumpDocAsNode(xmlBufferPtr pBuf,xmlDocPtr pDoc,int bFormat,int iOpts)
{
	xmlOutputBufferPtr pOut = xmlOutputBufferCreateBuffer(pBuf,0);
	int bOldNoEmpty;
	if( pOut == 0 ){
		return -1;
	}
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable:4996)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
	bOldNoEmpty = xmlSaveNoEmptyTags;
	xmlSaveNoEmptyTags = (iOpts & DOM_SAVE_NOEMPTYTAG) ? 1 : 0;
	xmlNodeDumpOutput(pOut,pDoc,(xmlNodePtr)pDoc,0,bFormat,(const char *)pDoc->encoding);
	xmlSaveNoEmptyTags = bOldNoEmpty;
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
	return xmlOutputBufferClose(pOut) < 0 ? -1 : 0;
}
static int DomDumpTreeRaw(xmlDocPtr pDoc,xmlNodePtr pNode,int bFormat,int iOpts,int bModern,
	const char *zForce,xmlChar **pzOut)
{
	xmlBufferPtr pBuf = xmlBufferCreate();
	xmlSaveCtxtPtr pSave;
	dom_ns_fix *pFix = 0;
	const char *zEnc;
	int nOut = 0;
	*pzOut = 0;
	if( pBuf == 0 ){
		return -1;
	}
	if( bModern && pNode && pNode->type == XML_ATTRIBUTE_NODE ){
		/* Ahead of the namespace reconcile, which has nothing to fix here: the
		 * bytes declare no binding at all. The reconcile is also what must not
		 * see an attribute -- its walk would step through the SIBLING
		 * attributes of the one asked for. */
		xmlOutputBufferPtr pOut = DomModernOutBuf(pBuf,
			zForce ? zForce : (const char *)pDoc->encoding);
		if( pOut == 0 ){
			xmlBufferFree(pBuf);
			return -1;
		}
		nOut = DomModernDumpAttr(pOut,(xmlAttrPtr)pNode);
		if( xmlOutputBufferClose(pOut) < 0 || nOut ){
			xmlBufferFree(pBuf);
			return -1;
		}
		nOut = (int)xmlBufferLength(pBuf);
		*pzOut = xmlStrndup(xmlBufferContent(pBuf),nOut);
		xmlBufferFree(pBuf);
		return *pzOut ? nOut : -1;
	}
	if( !bModern && pNode == (xmlNodePtr)pDoc ){
		if( DomDumpDocAsNode(pBuf,pDoc,bFormat,iOpts) ){
			xmlBufferFree(pBuf);
			return -1;
		}
		nOut = (int)xmlBufferLength(pBuf);
		*pzOut = xmlStrndup(xmlBufferContent(pBuf),nOut);
		xmlBufferFree(pBuf);
		return *pzOut ? nOut : -1;
	}
	if( bModern ){
		/* A document's children are each their own scope root; a node dump is
		 * scoped to the node, which is what makes those two disagree. */
		xmlNodePtr pTop = pNode ? pNode : (xmlNodePtr)pDoc->children;
		int iGen = 1;
		for( ; pTop ; pTop = pNode ? 0 : pTop->next ){
			if( DomNsSaveReconcile(pTop,pNode,&pFix,&iGen) ){
				DomNsSaveRestore(pFix);
				xmlBufferFree(pBuf);
				return -1;
			}
		}
	}
	/* On the 2004 tree a NODE's dump is UTF-8 whatever the document declares,
	 * and naming that encoding is also what keeps libxml from ESCAPING every
	 * non-ASCII character (its no-encoding path writes `&#xE9;`, which is right
	 * for a document that declares nothing and wrong for a node). php 8.4's
	 * tree asks the same question once for both: a node's dump and its
	 * document's go out in the encoding the document declares. */
	zEnc = zForce ? zForce
		: (bModern || pNode == 0) ? (const char *)pDoc->encoding : "UTF-8";
	pSave = xmlSaveToBuffer(pBuf,zEnc,DomSaveFlags(bFormat,iOpts,pNode == 0));
	if( pSave == 0 ){
		xmlBufferFree(pBuf);
		DomNsSaveRestore(pFix);
		return -1;
	}
	if( bModern ){
		/* php's own walk, with libxml's writer beside it over the same buffer
		 * for the declaration and for a DOCTYPE. */
		dom_xml_ser sSer;
		sSer.pRoot = pNode ? pNode : (xmlNodePtr)pDoc;
		sSer.pOut = DomModernOutBuf(pBuf,zEnc);
		sSer.pSave = pSave;
		sSer.bNoEmpty = (iOpts & DOM_SAVE_NOEMPTYTAG) != 0;
		if( sSer.pOut == 0 ){
			nOut = -1;
		}else{
			if( DomXmlSerNode(&sSer,pNode ? pNode : (xmlNodePtr)pDoc,
					bFormat ? 0 : -1) ){
				nOut = -1;
			}
			if( xmlOutputBufferClose(sSer.pOut) < 0 ){
				nOut = -1;
			}
		}
	}else if( pNode ){
		if( xmlSaveTree(pSave,pNode) < 0 ){
			nOut = -1;
		}
	}else if( xmlSaveDoc(pSave,pDoc) < 0 ){
		nOut = -1;
	}
	if( xmlSaveClose(pSave) < 0 ){
		nOut = -1;
	}
	if( nOut == 0 ){
		nOut = (int)xmlBufferLength(pBuf);
		*pzOut = xmlStrndup(xmlBufferContent(pBuf),nOut);
		if( *pzOut == 0 ){
			nOut = -1;
		}
	}
	DomNsSaveRestore(pFix);
	xmlBufferFree(pBuf);
	return nOut;
}
/*
 * DOMDocument::saveXML(?DOMNode $node = null, int $options = 0): string|false
 *
 * php 8.4's namespaced document declares this one AGAIN under its own name
 * rather than inheriting it, so the bytes are shared and only the name a
 * libxml diagnostic carries is per-class; `zWho` is that name.
 */
/* The one door every XML dump goes through, and where a `<template>`'s CONTENT
 * is put in front of LIBXML's writer -- php writes the fragment there and
 * writes nothing for a template that has none, children or no children. The
 * park is undone before the bytes are handed back, so nothing the program can
 * observe moved. php 8.4's own walk needs no park; it reads the fragment. */
static int DomDumpTree(xmlDocPtr pDoc,xmlNodePtr pNode,int bFormat,int iOpts,int bModern,
	const char *zForce,xmlChar **pzOut)
{
	dom_tpl_swap sSwap;
	int nOut;
	sSwap.aPark = 0;
	sSwap.nPark = sSwap.nAlloc = sSwap.bFail = 0;
	if( !bModern ){
		/* php 8.4's walk asks a template for its content itself, and asks its
		 * emptiness of the children it is NOT going to write; parking the
		 * content on the element first would answer both questions with the
		 * same list and lose that. */
		DomTemplateParkIn(&sSwap,pNode ? pNode : (xmlNodePtr)pDoc);
	}
	nOut = DomDumpTreeRaw(pDoc,pNode,bFormat,iOpts,bModern,zForce,pzOut);
	DomTemplateParkOut(&sSwap);
	return nOut;
}
static int DomSaveXml(ph7_context *pCtx,int nArg,ph7_value **apArg,const char *zWho)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	phl_domnode *pDocNd = DomThisNode(pCtx);
	phl_domnode *pTgt = (nArg > 0 && !ph7_value_is_null(apArg[0])) ? DomObjArg(apArg[0]) : 0;
	int bFormat = DomDocFlag(pThis,DOM_F_FORMAT_OUTPUT);
	int iOpts = nArg > 1 ? ph7_value_to_int(apArg[1]) : 0;
	int bWhole, bModern;
	xmlChar *zOut = 0;
	int nOut;
	sxu32 nMark;
	if( pDocNd == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pTgt && pTgt->pNode
	 && ((xmlNodePtr)pTgt->pNode)->doc != (xmlDocPtr)pDocNd->pNode ){
		/* Another document's node -- or a constructed one that belongs to none
		 * yet -- is not this document's to serialize. */
		return DomThrow(pCtx,DOM_ERR_WRONG_DOC);
	}
	bWhole = pTgt == 0 || pTgt->pNode == pDocNd->pNode;
	bModern = DomDocFlag(pThis,DOM_F_MODERN);
	if( pTgt && bWhole ){
		/* The document passed as the node is php's node path, which takes no
		 * save options: php 8.4's tree then writes what saveXml() writes,
		 * declaration and all, and the 2004 tree has a path of its own. */
		iOpts &= ~DOM_SAVE_NOXMLDECL;
	}
	nMark = PH7_LibxmlCaptureBegin(pVm);
	nOut = DomDumpTree((xmlDocPtr)pDocNd->pNode,
		(bWhole && (pTgt == 0 || bModern)) ? 0 : (xmlNodePtr)pTgt->pNode,
		bFormat,iOpts,bModern,0,&zOut);
	PH7_LibxmlCaptureEnd(pVm,nMark,zWho);
	if( nOut < 0 ){
		/* php says so rather than answering an empty document: the encoding the
		 * declaration names has no converter and nothing was written. */
		if( bWhole ){
			ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Could not save document");
		}
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_string(pCtx,(const char *)zOut,nOut);
	xmlFree(zOut);
	return PH7_OK;
}
/*
 * DOMDocument::saveHTML(?DOMNode $node = null): string|false
 * DOMDocument::saveHTMLFile(string $filename): int|false
 *
 * The HTML serializer, which is a different one: a void element comes out
 * `<br>` rather than `<br/>`, a character with an HTML entity name comes out
 * under that name, and the whole document carries its DOCTYPE and no XML
 * declaration. Neither method takes save OPTIONS -- php declares one parameter
 * each -- but both read `formatOutput`, a NODE's dump included.
 *
 * A node from ANOTHER document is php's Wrong Document Error (in whichever mode
 * this document is in), which is the only refusal either one has.
 */
static int DomDumpHtml(xmlDocPtr pDoc,xmlNodePtr pNode,int bFormat,xmlChar **pzOut)
{
	xmlBufferPtr pBuf;
	xmlOutputBufferPtr pOut;
	int nOut;
	*pzOut = 0;
	if( pNode == 0 ){
		nOut = 0;
		htmlDocDumpMemoryFormat(pDoc,pzOut,&nOut,bFormat ? 1 : 0);
		return *pzOut ? nOut : -1;
	}
	pBuf = xmlBufferCreate();
	/* The buffer is the write TARGET, not the output buffer's own storage:
	 * closing the latter leaves it to us to free. */
	pOut = pBuf ? xmlOutputBufferCreateBuffer(pBuf,0) : 0;
	if( pOut == 0 ){
		if( pBuf ){
			xmlBufferFree(pBuf);
		}
		return -1;
	}
	if( pNode->type == XML_DOCUMENT_FRAG_NODE ){
		/* libxml's HTML dumper writes nothing for a fragment node itself;
		 * php dumps its children one by one, as the fragment's content. */
		xmlNodePtr pChild;
		for( pChild = pNode->children ; pChild ; pChild = pChild->next ){
			htmlNodeDumpFormatOutput(pOut,pDoc,pChild,0,bFormat ? 1 : 0);
			if( pOut->error ){
				break;
			}
		}
	}else{
		htmlNodeDumpFormatOutput(pOut,pDoc,pNode,0,bFormat ? 1 : 0);
	}
	xmlOutputBufferFlush(pOut);
	nOut = (int)xmlBufferLength(pBuf);
	*pzOut = xmlStrndup(xmlBufferContent(pBuf),nOut);
	xmlOutputBufferClose(pOut);
	xmlBufferFree(pBuf);
	return *pzOut ? nOut : -1;
}
static int DomSaveHtml(ph7_context *pCtx,int nArg,ph7_value **apArg,int bFile)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	phl_domnode *pDocNd = DomThisNode(pCtx);
	phl_domnode *pTgt = (!bFile && nArg > 0 && !ph7_value_is_null(apArg[0])) ? DomObjArg(apArg[0]) : 0;
	int bFormat = DomDocFlag(pThis,DOM_F_FORMAT_OUTPUT);
	const ph7_io_stream *pStream = 0;
	const char *zFile = "";
	int nFile = 0,nOut;
	xmlChar *zOut = 0;
	void *pHandle;
	sxu32 nMark;
	if( bFile ){
		zFile = nArg > 0 ? ph7_value_to_string(apArg[0],&nFile) : "";
		if( nFile != (int)SyStrlen(zFile) ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"DOMDocument::saveHTMLFile(): Argument #1 ($filename) must not contain any null bytes");
		}
		if( nFile < 1 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"DOMDocument::saveHTMLFile(): Argument #1 ($filename) must not be empty");
		}
	}
	if( pDocNd == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pTgt && pTgt->pShell != pDocNd->pShell ){
		return DomThrow(pCtx,DOM_ERR_WRONG_DOC);
	}
	if( bFile ){
		/* Writing to a FILE goes through libxml's file saver, which stamps the
		 * document with the encoding it is about to use: an `http-equiv`
		 * Content-Type meta appears in `<head>` -- in the DOCUMENT, not just in
		 * the output, so the next `saveHTML()` shows it too -- and it always
		 * says UTF-8, whatever the document's own encoding is. php inherits
		 * that; the string saver READS the same meta and adds none. */
		htmlSetMetaEncoding((xmlDocPtr)pDocNd->pNode,(const xmlChar *)"UTF-8");
	}
	nMark = PH7_LibxmlCaptureBegin(pVm);
	nOut = DomDumpHtml((xmlDocPtr)pDocNd->pNode,
		(pTgt && pTgt->pNode != pDocNd->pNode) ? (xmlNodePtr)pTgt->pNode : 0,bFormat,&zOut);
	PH7_LibxmlDropErrors(pVm,nMark);
	if( nOut < 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( !bFile ){
		ph7_result_string(pCtx,(const char *)zOut,nOut);
		xmlFree(zOut);
		return PH7_OK;
	}
	pStream = PH7_VmGetStreamDevice(pVm,&zFile,nFile);
	pHandle = (pStream && pStream->xWrite) ? PH7_StreamOpenHandle(pVm,pStream,zFile,
		PH7_IO_OPEN_WRONLY|PH7_IO_OPEN_CREATE|PH7_IO_OPEN_TRUNC,FALSE,0,FALSE,0,
		ph7_function_name(pCtx)) : 0;
	if( pHandle == 0 ){
		xmlFree(zOut);
		VfsThrowOpenWarning(pCtx,zFile);
		/* php answers the bytes it WROTE, which is none of them -- not false. */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	if( nOut > 0 && pStream->xWrite(pHandle,(const void *)zOut,nOut) < 0 ){
		nOut = 0;
	}
	PH7_StreamCloseHandle(pStream,pHandle);
	xmlFree(zOut);
	ph7_result_int(pCtx,nOut);
	return PH7_OK;
}
DOM_METHOD(vm_builtin_DOMDocument_saveHTML)
{
	return DomSaveHtml(pCtx,nArg,apArg,FALSE);
}
DOM_METHOD(vm_builtin_DOMDocument_saveHTMLFile)
{
	return DomSaveHtml(pCtx,nArg,apArg,TRUE);
}
/*
 * DOMDocument::save(string $filename, int $options = 0): int|false
 *
 * saveXML's bytes written to a file, and the COUNT of them rather than the
 * bytes -- through the stream layer, which is where php's
 * `save(<path>): Failed to open stream: <reason>` comes from. Two rules only a
 * differential decides: `LIBXML_NOXMLDECL` does NOT reach this one (php reads
 * it in saveXML only, so a saved document always carries its declaration),
 * and a document whose declared encoding has no converter is a silent `false`
 * here where saveXML says "Could not save document".
 */
static int DomSaveXmlFile(ph7_context *pCtx,int nArg,ph7_value **apArg,const char *zWho)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	phl_domnode *pDocNd = DomThisNode(pCtx);
	const ph7_io_stream *pStream;
	const char *zFile;
	int nFile = 0;
	int iOpts = nArg > 1 ? ph7_value_to_int(apArg[1]) : 0;
	int bFormat = DomDocFlag(pThis,DOM_F_FORMAT_OUTPUT);
	int nOut;
	xmlChar *zOut = 0;
	void *pHandle;
	sxu32 nMark;
	zFile = nArg > 0 ? ph7_value_to_string(apArg[0],&nFile) : "";
	if( nFile != (int)SyStrlen(zFile) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #1 ($filename) must not contain any null bytes",zWho);
	}
	if( nFile < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #1 ($filename) must not be empty",zWho);
	}
	if( pDocNd == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	nMark = PH7_LibxmlCaptureBegin(pVm);
	nOut = DomDumpTree((xmlDocPtr)pDocNd->pNode,0,bFormat,iOpts & ~DOM_SAVE_NOXMLDECL,
		DomDocFlag(pThis,DOM_F_MODERN),0,&zOut);
	/* php reports this failure through the return value alone. */
	PH7_LibxmlDropErrors(pVm,nMark);
	if( nOut < 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pStream = PH7_VmGetStreamDevice(pVm,&zFile,nFile);
	pHandle = (pStream && pStream->xWrite) ? PH7_StreamOpenHandle(pVm,pStream,zFile,
		PH7_IO_OPEN_WRONLY|PH7_IO_OPEN_CREATE|PH7_IO_OPEN_TRUNC,FALSE,0,FALSE,0,
		ph7_function_name(pCtx)) : 0;
	if( pHandle == 0 ){
		xmlFree(zOut);
		VfsThrowOpenWarning(pCtx,zFile);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nOut > 0 && pStream->xWrite(pHandle,(const void *)zOut,nOut) < 0 ){
		nOut = -1;
	}
	PH7_StreamCloseHandle(pStream,pHandle);
	xmlFree(zOut);
	if( nOut < 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_int(pCtx,nOut);
	return PH7_OK;
}
DOM_METHOD(vm_builtin_DOMDocument_saveXML)
{
	return DomSaveXml(pCtx,nArg,apArg,"DOMDocument::saveXML");
}
DOM_METHOD(vm_builtin_DOMDocument_save)
{
	return DomSaveXmlFile(pCtx,nArg,apArg,"DOMDocument::save");
}
/* And php 8.4's pair, whose file writer takes the option word the 2004 one
 * takes and drops `LIBXML_NOXMLDECL` from it for the same reason: the option
 * is read on the way to a string only, so a saved document always carries its
 * declaration. */
DOM_METHOD(vm_builtin_DomXMLDocument_saveXml)
{
	return DomSaveXml(pCtx,nArg,apArg,"Dom\\XMLDocument::saveXml");
}
DOM_METHOD(vm_builtin_DomXMLDocument_saveXmlFile)
{
	return DomSaveXmlFile(pCtx,nArg,apArg,"Dom\\XMLDocument::saveXmlFile");
}
/*
 * The four DOMDocument::create* methods, which differ only in the node kind
 * they ask libxml for. Fresh nodes start as orphans, so a node that is created
 * and never appended is still freed with its document.
 */
static int DomDocCreate(ph7_context *pCtx,int iKind,const char *zName,const char *zVal,int nVal)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_domnode *pDocNd = DomThisNode(pCtx);
	xmlDocPtr pDoc;
	xmlNodePtr pNode = 0;
	sxu32 nMark;
	if( pDocNd == 0 ){
		return DomThrow(pCtx,DOM_ERR_INVALID_CHAR);
	}
	pDoc = (xmlDocPtr)pDocNd->pNode;
	nMark = PH7_LibxmlCaptureBegin(pVm);
	switch( iKind ){
	case XML_ELEMENT_NODE:
		/* An HTML document's factory folds the name DOWN before it makes
		 * anything, so `createElement('P')` is a `p` whose tagName reads back
		 * as `P`. The whole string folds -- the name is never split on a colon
		 * here (see below) -- and `createElementNS` folds nothing. */
		if( DomDocFlag(PH7_ContextThis(pCtx),DOM_F_HTML) ){
			char *zFold = DomAsciiFold(pCtx,zName,0);
			if( zFold ){
				zName = zFold;
			}
		}
		if( xmlValidateName((const xmlChar *)zName,0) != 0 ){
			break; /* Invalid Character Error */
		}
		/* php passes the value through xmlNewDocNode, which entity-parses
		 * it (quirk preserved: bad entities warn and drop the content). */
		pNode = xmlNewDocNode(pDoc,0,(const xmlChar *)zName,nVal ? (const xmlChar *)zVal : 0);
		/* An HTML document's factory mints IN THE HTML NAMESPACE -- the one
		 * document kind whose no-namespace factory has a namespace. It is what
		 * makes a MADE element the same class as a PARSED one there
		 * (`Dom\HTMLElement`, not `Dom\Element`), and what lets the element be
		 * handed back to a door that demands that class. The name is never
		 * split on a colon for this: `createElement('x:y')` is an element
		 * literally called `x:y` in the HTML namespace, not a prefix binding.
		 * `Dom\XMLDocument` and the 2004 document mint no namespace at all. */
		if( pNode && DomDocFlag(PH7_ContextThis(pCtx),DOM_F_HTML) ){
			xmlSetNs(pNode,DomNsForCreateModern(pNode,DOM_XHTML_NS,0));
		}
		break;
	case XML_TEXT_NODE:
		pNode = xmlNewDocText(pDoc,(const xmlChar *)zVal);
		break;
	case XML_CDATA_SECTION_NODE:
		pNode = xmlNewCDataBlock(pDoc,(const xmlChar *)zVal,nVal);
		break;
	case XML_COMMENT_NODE:
		pNode = xmlNewDocComment(pDoc,(const xmlChar *)zVal);
		break;
	case XML_PI_NODE:
		/* php validates the TARGET the same way it validates an element name,
		 * so `createProcessingInstruction('a b')` is Invalid Character Error
		 * rather than a document that will not parse back. */
		if( xmlValidateName((const xmlChar *)zName,0) != 0 ){
			break;
		}
		/* An ABSENT data argument stays a NULL content pointer, matching php's
		 * node state: `<?bare?>` serializes with no separator space,
		 * `nodeValue` reads null -- and `data` reads "", because THAT getter
		 * coerces. An argument that was PASSED and is empty is a different
		 * node: php gives it an empty content string, `nodeValue` reads "" and
		 * the serializer writes the separator space (`<?bare ?>`). nVal is
		 * negative for the absent one; a length alone cannot tell them apart,
		 * and conflating them is what php's namespaced factory would have
		 * inherited on every call, its `$data` being required there. */
		pNode = xmlNewDocPI(pDoc,(const xmlChar *)zName,nVal >= 0 ? (const xmlChar *)zVal : 0);
		break;
	case XML_ENTITY_REF_NODE:
		if( xmlValidateName((const xmlChar *)zName,0) != 0 ){
			break;
		}
		pNode = xmlNewReference(pDoc,(const xmlChar *)zName);
		break;
	case XML_DOCUMENT_FRAG_NODE:
		pNode = xmlNewDocFragment(pDoc);
		break;
	}
	PH7_LibxmlCaptureEnd(pVm,nMark,
		iKind == XML_ELEMENT_NODE ? "DOMDocument::createElement" : "DOMDocument::createNode");
	if( pNode == 0 ){
		if( iKind == XML_ELEMENT_NODE || iKind == XML_PI_NODE || iKind == XML_ENTITY_REF_NODE ){
			/* The three factories that take a NAME are the three that can be
			 * handed one libxml refuses. */
			return DomThrow(pCtx,DOM_ERR_INVALID_CHAR);
		}
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	DomOrphanAdd(pDocNd->pShell,pNode);
	return DomResultNodeOf(pCtx,pDocNd,pNode);
}
/* DOMDocument::createElement(string $localName, string $value = ''): DOMElement */
DOM_METHOD(vm_builtin_DOMDocument_createElement)
{
	int nVal = 0;
	const char *zName = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	const char *zVal = nArg > 1 ? ph7_value_to_string(apArg[1],&nVal) : "";
	return DomDocCreate(pCtx,XML_ELEMENT_NODE,zName,zVal,nVal);
}
/*
 * DOMDocument::createElementNS(?string $namespace, string $qualifiedName,
 *                              string $value = '')
 *
 * The only way to build a namespaced ELEMENT -- until this existed a program
 * could read a namespaced document and not write one, and `Call to undefined
 * method` was the answer to the first line of every modern DOM example.
 *
 * php's rules, measured:
 *
 *   * A NULL namespace is a plain element; an EMPTY-STRING one is not the same
 *     thing, it declares `xmlns=""` on the element and answers `''` for
 *     namespaceURI. Either with a PREFIXED name is a Namespace Error, since a
 *     prefix names a namespace.
 *   * On the 2004 door the declaration lands on the NEW element, always: a
 *     fresh node has no parent, so nothing the document declares elsewhere is
 *     in scope yet. What the document already makes is settled later, when the
 *     element is linked in and the redundant declaration is stripped
 *     (DomNsOnInsertEx). The namespaced one settles nothing later and declares
 *     no default at all (DomNsForCreateModern).
 *   * The $value is not text -- php hands it to libxml, which entity-parses it,
 *     so `&amp;` becomes `&`, an undefined entity is a warning and `<` is
 *     escaped. The same quirk createElement already carries.
 */
DOM_METHOD(vm_builtin_DOMDocument_createElementNS)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_domnode *pDocNd = DomThisNode(pCtx);
	const char *zUri = DomArgStrOrNull(nArg,apArg,0);
	const char *zQname = nArg > 1 ? ph7_value_to_string(apArg[1],0) : "";
	int nVal = 0;
	const char *zVal = nArg > 2 ? ph7_value_to_string(apArg[2],&nVal) : "";
	/* php 8.4's factory differs from the 2004 one twice over: a grammar failure
	 * is the Invalid Character Error rather than the Namespace Error, and an
	 * EMPTY-STRING namespace is simply no namespace. The 2004 one keeps ''
	 * apart from null -- it declares `xmlns=""` on the element and answers ''
	 * for namespaceURI -- and the namespaced one answers null for both. */
	int bModern = DomThisModern(pCtx);
	xmlNodePtr pNode;
	dom_qname sQ;
	sxu32 nMark;
	int rc;
	if( pDocNd == 0 ){
		return DomThrow(pCtx,DOM_ERR_NAMESPACE);
	}
	if( bModern && zUri != 0 && zUri[0] == 0 ){
		zUri = 0;
	}
	rc = DomQNameParse(zQname,zUri,bModern ? DOM_QN_MELEM : DOM_QN_ELEM,&sQ);
	if( rc ){
		return DomThrow(pCtx,rc);
	}
	nMark = PH7_LibxmlCaptureBegin(pVm);
	pNode = xmlNewDocNode((xmlDocPtr)pDocNd->pNode,0,sQ.zLocal,
		nVal ? (const xmlChar *)zVal : 0);
	PH7_LibxmlCaptureEnd(pVm,nMark,"DOMDocument::createElementNS");
	if( pNode == 0 ){
		DomQNameRelease(&sQ);
		return PH7_ContextMemoryError(pCtx);
	}
	if( zUri != 0 ){
		xmlNsPtr pNs = bModern ? DomNsForCreateModern(pNode,zUri,sQ.zPrefix)
		                       : DomNsForCreate(pNode,zUri,sQ.zPrefix);
		if( pNs == 0 ){
			DomQNameRelease(&sQ);
			xmlFreeNode(pNode);   /* never handed out, never an orphan */
			return DomThrow(pCtx,DOM_ERR_NAMESPACE);
		}
		xmlSetNs(pNode,pNs);
	}
	DomQNameRelease(&sQ);
	DomOrphanAdd(pDocNd->pShell,pNode);
	return DomResultNodeOf(pCtx,pDocNd,pNode);
}
/*
 * DOMDocument::importNode(DOMNode $node, bool $deep = false): DOMNode|false
 *
 * A node of ANOTHER document copied into this one, which is the only way to
 * carry a subtree across: every mutator refuses a node whose document is not
 * the parent's with php's Wrong Document Error, so without this a program that
 * read two files could not build a third out of them.
 *
 * php's rules, measured:
 *
 *   * A node ALREADY of this document is answered unchanged -- the same object,
 *     not a copy, and not detached from wherever it is.
 *   * A DOCUMENT is refused with a warning and `false`, not an exception.
 *   * Shallow does not mean bare: an element brings its attributes and its
 *     namespace declarations, only its children stay behind. A fragment brings
 *     nothing but itself, and an attribute brings its value whatever $deep says.
 *   * The copy is an ORPHAN of this document (no parent, and freed with it), and
 *     a second import of the same node is a second copy.
 *   * A namespaced ATTRIBUTE is the one kind libxml cannot finish: its copy
 *     arrives with no namespace at all, and php re-points it at a PREFIXED
 *     binding of the same URI on the target's ROOT -- reusing one the root
 *     already has (so the prefix can change, `p:b` arriving as `z:b`) and
 *     declaring it there otherwise.
 *   * A DOCTYPE crosses whole, and $deep does not reach it: the internal subset
 *     rides along either way. It arrives as an orphan like any other import, so
 *     the receiver still answers a null `doctype` until it is appended -- and
 *     the copy's own `internalSubset` reads null meanwhile, that property being
 *     the RECEIVER document's subset rather than the node's own declarations.
 */
static int DomImportNode(ph7_context *pCtx,int nArg,ph7_value **apArg,int bModern)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_domnode *pDocNd = DomThisNode(pCtx);
	phl_domnode *pSrc = nArg > 0 ? DomObjArg(apArg[0]) : 0;
	int bDeep = nArg > 1 && ph7_value_to_bool(apArg[1]);
	xmlDocPtr pDoc;
	xmlNodePtr pNode,pCopy;
	sxu32 nMark;
	if( pDocNd == 0 || pSrc == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pDoc = (xmlDocPtr)pDocNd->pNode;
	pNode = (xmlNodePtr)pSrc->pNode;
	if( pNode->type == XML_DOCUMENT_NODE || pNode->type == XML_HTML_DOCUMENT_NODE ){
		if( bModern ){
			/* The namespaced document answers `Dom\\Node` and cannot answer
			 * false, so its refusal is the ordinary DOM exception -- the code-9
			 * `Not Supported Error`, and never the 2004 warning below. */
			return DomThrowAlways(pCtx,DOM_ERR_NOT_SUPPORTED);
		}
		/* The context prints php's `DOMDocument::importNode(): ` itself. */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Cannot import: Node Type Not Supported");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pNode->doc == pDoc ){
		ph7_result_value(pCtx,apArg[0]);
		return PH7_OK;
	}
	nMark = PH7_LibxmlCaptureBegin(pVm);
	/* 2 is libxml's `node + namespaces + attributes, no children`, which is what
	 * makes a shallow import carry the attributes; cloneNode asks the same way,
	 * and through the same copier -- which is what carries a DOCTYPE across, the
	 * one node kind libxml's generic copier has no case for. */
	pCopy = DomCopyNode(pNode,pDoc,bDeep ? 1 : 2);
	PH7_LibxmlCaptureEnd(pVm,nMark,"DOMDocument::importNode");
	if( pCopy == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( bModern ){
		/* php 8.4's tree keeps the source's prefix and URI on every node of
		 * the copy, an attribute's included: no root declaration, no reuse
		 * of another prefix (php_dom's clone helper plus its modern
		 * reconciliation). */
		DomNsCopyModern(pNode,pCopy);
	}else if( pCopy->type == XML_ATTRIBUTE_NODE && pNode->ns != 0 && pNode->ns->href != 0 ){
		xmlNodePtr pRoot = xmlDocGetRootElement(pDoc);
		xmlNsPtr pNs = pRoot
			? DomNsResolve(pRoot,(const char *)pNode->ns->href,pNode->ns->prefix,1,0) : 0;
		if( pNs == 0 ){
			/* No root element to declare on. php answers an attribute that IS in
			 * the namespace anyway, through a declaration no element makes; the
			 * document owns it so that it is freed with it. */
			pNs = xmlNewNs(0,pNode->ns->href,pNode->ns->prefix);
			if( pNs ){
				DomNsPark(pCopy,pNs);
			}
		}
		xmlSetNs(pCopy,pNs);
	}
	DomOrphanAdd(pDocNd->pShell,pCopy);
	return DomResultNodeOf(pCtx,pDocNd,pCopy);
}
DOM_METHOD(vm_builtin_DOMDocument_importNode)
{
	return DomImportNode(pCtx,nArg,apArg,0);
}
/*
 * Dom\Document::importNode(?Dom\Node $node, bool $deep = false): Dom\Node
 * Dom\Document::importLegacyNode(DOMNode $node, bool $deep = false): Dom\Node
 *
 * The same copy, under php 8.4's contract: the answer is a node and never a
 * false, so the document refusal above throws; and the two trees are told apart
 * by the DECLARED parameter type alone -- `importNode` takes this tree's nodes,
 * `importLegacyNode` is the ONE door a 2004 node crosses into it, and each
 * refuses the other's with the engine's own TypeError.
 *
 * The copy is wrapped by the RECEIVER's family (DomResultNodeOf reads the
 * target document's flag), which is what makes a legacy DOMElement arrive as a
 * `Dom\Element` with no work here.
 *
 * php declares `importNode`'s parameter nullable and then refuses null in its
 * body, so the row wears the stub marker and screens its own argument.
 */
static int DomModernNodeArg(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class *pBase = DomModernNodeClass(pCtx);
	ph7_value *pVal = nArg > 0 ? apArg[0] : 0;
	char zBuf[128];
	if( pVal && (pVal->iFlags & MEMOBJ_OBJ) && pBase ){
		ph7_class_instance *pObj = (ph7_class_instance *)pVal->x.pOther;
		if( PH7_VmInstanceOf(pObj->pClass,pBase) ){
			return 0;
		}
	}
	PH7_VmThrowException(pCtx,"TypeError",
		"%z(): Argument #1 ($node) must be of type Dom\\Node, %s given",
		&pCtx->pFunc->sName,DomGivenName(pVal,zBuf,sizeof(zBuf)));
	return -1;
}
DOM_METHOD(vm_builtin_Dom_importNode)
{
	if( DomModernNodeArg(pCtx,nArg,apArg) ){
		return PH7_OK;
	}
	return DomImportNode(pCtx,nArg,apArg,1);
}
DOM_METHOD(vm_builtin_Dom_importLegacyNode)
{
	return DomImportNode(pCtx,nArg,apArg,1);
}
/*
 * Re-home one node's WRAPPER. `adoptNode` moves the node itself between
 * documents and answers the SAME object, which has to keep working: its $__doc
 * slot is what `ownerDocument` reads, its handle's shell is what will free the
 * node, and its place in a document's identity cache is what makes
 * `$doc->documentElement === $doc->documentElement` true. All three move.
 *
 * Both entries are borrowed pointers, so the move is two edits and no
 * reference changes hands.
 */
static void DomAdoptWrapper(ph7_vm *pVm,ph7_hashmap *pFrom,ph7_hashmap *pTo,
	ph7_class_instance *pDstDoc,phl_xmldoc *pDstShell,xmlNodePtr pNode)
{
	ph7_hashmap_node *pEntry = 0;
	ph7_class_instance *pObj;
	ph7_value sKey,*pHit;
	PH7_MemObjInitFromInt(&(*pVm),&sKey,(sxi64)(sxuptr)pNode);
	if( PH7_HashmapLookup(pFrom,&sKey,&pEntry) != SXRET_OK || pEntry == 0 ){
		PH7_MemObjRelease(&sKey);
		return;   /* PHP never asked for this node: nothing to move */
	}
	pHit = HashmapExtractNodeValue(pEntry);
	pObj = (pHit && (pHit->iFlags & MEMOBJ_INT))
		? (ph7_class_instance *)(sxuptr)pHit->x.iVal : 0;
	if( pObj ){
		phl_domnode *pRes = DomResOf(pObj);
		ph7_value sVal;
		PH7_MemObjInitFromInt(&(*pVm),&sVal,(sxi64)(sxuptr)pObj);
		PH7_HashmapInsert(pTo,&sKey,&sVal);
		if( pRes ){
			pRes->pShell = pDstShell;
		}
		PH7_NativeSetAttrObj(&(*pVm),pObj,DOM_DOC,pDstDoc);
	}
	PH7_HashmapUnlinkNode(pEntry,TRUE);
	PH7_MemObjRelease(&sKey);
}
/* ...for every node of the adopted subtree, attributes and their text included:
 * php's adoption reaches all of them, which `$kid->ownerDocument` shows. */
static void DomAdoptWrappers(ph7_vm *pVm,ph7_class_instance *pSrcDoc,
	ph7_class_instance *pDstDoc,phl_xmldoc *pDstShell,xmlNodePtr pNode)
{
	ph7_hashmap *pFrom = DomCache(&(*pVm),pSrcDoc);
	ph7_hashmap *pTo = DomCache(&(*pVm),pDstDoc);
	xmlNodePtr pCur = pNode;
	if( pFrom == 0 || pTo == 0 || pFrom == pTo ){
		return;
	}
	while( pCur ){
		DomAdoptWrapper(&(*pVm),pFrom,pTo,pDstDoc,pDstShell,pCur);
		if( pCur->type == XML_ELEMENT_NODE ){
			xmlAttrPtr pAttr;
			for( pAttr = pCur->properties ; pAttr ; pAttr = pAttr->next ){
				xmlNodePtr pKid;
				DomAdoptWrapper(&(*pVm),pFrom,pTo,pDstDoc,pDstShell,(xmlNodePtr)pAttr);
				for( pKid = pAttr->children ; pKid ; pKid = pKid->next ){
					DomAdoptWrapper(&(*pVm),pFrom,pTo,pDstDoc,pDstShell,pKid);
				}
			}
		}
		pCur = DomWalkNext(pCur,pNode);
	}
}
/*
 * DOMDocument::adoptNode(DOMNode $node): DOMNode|false
 *
 * The other half of importNode: the node is MOVED rather than copied, so the
 * source loses it and every wrapper PHP holds onto it keeps working and starts
 * answering this document.
 *
 * php's rules, measured:
 *
 *   * The answer is the SAME object, and it is always UNLINKED first -- even
 *     when it already belongs to this document, which is observable:
 *     `$d->adoptNode($d->documentElement)` leaves the document empty.
 *   * A DOCUMENT is the Not Supported refusal (raised in the mode the ARGUMENT's
 *     document is in, not the receiver's); a FRAGMENT is a plain `false` with
 *     no error at all.
 *   * An attribute is taken off its element. Every node under what moved changes
 *     document too, wrappers included.
 *   * NOTHING is re-declared: an adopted element keeps pointing at its old
 *     namespace and answers the same namespaceURI while carrying no declaration
 *     of it -- the declaration appears when it is LINKED, from the reconcile.
 */
static int DomAdoptNode(ph7_context *pCtx,int nArg,ph7_value **apArg,int bModern)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_domnode *pDocNd = DomThisNode(pCtx);
	phl_domnode *pSrc = nArg > 0 ? DomObjArg(apArg[0]) : 0;
	ph7_class_instance *pSrcDoc = nArg > 0 ? DomObjArgDoc(apArg[0]) : 0;
	xmlNodePtr pNode;
	if( pDocNd == 0 || pSrc == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pNode = (xmlNodePtr)pSrc->pNode;
	if( pNode->type == XML_DOCUMENT_NODE || pNode->type == XML_HTML_DOCUMENT_NODE ){
		if( bModern ){
			/* No lax mode to consult on this tree, and no false to answer. */
			return DomThrowAlways(pCtx,DOM_ERR_NOT_SUPPORTED);
		}
		/* The one refusal in this file that consults the ARGUMENT's document
		 * rather than the receiver's: php reaches for the strictness of the
		 * node it was handed, so `$strict->adoptNode($lax)` warns and
		 * `$lax->adoptNode($strict)` throws. */
		return DomThrowFor(pCtx,pSrcDoc,DOM_ERR_NOT_SUPPORTED,DOM_REFUSE_FALSE);
	}
	if( pNode->type == XML_DTD_NODE || pNode->type == XML_DOCUMENT_TYPE_NODE ){
		/* A DOCTYPE answers exactly as a DOCUMENT does, down to reading the
		 * ARGUMENT's document for the strictness rather than the receiver's --
		 * php refuses to re-home a DECLARATION, whose element, entity and
		 * notation tables the document it belongs to owns outright. */
		if( bModern ){
			return DomThrowAlways(pCtx,DOM_ERR_NOT_SUPPORTED);
		}
		return DomThrowFor(pCtx,pSrcDoc,DOM_ERR_NOT_SUPPORTED,DOM_REFUSE_FALSE);
	}
	if( pNode->type == XML_NOTATION_NODE ){
		/* A NOTATION is the refusal on BOTH trees and in EVERY mode: neither
		 * document's strictErrorChecking is consulted, unlike the doctype's
		 * one line up -- measured from each side.
		 *
		 * It is also the row that could not merely answer wrong. A notation
		 * is reachable only through its DTD's notation table, which is a hash
		 * the subset frees whole and which no child list holds; re-homing one
		 * left the node owned by two documents at once, and tearing both down
		 * freed it twice. */
		return DomThrowAlways(pCtx,DOM_ERR_NOT_SUPPORTED);
	}
	if( pNode->type == XML_ENTITY_DECL && !bModern ){
		/* An ENTITY declaration takes the FRAGMENT's answer, a bare false with
		 * no error at all -- and, like the fragment, only on the 2004 door;
		 * the namespaced one adopts it. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pNode->type == XML_DOCUMENT_FRAG_NODE && !bModern ){
		/* The 2004 door alone refuses a fragment, and silently: the namespaced
		 * one adopts it like any other node. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	DomDetach(pSrc->pShell,pNode);
	if( pNode->doc != (xmlDocPtr)pDocNd->pNode ){
		/*
		 * NOT xmlSetTreeDoc: a parsed document interns its node names in its
		 * own dictionary, so a node re-homed by hand keeps names owned by the
		 * document it LEFT -- and freeing the target document then frees
		 * strings the source's dictionary owns. ASan called it what it is, a
		 * bad free. xmlDOMWrapAdoptNode is libxml's own re-homing: it moves the
		 * strings, the attribute values and the ID table entries with the node.
		 * (A CONSTRUCTED node has no document and no dictionary at all, and
		 * xmlSetTreeDoc IS its whole move.)
		 */
		if( pNode->doc == 0 ){
			xmlSetTreeDoc(pNode,(xmlDocPtr)pDocNd->pNode);
		}else{
			sxu32 nMark = PH7_LibxmlCaptureBegin(pVm);
			xmlDocPtr pFrom = pNode->doc;
			xmlDOMWrapAdoptNode(0,pFrom,pNode,(xmlDocPtr)pDocNd->pNode,0,0);
			DomAdoptFixup(pFrom,(xmlDocPtr)pDocNd->pNode,pNode);
			PH7_LibxmlCaptureEnd(pVm,nMark,"DOMDocument::adoptNode");
		}
		DomAdoptWrappers(pVm,pSrcDoc,DomThisDoc(pCtx),pDocNd->pShell,pNode);
	}
	DomOrphanAdd(pDocNd->pShell,pNode);
	ph7_result_value(pCtx,apArg[0]);
	return PH7_OK;
}
DOM_METHOD(vm_builtin_DOMDocument_adoptNode)
{
	return DomAdoptNode(pCtx,nArg,apArg,0);
}
/*
 * Dom\Document::adoptNode(Dom\Node $node): Dom\Node
 *
 * The same move under php 8.4's contract: `Dom\Node` and never false, so both
 * of the 2004 door's non-answers go -- the document is the code-9 exception
 * whatever mode anything is in, and a FRAGMENT, which the older door refuses
 * with a bare false, is adopted like any other node.
 */
DOM_METHOD(vm_builtin_Dom_adoptNode)
{
	return DomAdoptNode(pCtx,nArg,apArg,1);
}
/*
 * DOMElement::insertAdjacentElement(string $where, DOMElement $element): ?DOMElement
 * DOMElement::insertAdjacentText(string $where, string $data): void
 *
 * php's dom_insert_adjacent, transcribed.  The WHERE word is matched
 * case-insensitively against the four positions and anything else is the
 * Syntax refusal (code 12, new to DomErrText) -- even on a receiver no
 * position could serve; beforebegin/afterend on a parentless receiver answer
 * null BEFORE anything moves; and then the argument is ADOPTED into this
 * document -- a node of another document is MOVED here, wrappers and all,
 * where every other insertion method refuses it with Wrong Document Error.
 * Only then does the pre-insertion validity run, so a refusal (the receiver
 * inside the argument) leaves the adopted argument DETACHED --
 * `$in->insertAdjacentElement('afterbegin',$host)` costs the tree the whole
 * host subtree, php's own answer -- and the insertion point is read AFTER the
 * adopt unlinked the argument, which is what makes inserting one's own next
 * sibling `afterend` a no-op rather than a swap.
 *
 * One deliberate divergence: php SEGFAULTS on
 * `$a->insertAdjacentElement('beforebegin',$a)` -- its adopt unlinks the
 * receiver and the insertion then walks a NULL parent.  PHL answers the
 * Hierarchy refusal its validity was about to reach.
 */
static int DomInsertAdjacentOp(ph7_context *pCtx,phl_domnode *pRecv,const char *zWhere,
	phl_xmldoc *pArgShell,xmlNodePtr pOther,ph7_class_instance *pArgDoc)
{
	ph7_vm *pVm = pCtx->pVm;
	xmlNodePtr pThis = (xmlNodePtr)pRecv->pNode;
	xmlNodePtr pParent,pRef;
	int iPos,iErr;
	if( DomNameIsCi(zWhere,"beforebegin") ){
		iPos = 0;
	}else if( DomNameIsCi(zWhere,"afterbegin") ){
		iPos = 1;
	}else if( DomNameIsCi(zWhere,"beforeend") ){
		iPos = 2;
	}else if( DomNameIsCi(zWhere,"afterend") ){
		iPos = 3;
	}else{
		DomThrowVoid(pCtx,DOM_ERR_SYNTAX);
		return -1;
	}
	if( (iPos == 0 || iPos == 3) && pThis->parent == 0 ){
		return 1;   /* the null answer, nothing moved */
	}
	/* The adopt: detach, re-home across documents (adoptNode's machinery),
	 * and park until linked. A document-less argument -- a constructed node --
	 * has no dict-interned strings to move, so xmlSetTreeDoc is its whole
	 * move; the wrappers cross either way. */
	DomDetach(pArgShell,pOther);
	if( pOther->doc != pThis->doc ){
		if( pOther->doc == 0 ){
			xmlSetTreeDoc(pOther,pThis->doc);
		}else{
			sxu32 nMark = PH7_LibxmlCaptureBegin(pVm);
			xmlDocPtr pFrom = pOther->doc;
			xmlDOMWrapAdoptNode(0,pFrom,pOther,pThis->doc,0,0);
			DomAdoptFixup(pFrom,pThis->doc,pOther);
			PH7_LibxmlCaptureEnd(pVm,nMark,"DOMElement::insertAdjacentElement");
		}
		DomAdoptWrappers(pVm,pArgDoc,DomThisDoc(pCtx),pRecv->pShell,pOther);
	}
	DomOrphanAdd(pRecv->pShell,pOther);
	switch( iPos ){
	case 0:  pParent = pThis->parent;  pRef = pThis;            break;
	case 1:  pParent = pThis;          pRef = pThis->children;  break;
	case 2:  pParent = pThis;          pRef = 0;                break;
	default: pParent = pThis->parent;  pRef = pThis->next;      break;
	}
	if( pParent == 0 ){
		/* The argument WAS the receiver: adopting it took the parent away. */
		DomThrowVoid(pCtx,DOM_ERR_HIERARCHY);
		return -1;
	}
	if( DomRecvIsModern(pCtx) ){
		/* The modern tree's document-child sentences, which the 2004 tree does
		 * not carry AT ALL on this door: `insertAdjacentElement('beforebegin')`
		 * on the root element gives a 2004 document a SECOND element child
		 * without a word, and `insertAdjacentText` gives it a bare text child,
		 * both measured. So the check is the receiver's family's, not the
		 * door's -- and it runs AFTER the adopt, php's own order, which leaves
		 * the refused argument detached in this document rather than back in
		 * the one it came from. */
		SySet sEmpty;
		const char *zMsg;
		SySetInit(&sEmpty,&pCtx->pVm->sAllocator,sizeof(xmlNodePtr));
		zMsg = DomDocChildRefusal(pParent,pRef,pOther,&sEmpty);
		SySetRelease(&sEmpty);
		if( zMsg ){
			DomThrowSentence(pCtx,DOM_ERR_HIERARCHY,zMsg);
			return -1;
		}
	}
	iErr = DomInsertValidity(pParent,pOther,0);
	if( iErr ){
		DomThrowVoid(pCtx,iErr);
		return -1;
	}
	if( pRef == pOther ){
		pRef = pOther->next;
	}
	DomDetach(pRecv->pShell,pOther);
	if( pRef ){
		DomLinkBefore(pParent,pOther,pRef);
	}else{
		DomLinkLast(pParent,pOther);
	}
	DomNsOnInsertEx(pRecv->pShell,pOther,0);
	return 0;
}
/*
 * The `Dom\AdjacentPosition` argument as the WORD the shared body takes.
 *
 * php reads the case's NAME off the enum object (`zend_enum_fetch_case_name`)
 * and then runs the very same case-insensitive match the 2004 string door
 * runs -- so "BeforeBegin" reaches "beforebegin" by the door's own rule and
 * not by a second table. The name is a blob rather than a C string, so the
 * match here is length-aware and the answer is one of the body's own literals.
 *
 * The signature's type screen has already refused everything that is not a
 * case, so the empty answer is unreachable; it exists so the body's Syntax
 * refusal stays the single place a word is rejected.
 */
static const char * DomAdjacentWhere(ph7_value *pVal)
{
	static const struct DomAdjacentPos {
		const char *zCase;
		const char *zWord;
	} aPos[] = {
		{ "BeforeBegin", "beforebegin" },
		{ "AfterBegin",  "afterbegin"  },
		{ "BeforeEnd",   "beforeend"   },
		{ "AfterEnd",    "afterend"    }
	};
	ph7_class_instance *pObj;
	const char *zName = 0;
	int nName = 0;
	sxu32 n;
	if( pVal == 0 || (pVal->iFlags & MEMOBJ_OBJ) == 0 || pVal->x.pOther == 0 ){
		return "";
	}
	pObj = (ph7_class_instance *)pVal->x.pOther;
	PH7_NativeAttrStr(pObj,"name",&zName,&nName);
	for( n = 0 ; n < SX_ARRAYSIZE(aPos) ; ++n ){
		int nCase = (int)SyStrlen(aPos[n].zCase);
		if( nName == nCase && SyMemcmp(zName,aPos[n].zCase,(sxu32)nCase) == 0 ){
			return aPos[n].zWord;
		}
	}
	return "";
}
/*
 * One body per door under both spellings of the position argument: the 2004
 * tree words it as a string and php 8.4's as the enum, and nothing else about
 * either door differs -- the same adopt, the same refusals, the same answer.
 */
static int DomInsertAdjacentElement(ph7_context *pCtx,const char *zWhere,
	int nArg,ph7_value **apArg)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	phl_domnode *pOther = nArg > 1 ? DomObjArg(apArg[1]) : 0;
	if( pNd == 0 || pOther == 0 ){
		return PH7_OK;
	}
	if( DomInsertAdjacentOp(pCtx,pNd,zWhere,pOther->pShell,(xmlNodePtr)pOther->pNode,
		DomObjArgDoc(apArg[1])) == 0 ){
		/* The answer is the argument itself, now linked. */
		ph7_result_value(pCtx,apArg[1]);
	}
	return PH7_OK;
}
static int DomInsertAdjacentText(ph7_context *pCtx,const char *zWhere,
	int nArg,ph7_value **apArg)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	const char *zData;
	int nData = 0;
	xmlNodePtr pText;
	if( pNd == 0 ){
		return PH7_OK;
	}
	zData = nArg > 1 ? ph7_value_to_string(apArg[1],&nData) : "";
	pText = xmlNewDocTextLen(((xmlNodePtr)pNd->pNode)->doc,(const xmlChar *)zData,nData);
	if( pText == 0 ){
		return PH7_OK;
	}
	/* Park it FIRST. The op's two earliest refusals -- the Syntax word and
	 * the parentless beforebegin/afterend null -- return before its own
	 * DomOrphanAdd runs, and an unparked fresh node outlives every owner
	 * (the leak checker is what noticed). Parking is idempotent, the op's
	 * detach removes exactly one entry, and the linked node ends OFF the
	 * orphan list -- so the early paths leave it parked in the shell where
	 * teardown frees it, unobservable, which is php's answer. */
	DomOrphanAdd(pNd->pShell,pText);
	DomInsertAdjacentOp(pCtx,pNd,zWhere,pNd->pShell,pText,0);
	return PH7_OK;
}
DOM_METHOD(vm_builtin_DOMElement_insertAdjacentElement)
{
	return DomInsertAdjacentElement(pCtx,
		nArg > 0 ? ph7_value_to_string(apArg[0],0) : "",nArg,apArg);
}
DOM_METHOD(vm_builtin_DOMElement_insertAdjacentText)
{
	return DomInsertAdjacentText(pCtx,
		nArg > 0 ? ph7_value_to_string(apArg[0],0) : "",nArg,apArg);
}
DOM_METHOD(vm_builtin_Dom_Element_insertAdjacentElement)
{
	return DomInsertAdjacentElement(pCtx,
		nArg > 0 ? DomAdjacentWhere(apArg[0]) : "",nArg,apArg);
}
DOM_METHOD(vm_builtin_Dom_Element_insertAdjacentText)
{
	return DomInsertAdjacentText(pCtx,
		nArg > 0 ? DomAdjacentWhere(apArg[0]) : "",nArg,apArg);
}
/*
 * php 8.4's `innerHTML`, `outerHTML` and `insertAdjacentHTML()` -- the three
 * element doors that speak in MARKUP where every other one speaks in nodes.
 *
 * Reading is the XML serializer `saveXml($node)` already runs: `outerHTML` is
 * that call's bytes for the element itself, `innerHTML` the same call for each
 * child in turn. Two things the saver does differently, both measured: these
 * two ignore `formatOutput` (a document with it on still answers unindented
 * bytes through them, where `saveXml($node)` indents), and they run under
 * php's "require well-formed" flag -- a subtree that could not be READ BACK is
 * a refusal instead of output.
 *
 * Writing is php's XML fragment parsing algorithm, which is NOT the balanced
 * chunk `appendXml` parses. The chunk goes inside a synthetic element that
 * repeats the CONTEXT node's tag name and re-declares every namespace in scope
 * where that node sits, so a bare `<q/>` inherits an ancestor's default
 * namespace and a prefix bound three elements up resolves -- and a prefix
 * bound nowhere is a NAMESPACE well-formedness error, which the balanced
 * parser does not report at all. The context node is the receiver for
 * `innerHTML` and for `insertAdjacentHTML`'s two inside positions, and the
 * receiver's PARENT for `outerHTML` and the two outside ones, which is also
 * the parent each of them inserts into.
 */
/* The character production XML 1.0 allows. libxml's own parsers can never
 * produce a character outside it, but `createComment("a\x01b")` can, and php
 * screens the content of every node kind it writes unescaped. */
static int DomTextHas(const char *zText,sxu32 nText,const char *zWant)
{
	return SyBlobSearch((const void *)zText,nText,(const void *)zWant,
		SyStrlen(zWant),0) == SXRET_OK;
}
static int DomWellFormedChars(const xmlChar *zText)
{
	const xmlChar *z = zText;
	while( z && *z ){
		int nLen = 4;
		int c = xmlGetUTF8Char(z,&nLen);
		if( c < 0 || !xmlIsCharQ(c) ){
			return 0;
		}
		z += nLen;
	}
	return 1;
}
/*
 * One node under the flag. Only the kinds whose content is written VERBATIM can
 * trip it: a text node's `<` leaves as `&lt;`, but a comment's `--` and a
 * processing instruction's `?>` would close the construct early and there is no
 * escape for either. A CDATA section has no screen at all -- php's serializer
 * takes the flag on three kinds and the element's own name, and its creator has
 * already refused the one sequence that could end a section early.
 */
static int DomWellFormedNode(xmlNodePtr pNode)
{
	const char *zTxt;
	sxu32 nTxt;
	switch( pNode->type ){
	case XML_TEXT_NODE:
		return DomWellFormedChars(pNode->content);
	case XML_COMMENT_NODE:
		if( !DomWellFormedChars(pNode->content) ){
			return 0;
		}
		zTxt = (const char *)pNode->content;
		if( zTxt == 0 ){
			return 1;
		}
		nTxt = SyStrlen(zTxt);
		if( DomTextHas(zTxt,nTxt,"--") || (nTxt > 0 && zTxt[nTxt-1] == '-') ){
			return 0;
		}
		return 1;
	case XML_PI_NODE:
		/* A target naming the XML declaration, or carrying a colon, cannot be
		 * read back as a processing instruction whatever its data says. */
		if( pNode->name == 0 || SyByteFind((const char *)pNode->name,
				SyStrlen((const char *)pNode->name),':',0) == SXRET_OK
		 || DomNameIsCi((const char *)pNode->name,"xml") ){
			return 0;
		}
		if( !DomWellFormedChars(pNode->content) ){
			return 0;
		}
		zTxt = (const char *)pNode->content;
		return zTxt == 0 || !DomTextHas(zTxt,SyStrlen(zTxt),"?>");
	case XML_ELEMENT_NODE:
		return pNode->name != 0 && xmlValidateNCName(pNode->name,0) == 0;
	default:
		break;
	}
	return 1;
}
/* The same question over a subtree, walked rather than recursed: the depth of
 * a parsed document is the user's to choose and this runs on every read. */
static int DomWellFormedSubtree(xmlNodePtr pRoot)
{
	xmlNodePtr pCur = pRoot;
	while( pCur ){
		if( !DomWellFormedNode(pCur) ){
			return 0;
		}
		if( pCur->children ){
			pCur = pCur->children;
			continue;
		}
		while( pCur != pRoot && pCur->next == 0 ){
			pCur = pCur->parent;
		}
		if( pCur == pRoot ){
			break;
		}
		pCur = pCur->next;
	}
	return 1;
}
static void DomHtmlDumpNode(SyBlob *pOut,xmlNodePtr pNode);
static void DomHtmlDumpKids(SyBlob *pOut,xmlNodePtr pNode);
/*
 * `innerHTML` and `outerHTML` read: one serializer under two spans, and WHICH
 * serializer is the node's CURRENT document's to say.
 *
 * In an HTML document these two are the HTML5 walk `saveHtml()` runs, not an
 * XML dump: `<br>` and not `<br/>`, no `xmlns` minted on an element whose
 * namespace the context already binds, a raw `<` inside `<script>`, and a
 * `&nbsp;` for U+00A0. The document decides and not the node, so an `<svg>`
 * in an HTML document writes HTML and a node adopted out of one starts
 * writing XML the moment it moves -- the same question `DomThisHtmlNames`
 * asks of a name.
 *
 * The well-formedness screen below is the XML serializer's alone. Under the
 * HTML walk there is nothing to read back as XML and php raises nothing: a
 * comment holding `--` and a processing instruction named `x:y` both write
 * out verbatim.
 *
 * The refusal is php's own sentence and not the parser's, because nothing has
 * been parsed -- the bytes were about to be written and the flag says they
 * would not read back.
 */
static int DomHtmlMixinRead(ph7_context *pCtx,int bInner)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_domnode *pNd = DomThisNode(pCtx);
	int bModern = DomRecvIsModern(pCtx);
	int bHtml = DomDocFlag(DomThisDoc(pCtx),DOM_F_HTML);
	xmlNodePtr pNode,pPart,pFrag,pKids;
	SyBlob sOut;
	if( pNd == 0 ){
		ph7_result_string(pCtx,"",0);
		return 1;
	}
	pNode = (xmlNodePtr)pNd->pNode;
	/* A template reads its CONTENT, and falls back to its children when it has
	 * no fragment -- the one door of the three that does, which is why neither
	 * writer may mint one on the way past. */
	pFrag = DomTemplateContent(pNode);
	pKids = pFrag ? pFrag->children : pNode->children;
	for( pPart = bHtml ? 0 : (bInner ? pKids : pNode) ; pPart ; pPart = pPart->next ){
		if( !DomWellFormedSubtree(pPart) ){
			/* Through the property channel: a read runs on the member opcode's
			 * scratch context, where a throw made the ordinary way would run
			 * the enclosing catch before the access had settled. */
			DomThrowSentence(pCtx,DOM_ERR_SYNTAX,
				"The resulting XML serialization is not well-formed");
			return 1;
		}
		if( !bInner ){
			break;
		}
	}
	SyBlobInit(&sOut,&pVm->sAllocator);
	if( bHtml ){
		/* UTF-8 whatever the document declares: these two are the one HTML5
		 * door that does NOT re-encode at the dump. */
		if( bInner ){
			DomHtmlDumpKids(&sOut,pFrag ? pFrag : pNode);
		}else{
			DomHtmlDumpNode(&sOut,pNode);
		}
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
		SyBlobRelease(&sOut);
		return 1;
	}
	for( pPart = bInner ? pKids : pNode ; pPart ; pPart = pPart->next ){
		sxu32 nMark = PH7_LibxmlCaptureBegin(pVm);
		xmlChar *zPart = 0;
		/* These two are UTF-8 whatever the document declares -- the one place
		 * they part from the `saveXml($node)` they otherwise are. */
		int nPart = DomDumpTree(pNode->doc,pPart,0,0,bModern,"UTF-8",&zPart);
		PH7_LibxmlDropErrors(pVm,nMark);
		if( nPart > 0 ){
			SyBlobAppend(&sOut,(const void *)zPart,(sxu32)nPart);
		}
		if( zPart ){
			xmlFree(zPart);
		}
		if( !bInner ){
			break;
		}
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return 1;
}
/* The synthetic element's tag name, which is the context node's spelled back
 * exactly -- prefix included, because the prefix is one of the bindings the
 * wrapper is about to declare. */
static void DomFragWrapName(SyBlob *pBuf,xmlNodePtr pCtxNode)
{
	if( pCtxNode->ns && pCtxNode->ns->prefix && pCtxNode->ns->prefix[0] ){
		SyBlobAppend(pBuf,(const void *)pCtxNode->ns->prefix,
			SyStrlen((const char *)pCtxNode->ns->prefix));
		SyBlobAppend(pBuf,(const void *)":",sizeof(char));
	}
	if( pCtxNode->name ){
		SyBlobAppend(pBuf,(const void *)pCtxNode->name,
			SyStrlen((const char *)pCtxNode->name));
	}
}
static void DomFragWrapAttr(SyBlob *pBuf,const char *zName,const xmlChar *zHref)
{
	SyBlobAppend(pBuf,(const void *)" ",sizeof(char));
	SyBlobAppend(pBuf,(const void *)zName,SyStrlen(zName));
	SyBlobAppend(pBuf,(const void *)"=\"",2*sizeof(char));
	SyBlobAppend(pBuf,(const void *)zHref,SyStrlen((const char *)zHref));
	SyBlobAppend(pBuf,(const void *)"\"",sizeof(char));
}
/*
 * The wrapper's namespace declarations: every PREFIX bound anywhere up the
 * ancestor chain, nearest binding winning, plus the default namespace in scope
 * if there is one. A prefix declared twice on one element is itself a
 * well-formedness error, so the nearer row is the only one written.
 */
static void DomFragWrapNs(ph7_vm *pVm,SyBlob *pBuf,xmlNodePtr pCtxNode)
{
	xmlNodePtr pCur;
	xmlNsPtr pDef;
	SySet sSeen;
	SySetInit(&sSeen,&pVm->sAllocator,sizeof(xmlNsPtr));
	for( pCur = pCtxNode ; pCur ; pCur = pCur->parent ){
		xmlNsPtr pNs;
		if( pCur->type != XML_ELEMENT_NODE ){
			continue;
		}
		for( pNs = pCur->nsDef ; pNs ; pNs = pNs->next ){
			xmlNsPtr *apSeen = (xmlNsPtr *)SySetBasePtr(&sSeen);
			sxu32 i;
			int bShadowed = 0;
			if( pNs->prefix == 0 || pNs->prefix[0] == '\0' || pNs->href == 0 ){
				continue;           /* the default binding, written separately */
			}
			for( i = 0 ; i < SySetUsed(&sSeen) ; ++i ){
				if( xmlStrEqual(apSeen[i]->prefix,pNs->prefix) ){
					bShadowed = 1;
					break;
				}
			}
			if( bShadowed ){
				continue;
			}
			SySetPut(&sSeen,(const void *)&pNs);
		}
	}
	{
		xmlNsPtr *apSeen = (xmlNsPtr *)SySetBasePtr(&sSeen);
		sxu32 i;
		for( i = 0 ; i < SySetUsed(&sSeen) ; ++i ){
			SyBlob sName;
			SyBlobInit(&sName,&pVm->sAllocator);
			SyBlobAppend(&sName,(const void *)"xmlns:",6*sizeof(char));
			SyBlobAppend(&sName,(const void *)apSeen[i]->prefix,
				SyStrlen((const char *)apSeen[i]->prefix));
			SyBlobNullAppend(&sName);
			DomFragWrapAttr(pBuf,(const char *)SyBlobData(&sName),apSeen[i]->href);
			SyBlobRelease(&sName);
		}
	}
	SySetRelease(&sSeen);
	pDef = xmlSearchNs(pCtxNode->doc,pCtxNode,0);
	if( pDef && pDef->href && pDef->href[0] ){
		DomFragWrapAttr(pBuf,"xmlns",pDef->href);
	}
}
/*
 * php's XML fragment parsing algorithm. The answer is the chunk's nodes as a
 * chain already re-homed into the context node's document, or NULL with the
 * Syntax refusal raised.
 *
 * The adoption names the context node as the destination parent so that a
 * binding already in scope there is REUSED rather than re-declared on the
 * moved node -- `<x/>` written into a default-namespaced element comes out
 * `<x/>` and not `<x xmlns="...">`, which is php's answer and the reason the
 * wrapper is thrown away only after every child has left it.
 */
static xmlNodePtr DomParseFragment(ph7_context *pCtx,xmlNodePtr pCtxNode,
	const char *zIn,int nIn,int *pbOk)
{
	ph7_vm *pVm = pCtx->pVm;
	xmlDocPtr pDst = pCtxNode->doc;
	xmlParserCtxtPtr pParser;
	xmlNodePtr pRoot,pKid,pFirst = 0,pLast = 0;
	xmlDocPtr pTmp = 0;
	SyBlob sBuf;
	sxu32 nMark;
	int bOk;
	*pbOk = 0;
	SyBlobInit(&sBuf,&pVm->sAllocator);
	SyBlobAppend(&sBuf,(const void *)"<",sizeof(char));
	DomFragWrapName(&sBuf,pCtxNode);
	DomFragWrapNs(pVm,&sBuf,pCtxNode);
	SyBlobAppend(&sBuf,(const void *)">",sizeof(char));
	if( nIn > 0 ){
		SyBlobAppend(&sBuf,(const void *)zIn,(sxu32)nIn);
	}
	SyBlobAppend(&sBuf,(const void *)"</",2*sizeof(char));
	DomFragWrapName(&sBuf,pCtxNode);
	SyBlobAppend(&sBuf,(const void *)">",sizeof(char));
	nMark = PH7_LibxmlCaptureBegin(pVm);
	pParser = xmlNewParserCtxt();
	if( pParser ){
		pTmp = xmlCtxtReadMemory(pParser,(const char *)SyBlobData(&sBuf),
			(int)SyBlobLength(&sBuf),0,0,
			XML_PARSE_NOERROR|XML_PARSE_NOWARNING|XML_PARSE_NONET);
		/* BOTH flags: an undeclared prefix leaves the parse WELL-FORMED and
		 * only namespace-ill-formed -- the reader still hands back a document
		 * there -- and php refuses on either one. */
		bOk = pTmp != 0 && pParser->wellFormed && pParser->nsWellFormed;
		xmlFreeParserCtxt(pParser);
	}else{
		bOk = 0;
	}
	PH7_LibxmlDropErrors(pVm,nMark);
	SyBlobRelease(&sBuf);
	pRoot = (bOk && pTmp) ? pTmp->children : 0;
	/* The wrapper must be the document's ONLY child: anything the chunk put
	 * beside it -- a second root, a stray declaration -- is php's refusal too. */
	if( pRoot == 0 || pRoot->next != 0 ){
		if( pTmp ){
			xmlFreeDoc(pTmp);
		}
		DomThrowSentence(pCtx,DOM_ERR_SYNTAX,"XML fragment is not well-formed");
		return 0;
	}
	nMark = PH7_LibxmlCaptureBegin(pVm);
	for( pKid = pRoot->children ; pKid ; ){
		xmlNodePtr pNext = pKid->next;
		xmlUnlinkNode(pKid);
		xmlDOMWrapAdoptNode(0,pTmp,pKid,pDst,pCtxNode,0);
		DomAdoptFixup(pTmp,pDst,pKid);
		pKid->parent = 0;
		pKid->prev = pLast;
		pKid->next = 0;
		if( pLast ){
			pLast->next = pKid;
		}else{
			pFirst = pKid;
		}
		pLast = pKid;
		pKid = pNext;
	}
	PH7_LibxmlDropErrors(pVm,nMark);
	xmlFreeDoc(pTmp);
	*pbOk = 1;
	return pFirst;
}
/*
 * php's HTML fragment parsing algorithm, the one an HTML document's two
 * writers run (php dispatches on the document, not on the receiver): the chunk
 * parsed for a context element named like pCtxNode -- or a `body`, when the
 * parent outerHTML replaces into is a fragment -- under the document's quirks
 * mode, and the nodes re-homed into the context's document. Nothing is
 * refused: HTML has no ill-formed input. Each moved subtree then gets the two
 * things php's tree bridge does on the way in: its `id` attributes become IDs
 * of the destination document, and a `<template>`'s parsed content becomes
 * its content.
 */
static xmlNodePtr DomParseHtmlFragment(ph7_context *pCtx,phl_xmldoc *pShell,xmlNodePtr pCtxNode,
	const char *zIn,int nIn,int bBodyCtx)
{
	ph7_vm *pVm = pCtx->pVm;
	xmlDocPtr pDst = pCtxNode->doc;
	xmlNodePtr pFloor = 0,pKid,pFirst = 0,pLast = 0;
	xmlDocPtr pTmp;
	const char *zName = "body",*zHref = DOM_XHTML_NS;
	sxu32 nMark;
	if( pCtxNode->type == XML_ELEMENT_NODE && !bBodyCtx ){
		zName = (const char *)pCtxNode->name;
		zHref = (pCtxNode->ns && pCtxNode->ns->href) ? (const char *)pCtxNode->ns->href : "";
	}
	pTmp = PH7_Html5ParseFragment(&pVm->sAllocator,zIn,nIn,zName,zHref,
		pShell ? pShell->bQuirks : 0,&pFloor);
	if( pTmp == 0 || pFloor == 0 ){
		if( pTmp ){
			xmlFreeDoc(pTmp);
		}
		return 0;
	}
	nMark = PH7_LibxmlCaptureBegin(pVm);
	for( pKid = pFloor->children ; pKid ; ){
		xmlNodePtr pNext = pKid->next;
		xmlUnlinkNode(pKid);
		xmlDOMWrapAdoptNode(0,pTmp,pKid,pDst,pCtxNode,0);
		DomAdoptFixup(pTmp,pDst,pKid);
		pKid->parent = 0;
		pKid->prev = pLast;
		pKid->next = 0;
		if( pLast ){
			pLast->next = pKid;
		}else{
			pFirst = pKid;
		}
		pLast = pKid;
		pKid = pNext;
	}
	PH7_LibxmlDropErrors(pVm,nMark);
	xmlFreeNode(pFloor);
	xmlFreeDoc(pTmp);
	for( pKid = pFirst ; pKid ; pKid = pKid->next ){
		xmlNodePtr pCur;
		/* The adoption re-declares on a moved node any binding the context
		 * does not have in scope (a foreign context's own, typically). Every
		 * binding an HTML parse makes is MINTED -- a parsed `xmlns` is an
		 * attribute -- and so is each copy: the serializer writes one only
		 * where it is needed, as it does for the document's own parse. */
		for( pCur = pKid ; pCur ; pCur = DomWalkNext(pCur,pKid) ){
			if( pCur->type == XML_ELEMENT_NODE ){
				xmlNsPtr pNs;
				for( pNs = pCur->nsDef ; pNs ; pNs = pNs->next ){
					DomNsMarkMinted(pNs);
				}
			}
		}
		PH7_Html5RegisterIds(pDst,pKid);
		if( pShell ){
			DomTemplateHarvest(pShell,pKid);
		}
	}
	return pFirst;
}
/* The chain, linked into pParent before pRef (or last when there is none) and
 * parked in the receiver's shell on the way so a teardown between the two
 * still owns it. */
static void DomFragmentInsert(phl_xmldoc *pShell,xmlNodePtr pParent,xmlNodePtr pRef,
	xmlNodePtr pList)
{
	while( pList ){
		xmlNodePtr pNext = pList->next;
		pList->next = pList->prev = 0;
		DomOrphanAdd(pShell,pList);
		DomDetach(pShell,pList);
		if( pRef ){
			DomLinkBefore(pParent,pList,pRef);
		}else{
			DomLinkLast(pParent,pList);
		}
		DomNsOnInsertEx(pShell,pList,0);
		pList = pNext;
	}
}
/*
 * Dom\Element::insertAdjacentHTML(Dom\AdjacentPosition $where, string $string): void
 *
 * The third door, and the one that does NOT share the body its two siblings
 * run: those adopt a node the caller already owns and this one parses. What it
 * shares is only the position word. The two outside positions refuse a
 * receiver whose parent is missing or is the document -- php's No Modification
 * refusal, where `insertAdjacentElement` answers null on the same receiver --
 * and they refuse BEFORE the chunk is parsed, so a malformed chunk on a
 * parentless element is that refusal and not the Syntax one.
 */
DOM_METHOD(vm_builtin_Dom_Element_insertAdjacentHTML)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	const char *zWhere = nArg > 0 ? DomAdjacentWhere(apArg[0]) : "";
	const char *zIn;
	xmlNodePtr pNode,pCtxNode,pParent,pRef,pList;
	int nIn = 0,bOutside,bOk;
	if( pNd == 0 ){
		return PH7_OK;
	}
	bOutside = DomNameIsCi(zWhere,"beforebegin") || DomNameIsCi(zWhere,"afterend");
	if( !bOutside && !DomNameIsCi(zWhere,"afterbegin")
	 && !DomNameIsCi(zWhere,"beforeend") ){
		return DomThrow(pCtx,DOM_ERR_SYNTAX);
	}
	pNode = (xmlNodePtr)pNd->pNode;
	pCtxNode = bOutside ? pNode->parent : pNode;
	if( pCtxNode == 0 || pCtxNode->type == XML_DOCUMENT_NODE
	 || pCtxNode->type == XML_HTML_DOCUMENT_NODE ){
		return DomThrow(pCtx,DOM_ERR_NO_MOD);
	}
	zIn = nArg > 1 ? ph7_value_to_string(apArg[1],&nIn) : "";
	if( pNode->doc && pNode->doc->type == XML_HTML_DOCUMENT_NODE ){
		/* An HTML document parses the chunk as HTML, like the other two
		 * writers. The context is a `body` -- not the node itself -- when it
		 * is no element (a fragment parent) or when it is the document's own
		 * `html` element, the substitution only this door makes. */
		int bBody = pCtxNode->type != XML_ELEMENT_NODE
			|| (DomNodeIsHtmlNs(pCtxNode) && xmlStrEqual(pCtxNode->name,(const xmlChar *)"html"));
		pList = DomParseHtmlFragment(pCtx,pNd->pShell,pCtxNode,zIn,nIn,bBody);
	}else{
		pList = DomParseFragment(pCtx,pCtxNode,zIn,nIn,&bOk);
	}
	if( pList == 0 ){
		return PH7_OK;            /* refused, or a chunk with nothing in it */
	}
	if( DomNameIsCi(zWhere,"beforebegin") ){
		pParent = pNode->parent;  pRef = pNode;
	}else if( DomNameIsCi(zWhere,"afterend") ){
		pParent = pNode->parent;  pRef = pNode->next;
	}else if( DomNameIsCi(zWhere,"afterbegin") ){
		pParent = pNode;          pRef = pNode->children;
	}else{
		pParent = pNode;          pRef = 0;
	}
	DomFragmentInsert(pNd->pShell,pParent,pRef,pList);
	return PH7_OK;
}
/* DOMDocument::createTextNode / createComment / createCDATASection(string $data) */
static int DomDocCreateData(ph7_context *pCtx,int iKind,int nArg,ph7_value **apArg)
{
	int nVal = 0;
	const char *zVal = nArg > 0 ? ph7_value_to_string(apArg[0],&nVal) : "";
	return DomDocCreate(pCtx,iKind,"",zVal,nVal);
}
DOM_METHOD(vm_builtin_DOMDocument_createTextNode)
{
	return DomDocCreateData(pCtx,XML_TEXT_NODE,nArg,apArg);
}
/* DOMDocument::createProcessingInstruction(string $target, string $data = '')
 * / createEntityReference(string $name) / createDocumentFragment()
 *
 * php 8.4's factory screens the one sequence a processing instruction's DATA
 * cannot contain -- `?>` ends the instruction, so a node holding one writes
 * markup that will not parse back -- and names the sequence rather than raising
 * the bare sentence. It is the twin of the `]]>` screen on createCDATASection,
 * and like that one it is the namespaced tree's alone: the 2004 factory takes
 * `?>` without a word. With it, the last way a document could hold a node the
 * well-formed serializer then refuses to write is shut.
 *
 * The TARGET is screened first -- `createProcessingInstruction('a b','?>')` is
 * php's bare Invalid Character Error, not the sentence -- so the data screen
 * only runs once the name would pass, which is the same predicate
 * DomDocCreate applies a moment later. Nothing screens a WRITE: php lets
 * `$pi->data = 'a?>b'` through on both trees, and so do we.
 */
DOM_METHOD(vm_builtin_DOMDocument_createPI)
{
	const char *zName = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	int nVal = -1;   /* the sentinel for "no data argument came at all" */
	const char *zVal = nArg > 1 ? ph7_value_to_string(apArg[1],&nVal) : "";
	if( DomThisModern(pCtx) && nVal > 0 &&
	    xmlValidateName((const xmlChar *)zName,0) == 0 ){
		int i;
		for( i = 0 ; i + 1 < nVal ; ++i ){
			if( zVal[i] == '?' && zVal[i+1] == '>' ){
				return DomThrowSentence(pCtx,DOM_ERR_INVALID_CHAR,
					"Invalid character sequence \"?>\" in processing instruction");
			}
		}
	}
	return DomDocCreate(pCtx,XML_PI_NODE,zName,zVal,nVal);
}
DOM_METHOD(vm_builtin_DOMDocument_createEntityRef)
{
	const char *zName = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	return DomDocCreate(pCtx,XML_ENTITY_REF_NODE,zName,"",0);
}
DOM_METHOD(vm_builtin_DOMDocument_createFragment)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	return DomDocCreate(pCtx,XML_DOCUMENT_FRAG_NODE,"","",0);
}
DOM_METHOD(vm_builtin_DOMDocument_createComment)
{
	return DomDocCreateData(pCtx,XML_COMMENT_NODE,nArg,apArg);
}
/*
 * php 8.4's `createCDATASection` screens the one sequence a CDATA section
 * cannot contain, and says which one it was rather than raising the bare
 * sentence. The 2004 factory takes `]]>` without a word and writes a document
 * that will not parse back, so the screen is the namespaced tree's alone.
 */
DOM_METHOD(vm_builtin_DOMDocument_createCDATASection)
{
	/* An HTML document has no CDATA sections to make: php refuses the factory
	 * outright there, before it looks at the data at all. */
	if( DomDocFlag(PH7_ContextThis(pCtx),DOM_F_HTML) ){
		return DomThrowSentence(pCtx,DOM_ERR_NOT_SUPPORTED,
			"This operation is not supported for HTML documents");
	}
	if( DomThisModern(pCtx) && nArg > 0 ){
		int nData = 0;
		const char *zData = ph7_value_to_string(apArg[0],&nData);
		int i;
		for( i = 0 ; i + 2 < nData ; ++i ){
			if( zData[i] == ']' && zData[i+1] == ']' && zData[i+2] == '>' ){
				return DomThrowSentence(pCtx,DOM_ERR_INVALID_CHAR,
					"Invalid character sequence \"]]>\" in CDATA section");
			}
		}
	}
	return DomDocCreateData(pCtx,XML_CDATA_SECTION_NODE,nArg,apArg);
}
/*
 * php's normalization, which both `DOMNode::normalize()` and
 * `DOMDocument::normalizeDocument()` are: adjacent text nodes merge into the
 * FIRST of the run, and a text node left EMPTY is then dropped from the tree
 * entirely -- including one that was empty to begin with, which is what makes
 * `$el->normalize()` the way a program gets rid of the zero-length text nodes an
 * edit leaves behind. Dropping them was the half missing here: a document that
 * had been normalized still serialized `<k></k>` where php writes `<k/>`, and
 * still counted the empty node in `childNodes->length`.
 *
 * Merged-away and dropped siblings are PARKED as orphans, never freed, so any
 * PHP wrapper to them stays valid -- php keeps exactly those alive too, through
 * its own wrapper refcount, and a variable holding one reads its old content and
 * a NULL `parentNode` in both engines.
 *
 * The walk descends into a child ELEMENT and into that element's ATTRIBUTES
 * (an attribute's value is a child text list of its own, and a program that
 * built one in pieces has the same run of nodes to merge). What it does NOT
 * touch is the RECEIVER's own attributes -- php's switch reaches an attribute
 * only through a child element -- so `$el->normalize()` leaves `$el`'s
 * attributes alone while `$el->parentNode->normalize()` normalizes them.
 */
static void DomNormalizeTree(phl_xmldoc *pShell,xmlNodePtr pNode)
{
	xmlNodePtr pChild = pNode->children;
	while( pChild ){
		if( pChild->type == XML_TEXT_NODE ){
			xmlNodePtr pNext;
			while( pChild->next && pChild->next->type == XML_TEXT_NODE ){
				pNext = pChild->next;
				if( pNext->content ){
					xmlNodeAddContent(pChild,pNext->content);
				}
				xmlUnlinkNode(pNext);
				DomOrphanAdd(pShell,pNext);
			}
			if( pChild->content == 0 || pChild->content[0] == 0 ){
				pNext = pChild->next;
				xmlUnlinkNode(pChild);
				DomOrphanAdd(pShell,pChild);
				pChild = pNext;
				continue;
			}
		}else if( pChild->type == XML_ELEMENT_NODE ){
			xmlAttrPtr pAttr;
			DomNormalizeTree(pShell,pChild);
			for( pAttr = pChild->properties ; pAttr ; pAttr = pAttr->next ){
				DomNormalizeTree(pShell,(xmlNodePtr)pAttr);
			}
		}else if( pChild->type == XML_ATTRIBUTE_NODE ){
			/* Unreachable from a tree walk (attributes are not children), but
			 * php's switch states it and a fragment/DTD shape could reach it. */
			DomNormalizeTree(pShell,pChild);
		}
		pChild = pChild->next;
	}
}
/* DOMDocument::normalizeDocument(): void and DOMNode::normalize(): void -- php
 * runs the same walk from the receiver, so the two share one body. */
DOM_METHOD(vm_builtin_DOMDocument_normalizeDocument)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pNd ){
		DomNormalizeTree(pNd->pShell,(xmlNodePtr)pNd->pNode);
	}
	return PH7_OK;
}
/* DOMNode::getNodePath(): ?string -- the XPath that selects this node, or null
 * for one that is not addressable at all (anything under a fragment). php hands
 * libxml's answer straight back, positional predicate and all. */
DOM_METHOD(vm_builtin_DOMNode_getNodePath)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlChar *zPath = pNd ? xmlGetNodePath((xmlNodePtr)pNd->pNode) : 0;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( zPath == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	ph7_result_string(pCtx,(const char *)zPath,-1);
	xmlFree(zPath);
	return PH7_OK;
}

/* ===== Character data: the in-place edit family ===== */

/*
 * Every offset and count on this surface is measured in UTF-8 CHARACTERS, not
 * bytes -- php runs `xmlUTF8Strlen` over the content and `xmlUTF8Strsub` to cut
 * it -- so `$t->length` on "áé漢字" is 4 and `substringData(0,1)` is one
 * character rather than one byte. PHL measured `length` with strlen(), which is
 * a silently wrong answer for every non-ASCII document: 10 where php says 4,
 * and every offset a program then computed from it landed mid-character.
 *
 * libxml's own UTF-8 helpers are used rather than PHL's, so malformed content
 * counts and cuts identically in both engines.
 */
static int DomCharLength(xmlNodePtr pNode)
{
	return (pNode && pNode->content) ? xmlUTF8Strlen(pNode->content) : 0;
}
/*
 * php's Index Size Error: a negative bound, or an offset past the end. The
 * COUNT is clamped rather than refused once the offset is in range.
 *
 * The upper bound is compared UNSIGNED on three of the five and SIGNED on the
 * other two, and only malformed content tells them apart: `xmlUTF8Strlen`
 * answers -1 for content that is not valid UTF-8 (`$t->length` reports that
 * -1), and as an UNSIGNED bound a -1 means "no limit" -- so substringData,
 * insertData and splitText all work on such a node and let libxml's own cutting
 * decide what comes back, while deleteData and replaceData refuse it outright,
 * for every offset and every count. php's own split, kept because a program
 * handed a byte string that is not UTF-8 gets a value back from three of these
 * and an exception from the other two.
 *
 * php 8.4's namespaced tree drops the negative screen and takes the standard's
 * UNSIGNED offset and count instead: both are read as 32-bit quantities, so a
 * negative is not refused, it IS that bit pattern. `substringData(0,-1)` is the
 * whole rest of the string there and an Index Size Error here, and
 * `substringData(0,-4294967295)` is one character rather than the rest, because
 * the low 32 bits of that count are 1. The screen still runs on the SIGNED
 * value first, which is why a positive count above SXI32_HIGH is refused under
 * both names while a negative one of far greater magnitude is not. The offset
 * follows whichever bound its method already picks: the two that compare it
 * unsigned read it unsigned, and the two that compare it signed keep php's
 * refusal there too -- `deleteData(-1,1)` is an Index Size Error in both trees.
 */
static int DomCharRange(ph7_context *pCtx,xmlNodePtr pNode,ph7_int64 *piOffset,
	ph7_int64 *piCount,int bHasCount,int bUnsignedBound,int bModern,int *pnLen,int *pRc)
{
	ph7_int64 iOffset = *piOffset;
	ph7_int64 iCount = *piCount;
	int nLen = DomCharLength(pNode);
	int bPastEnd = bUnsignedBound ? (sxu32)iOffset > (sxu32)nLen
	                              : iOffset > (ph7_int64)nLen;
	*pnLen = nLen;
	if( (iOffset < 0 && !(bModern && bUnsignedBound))
	 || (bHasCount && iCount < 0 && !bModern)
	 || iOffset > (ph7_int64)SXI32_HIGH || iCount > (ph7_int64)SXI32_HIGH
	 || bPastEnd ){
		*pRc = DomThrow(pCtx,DOM_ERR_INDEX_SIZE);
		return -1;
	}
	if( bModern ){
		/* Past the screen, hand the caller back the unsigned reading so the
		 * clamp and the cut below stay plain non-negative arithmetic. */
		if( iOffset < 0 ){
			*piOffset = (ph7_int64)(sxu32)iOffset;
		}
		if( bHasCount && iCount < 0 ){
			*piCount = (ph7_int64)(sxu32)iCount;
		}
	}
	return 0;
}
/* DOMCharacterData::substringData(int $offset, int $count): string */
DOM_METHOD(vm_builtin_DOMCharacterData_substringData)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	ph7_int64 iOffset = nArg > 1 ? ph7_value_to_int64(apArg[0]) : 0;
	ph7_int64 iCount = nArg > 1 ? ph7_value_to_int64(apArg[1]) : 0;
	xmlChar *zSub;
	int nLen,rc = PH7_OK;
	if( pNode == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( DomCharRange(pCtx,pNode,&iOffset,&iCount,TRUE,TRUE,DomThisModern(pCtx),
		&nLen,&rc) != 0 ){
		return rc;
	}
	if( pNode->content == 0 ){
		/* php reads a NULL content pointer -- the omitted-argument
		 * constructor's node -- as "": the range still screens (so an offset
		 * past zero is Index Size), and what is left of nothing is "". */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	/* The LIMIT keeps its unsigned reading -- a -1 length is malformed content
	 * and means "no limit", which is what lets three of these five answer on such
	 * a node at all -- but the SUM is compared in full rather than at 32 bits: an
	 * unsigned count of 4294967295 at offset 10 wraps to 9 there, and a cut that
	 * runs off the end reads as one that is already inside the string. */
	if( iOffset + iCount > (ph7_int64)(sxu32)nLen ){
		iCount = (ph7_int64)(sxu32)nLen - iOffset;
	}
	zSub = xmlUTF8Strsub(pNode->content,(int)iOffset,(int)iCount);
	ph7_result_string(pCtx,zSub ? (const char *)zSub : "",-1);
	if( zSub ){
		xmlFree(zSub);
	}
	return PH7_OK;
}
/* DOMCharacterData::appendData(string $data): true -- raw bytes, no entity
 * parsing, which is why `appendData('&amp;')` stores those five characters. */
DOM_METHOD(vm_builtin_DOMCharacterData_appendData)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	int nData = 0;
	const char *zData = nArg > 0 ? ph7_value_to_string(apArg[0],&nData) : "";
	if( pNd ){
		xmlTextConcat((xmlNodePtr)pNd->pNode,(const xmlChar *)zData,nData);
	}
	if( !DomThisModern(pCtx) ){
		/* `Dom\\CharacterData::appendData()` is declared `void`; a native body
		 * that sets a result keeps it, so the true is the 2004 name's alone. */
		ph7_result_bool(pCtx,1);
	}
	return PH7_OK;
}
/*
 * The three writers, which php builds the same way: the head up to $offset, the
 * replacement, then whatever the count left of the tail.
 *
 * insertData is (offset, 0, data), deleteData is (offset, count, ""), and
 * replaceData is both -- php's own three bodies say the same thing three times.
 */
static int DomCharSplice(ph7_context *pCtx,ph7_int64 iOffset,ph7_int64 iCount,
	int bHasCount,const char *zData,int nData)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	xmlChar *zHead,*zTail = 0;
	int nLen,rc = PH7_OK;
	if( pNode == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pNode->content == 0 ){
		/* A writer normalizes the omitted-argument constructor's NULL content
		 * to "" and proceeds, php's own answer: `insertData(0,'i')` on a
		 * `new DOMComment()` writes "i", and its nodeValue reads "" after. */
		xmlNodeSetContent(pNode,(const xmlChar *)"");
	}
	/* insertData has no count and takes the unsigned bound; the two that DO
	 * take one take the signed bound. */
	if( DomCharRange(pCtx,pNode,&iOffset,&iCount,bHasCount,!bHasCount,
		DomThisModern(pCtx),&nLen,&rc) != 0 ){
		return rc;
	}
	if( iOffset + iCount > (ph7_int64)(sxu32)nLen ){
		iCount = (ph7_int64)(sxu32)nLen - iOffset;
	}
	zHead = iOffset > 0 ? xmlUTF8Strndup(pNode->content,(int)iOffset)
	                    : xmlStrdup((const xmlChar *)"");
	if( iOffset + iCount < (ph7_int64)nLen ){
		zTail = xmlUTF8Strsub(pNode->content,(int)(iOffset+iCount),
			(int)((ph7_int64)nLen - iOffset - iCount));
	}
	xmlNodeSetContent(pNode,zHead ? zHead : (const xmlChar *)"");
	if( nData > 0 ){
		xmlNodeAddContentLen(pNode,(const xmlChar *)zData,nData);
	}
	if( zTail ){
		xmlNodeAddContent(pNode,zTail);
	}
	if( zHead ){
		xmlFree(zHead);
	}
	if( zTail ){
		xmlFree(zTail);
	}
	if( !DomThisModern(pCtx) ){
		ph7_result_bool(pCtx,1);
	}
	return PH7_OK;
}
/* DOMCharacterData::insertData(int $offset, string $data): true */
DOM_METHOD(vm_builtin_DOMCharacterData_insertData)
{
	int nData = 0;
	const char *zData = nArg > 1 ? ph7_value_to_string(apArg[1],&nData) : "";
	return DomCharSplice(pCtx,nArg > 1 ? ph7_value_to_int64(apArg[0]) : 0,0,FALSE,zData,nData);
}
/* DOMCharacterData::deleteData(int $offset, int $count): true */
DOM_METHOD(vm_builtin_DOMCharacterData_deleteData)
{
	return DomCharSplice(pCtx,nArg > 1 ? ph7_value_to_int64(apArg[0]) : 0,
		nArg > 1 ? ph7_value_to_int64(apArg[1]) : 0,TRUE,"",0);
}
/* DOMCharacterData::replaceData(int $offset, int $count, string $data): true */
DOM_METHOD(vm_builtin_DOMCharacterData_replaceData)
{
	int nData = 0;
	const char *zData = nArg > 2 ? ph7_value_to_string(apArg[2],&nData) : "";
	return DomCharSplice(pCtx,nArg > 2 ? ph7_value_to_int64(apArg[0]) : 0,
		nArg > 2 ? ph7_value_to_int64(apArg[1]) : 0,TRUE,zData,nData);
}
/*
 * DOMText::splitText(int $offset): DOMText|false
 *
 * The receiver keeps the head and a SECOND node takes the tail, spliced in
 * right after it. Two details only the oracle states: an offset past the end is
 * plain `false` where a negative one is a ValueError, and splitting a CDATA
 * section produces a TEXT node -- so `<![CDATA[abcdef]]>` split at 2 serializes
 * as `<![CDATA[ab]]>cdef`.
 *
 * php 8.4's `Dom\Text::splitText(int $offset): Dom\Text` returns a node or
 * nothing, so its past-end answer cannot be `false`: it is an Index Size Error
 * there. The negative one stays a ValueError in both trees, and the sentence
 * names the class that DECLARED the method rather than the receiver's -- a
 * `Dom\CDATASection` is told about `Dom\Text::splitText()` and a
 * DOMCdataSection about `DOMText::splitText()`.
 */
DOM_METHOD(vm_builtin_DOMText_splitText)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	ph7_int64 iOffset = nArg > 0 ? ph7_value_to_int64(apArg[0]) : 0;
	int bModern = DomThisModern(pCtx);
	xmlChar *zHead,*zTail;
	xmlNodePtr pNew;
	int nLen;
	if( iOffset < 0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			bModern
			? "Dom\\Text::splitText(): Argument #1 ($offset) must be greater "
			  "than or equal to 0"
			: "DOMText::splitText(): Argument #1 ($offset) must be greater "
			  "than or equal to 0");
	}
	if( pNode == 0
	 || (pNode->type != XML_TEXT_NODE && pNode->type != XML_CDATA_SECTION_NODE) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pNode->content == 0 ){
		/* The omitted-argument constructor's node splits as "": both halves
		 * empty, php's answer. The split WRITES, so normalizing is its own. */
		xmlNodeSetContent(pNode,(const xmlChar *)"");
	}
	nLen = DomCharLength(pNode);
	if( iOffset > (ph7_int64)nLen ){
		if( bModern ){
			return DomThrow(pCtx,DOM_ERR_INDEX_SIZE);
		}
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zHead = xmlUTF8Strndup(pNode->content,(int)iOffset);
	zTail = xmlUTF8Strsub(pNode->content,(int)iOffset,(int)((ph7_int64)nLen - iOffset));
	xmlNodeSetContent(pNode,zHead ? zHead : (const xmlChar *)"");
	pNew = xmlNewDocText(pNode->doc,zTail ? zTail : (const xmlChar *)"");
	if( zHead ){
		xmlFree(zHead);
	}
	if( zTail ){
		xmlFree(zTail);
	}
	if( pNew == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pNode->parent ){
		/* Spliced by hand, as everything in this file is: xmlAddNextSibling
		 * MERGES two adjacent text nodes and frees one of them. */
		if( pNode->next ){
			DomLinkBefore(pNode->parent,pNew,pNode->next);
		}else{
			DomLinkLast(pNode->parent,pNew);
		}
	}else{
		DomOrphanAdd(pNd->pShell,pNew);
	}
	return DomResultNodeOf(pCtx,pNd,pNew);
}
/* DOMText::isWhitespaceInElementContent() and its 8.x rename
 * isElementContentWhitespace(): one body, libxml's blank-node test. */
DOM_METHOD(vm_builtin_DOMText_isWhitespace)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	ph7_result_bool(pCtx,pNd && xmlIsBlankNode((xmlNodePtr)pNd->pNode));
	return PH7_OK;
}

/* ===== C14N ===== */

/*
 * php canonicalizes a NODE by handing libxml the node SET an XPath produces
 * from it -- `(.//. | .//@* | .//namespace::*)` with the node as context -- and
 * a DOCUMENT by handing it no set at all, which is how a document's top-level
 * comments reach the output where a node's cannot. Running a VISIBILITY
 * callback instead (the shape this file had) is close but not the same: an
 * ATTRIBUTE canonicalizes to its own ` b="2"` under php, where a "keep the
 * target's subtree" callback answers the empty string.
 *
 * All four of php's parameters are read here. `$exclusive` picks Exclusive
 * C14N, `$withComments` keeps comments, `$xpath` REPLACES the default node set
 * with the caller's query (and may register prefixes for it), and `$nsPrefixes`
 * lists the namespace prefixes an exclusive canonicalization must declare even
 * where they are unused. Only the two bools were honoured before, so
 * `C14N(true)` -- the mode every XML-DSig signer asks for -- silently
 * canonicalized inclusively and produced bytes that will not verify.
 */

/* The `namespaces` sub-array of `$xpath`: prefix => URI, string pairs only. */
static int DomC14NRegisterNs(ph7_value *pKey,ph7_value *pVal,void *pUserData)
{
	xmlXPathContextPtr pXCtx = (xmlXPathContextPtr)pUserData;
	if( pKey && pVal && ph7_value_is_string(pKey) && ph7_value_is_string(pVal) ){
		xmlXPathRegisterNs(pXCtx,(const xmlChar *)ph7_value_to_string(pKey,0),
			(const xmlChar *)ph7_value_to_string(pVal,0));
	}
	return PH7_OK;
}
/*
 * The `$nsPrefixes` list, collected into the NULL-terminated array libxml
 * wants. Non-string entries are skipped, exactly as php skips them.
 *
 * The bytes are COPIED. ph7_array_walk hands its callback a temporary copy of
 * each value and releases it the moment the callback returns, so keeping the
 * pointer leaves a dangling one -- which libxml then compares against real
 * prefixes and matches at random, so `C14N(true,false,null,['u','p'])` declared
 * whichever prefix the freed memory happened to still read as.
 */
typedef struct DomC14NPrefixes DomC14NPrefixes;
struct DomC14NPrefixes {
	SyBlob sPool;    /* the prefix bytes, NUL-terminated one after another */
	SySet aOfs;      /* each prefix's offset into sPool */
	xmlChar **apPrefix;
};
static int DomC14NCollectPrefix(ph7_value *pKey,ph7_value *pVal,void *pUserData)
{
	DomC14NPrefixes *pList = (DomC14NPrefixes *)pUserData;
	SXUNUSED(pKey);
	if( pVal && ph7_value_is_string(pVal) ){
		sxu32 nOfs = SyBlobLength(&pList->sPool);
		int nByte = 0;
		const char *zVal = ph7_value_to_string(pVal,&nByte);
		SySetPut(&pList->aOfs,(const void *)&nOfs);
		SyBlobAppend(&pList->sPool,zVal,(sxu32)nByte);
		SyBlobAppend(&pList->sPool,"",1);
	}
	return PH7_OK;
}
/*
 * Is the node reachable from its document, rather than merely made by one?
 *
 * php's namespaced tree asks this before it canonicalizes anything, and "made
 * by" is not enough: a fresh node, a node lifted back out with removeChild, and
 * a whole subtree hanging off a DocumentFragment all carry a `doc` pointer and
 * none of them is in the document. Walking the parents to the document node is
 * the same question libxml's own node set would answer with "visible from
 * nowhere", only asked before the walk instead of after it.
 */
static int DomNodeIsAttached(xmlNodePtr pNode)
{
	xmlNodePtr p;
	for( p = pNode ; p ; p = p->parent ){
		if( p->type == XML_DOCUMENT_NODE || p->type == XML_HTML_DOCUMENT_NODE ){
			return 1;
		}
	}
	return 0;
}
/*
 * Canonicalize the receiver into *pzOut (xmlFree'd by the caller) and answer
 * its byte count, or -1 when php answers false/"" instead. *pRc carries a
 * refusal php raises before anything is written.
 *
 * iXPathPos is the 1-based position of `$xpath` in the CALLING method's
 * parameter list: 3 on C14N, 4 on C14NFile, and php's messages print it.
 */
static int DomC14NRun(ph7_context *pCtx,int nArg,ph7_value **apArg,int iXPathPos,
	const char *zFn,xmlChar **pzOut,int *pRc)
{
	char zGiven[64];
	ph7_vm *pVm = pCtx->pVm;
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	int iFirst = iXPathPos - 3;   /* index of $exclusive */
	int bExclusive = nArg > iFirst && ph7_value_to_bool(apArg[iFirst]);
	int bComments = nArg > iFirst+1 && ph7_value_to_bool(apArg[iFirst+1]);
	ph7_value *pXPath = (nArg > iFirst+2 && ph7_value_is_array(apArg[iFirst+2]))
		? apArg[iFirst+2] : 0;
	ph7_value *pPrefixes = (nArg > iFirst+3 && ph7_value_is_array(apArg[iFirst+3]))
		? apArg[iFirst+3] : 0;
	DomC14NPrefixes sPrefixes;
	xmlXPathContextPtr pXCtx = 0;
	xmlXPathObjectPtr pXObj = 0;
	xmlNodeSetPtr pSet = 0;
	sxu32 nMark,n;
	int nOut;
	DomNsHold sDefaults;
	DomNsHide sMinted,sParked;
	int bPrep = 0;
	DomNsHoldInit(&sDefaults);
	SyZero(&sMinted,sizeof(sMinted));
	SyZero(&sParked,sizeof(sParked));
	*pzOut = 0;
	sPrefixes.apPrefix = 0;
	SyBlobInit(&sPrefixes.sPool,&pVm->sAllocator);
	SySetInit(&sPrefixes.aOfs,&pVm->sAllocator,sizeof(sxu32));
	if( pNode == 0 ){
		nOut = -1;
		goto done;
	}
	/* php 8.4's tree refuses a detached node outright where the 2004 door
	 * canonicalizes it to the empty string. The refusal comes FIRST, ahead of
	 * every argument: a bad `$xpath` query and an inclusive-mode `$nsPrefixes`
	 * list both reach it without their own complaint in front. */
	if( DomThisModern(pCtx) && !DomNodeIsAttached(pNode) ){
		*pRc = DomThrowSentence(pCtx,DOM_ERR_HIERARCHY,
			"Canonicalization can only happen on nodes attached to a document.");
		nOut = -1;
		goto done;
	}
	if( pNode->doc == 0 ){
		/* php's plain Error, no DOM code: canonicalization asks libxml for the
		 * document's context, and a constructed node has none. */
		*pRc = PH7_VmThrowException(pCtx,"Error","Node must be associated with a document");
		nOut = -1;
		goto done;
	}
	/* Only php's namespaced tree resolves the namespaces this way; the 2004
	 * one canonicalizes the declarations exactly as they stand. php relinks
	 * BEFORE anything is evaluated, so the node set a node's canonicalization
	 * selects (its namespace nodes included) and a caller's $xpath query both
	 * see the declarations the run adds. */
	if( DomThisModern(pCtx) && xmlDocGetRootElement(pNode->doc) ){
		xmlNodePtr pRoot = xmlDocGetRootElement(pNode->doc);
		DomC14NHideMinted(&sMinted,pRoot);
		DomC14NHoldDefaults(&sDefaults,pRoot);
		DomC14NDeclareParked(&sParked,pRoot);
		bPrep = 1;
	}
	if( pXPath ){
		ph7_value *pQuery = ph7_array_fetch(pXPath,"query",(int)sizeof("query")-1);
		ph7_value *pNs;
		if( pQuery == 0 ){
			*pRc = PH7_VmThrowException(pCtx,"ValueError",
				"%s(): Argument #%d ($xpath) must have a \"query\" key",zFn,iXPathPos);
			nOut = -1;
			goto done;
		}
		if( !ph7_value_is_string(pQuery) ){
			*pRc = PH7_VmThrowException(pCtx,"TypeError",
				"%s(): Argument #%d ($xpath) \"query\" option must be a string, %s given",
				zFn,iXPathPos,VmValueGivenName(pQuery,zGiven,sizeof(zGiven)));
			nOut = -1;
			goto done;
		}
		pXCtx = xmlXPathNewContext(pNode->doc);
		if( pXCtx == 0 ){
			nOut = -1;
			goto done;
		}
		pXCtx->node = pNode;
		pNs = ph7_array_fetch(pXPath,"namespaces",(int)sizeof("namespaces")-1);
		if( pNs && ph7_value_is_array(pNs) ){
			ph7_array_walk(pNs,DomC14NRegisterNs,pXCtx);
		}
		nMark = PH7_LibxmlCaptureBegin(pVm);
		pXObj = xmlXPathEvalExpression((const xmlChar *)ph7_value_to_string(pQuery,0),pXCtx);
		/* php lets libxml's own complaint out first ("Invalid expression"), THEN
		 * raises its refusal, so the queue is flushed rather than dropped. */
		PH7_LibxmlCaptureEnd(pVm,nMark,zFn);
		pXCtx->node = 0;
	}else if( pNode->type != XML_DOCUMENT_NODE ){
		pXCtx = xmlXPathNewContext(pNode->doc);
		if( pXCtx == 0 ){
			nOut = -1;
			goto done;
		}
		pXCtx->node = pNode;
		nMark = PH7_LibxmlCaptureBegin(pVm);
		pXObj = xmlXPathEvalExpression(
			(const xmlChar *)"(.//. | .//@* | .//namespace::*)",pXCtx);
		PH7_LibxmlCaptureEnd(pVm,nMark,zFn);
		pXCtx->node = 0;
	}
	if( pXCtx ){
		if( pXObj == 0 || pXObj->type != XPATH_NODESET ){
			*pRc = PH7_VmThrowException(pCtx,"Error","XPath query did not return a nodeset");
			nOut = -1;
			goto done;
		}
		pSet = pXObj->nodesetval;
	}
	/* php reads `$nsPrefixes` only AFTER the query has been resolved, so a bad
	 * query's refusal reaches the caller with no notice in front of it. */
	if( pPrefixes ){
		if( bExclusive ){
			ph7_array_walk(pPrefixes,DomC14NCollectPrefix,&sPrefixes);
			n = SySetUsed(&sPrefixes.aOfs);
			if( n > 0 ){
				sPrefixes.apPrefix = (xmlChar **)SyMemBackendAlloc(&pVm->sAllocator,
					(sxu32)((n+1)*sizeof(xmlChar *)));
				if( sPrefixes.apPrefix == 0 ){
					nOut = -1;
					goto done;
				}
				/* Offsets, not pointers, until the pool has stopped growing. */
				for( n = 0 ; n < SySetUsed(&sPrefixes.aOfs) ; ++n ){
					sPrefixes.apPrefix[n] = (xmlChar *)SyBlobData(&sPrefixes.sPool)
						+ ((sxu32 *)SySetBasePtr(&sPrefixes.aOfs))[n];
				}
				sPrefixes.apPrefix[n] = 0;
			}
		}else{
			/* php's E_NOTICE, and the list is then ignored outright. */
			ph7_context_throw_error(pCtx,PH7_CTX_NOTICE,
				"Inclusive namespace prefixes only allowed in exclusive mode.");
		}
	}
	/* Canonicalized into an output buffer of our own rather than through
	 * xmlC14NDocDumpMemory, which is php's shape and one diagnostic quieter:
	 * that wrapper adds an "Internal error : saving doc to output buffer" of
	 * its own on top of libxml's real complaint, and php -- which drives the
	 * save itself -- never prints it. */
	{
		xmlBufferPtr pBuf = xmlBufferCreate();
		xmlOutputBufferPtr pOut = pBuf ? xmlOutputBufferCreateBuffer(pBuf,0) : 0;
		if( pOut == 0 ){
			if( pBuf ){
				xmlBufferFree(pBuf);
			}
			nOut = -1;
			goto done;
		}
		nMark = PH7_LibxmlCaptureBegin(pVm);
		nOut = xmlC14NDocSaveTo(pNode->doc,pSet,
			bExclusive ? XML_C14N_EXCLUSIVE_1_0 : XML_C14N_1_0,
			sPrefixes.apPrefix,bComments,pOut);
		PH7_LibxmlCaptureEnd(pVm,nMark,zFn);
		xmlOutputBufferFlush(pOut);
		if( nOut >= 0 ){
			const xmlChar *zBuf = xmlBufferContent(pBuf);
			nOut = (int)xmlBufferLength(pBuf);
			/* An EMPTY canonicalization is a real answer -- a detached node
			 * is visible from nowhere in the document -- so the bytes are
			 * always allocated, even when there are none. */
			*pzOut = xmlStrndup(zBuf ? zBuf : (const xmlChar *)"",nOut);
			if( *pzOut == 0 ){
				nOut = -1;
			}
		}
		xmlOutputBufferClose(pOut);
		xmlBufferFree(pBuf);
	}
	if( nOut < 0 && *pzOut ){
		xmlFree(*pzOut);
		*pzOut = 0;
	}
done:
	if( pXObj ){
		xmlXPathFreeObject(pXObj);
	}
	if( pXCtx ){
		xmlXPathFreeContext(pXCtx);
	}
	if( bPrep ){
		DomC14NUndeclareParked(&sParked);
		DomNsReleaseParked(&sDefaults);
		DomC14NShowMinted(&sMinted);
	}
	if( sPrefixes.apPrefix ){
		SyMemBackendFree(&pVm->sAllocator,(void *)sPrefixes.apPrefix);
	}
	SyBlobRelease(&sPrefixes.sPool);
	SySetRelease(&sPrefixes.aOfs);
	return nOut;
}
/*
 * DOMNode::C14N(bool $exclusive = false, bool $withComments = false,
 *               ?array $xpath = null, ?array $nsPrefixes = null): string|false
 *
 * FALSE when the canonicalization fails, which is the answer a signer has to
 * be able to tell from a document that canonicalizes to nothing: a detached
 * node and a fragment are both the EMPTY STRING (nothing of either is visible
 * from the document, and that is a real answer), while an entity REFERENCE
 * anywhere in the tree -- an ordinary document parsed without
 * `substituteEntities` -- is a refusal libxml states and php reports as false.
 * Answering "" for both signed the empty string instead of failing.
 */
DOM_METHOD(vm_builtin_DOMNode_C14N)
{
	xmlChar *zOut = 0;
	int rc = PH7_OK;
	int nOut = DomC14NRun(pCtx,nArg,apArg,3,"DOMNode::C14N",&zOut,&rc);
	if( rc != PH7_OK ){
		return rc;
	}
	if( nOut < 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_string(pCtx,(const char *)zOut,nOut);
	xmlFree(zOut);
	return PH7_OK;
}
/*
 * DOMNode::C14NFile(string $uri, bool $exclusive = false,
 *                   bool $withComments = false, ?array $xpath = null,
 *                   ?array $nsPrefixes = null): int|false
 *
 * The same canonicalization written to a destination instead of answered, and
 * the byte count rather than the bytes. The destination goes through the stream
 * layer -- php's libxml I/O is wired to php's streams, so `php://stdout` and a
 * userland wrapper are both valid here -- which is also where php's
 * "Failed to open stream" warning comes from.
 */
DOM_METHOD(vm_builtin_DOMNode_C14NFile)
{
	ph7_vm *pVm = pCtx->pVm;
	const ph7_io_stream *pStream;
	void *pHandle;
	xmlChar *zOut = 0;
	const char *zFile;
	int nFile = 0,nOut,rc = PH7_OK;
	zFile = nArg > 0 ? ph7_value_to_string(apArg[0],&nFile) : "";
	if( nFile != (int)SyStrlen(zFile) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"DOMNode::C14NFile(): Argument #1 ($uri) must not contain any null bytes");
	}
	if( nFile < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError","Path must not be empty");
	}
	nOut = DomC14NRun(pCtx,nArg,apArg,4,"DOMNode::C14NFile",&zOut,&rc);
	if( rc != PH7_OK ){
		return rc;
	}
	if( nOut < 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pStream = PH7_VmGetStreamDevice(pVm,&zFile,nFile);
	pHandle = (pStream && pStream->xWrite) ? PH7_StreamOpenHandle(pVm,pStream,zFile,
		PH7_IO_OPEN_WRONLY|PH7_IO_OPEN_CREATE|PH7_IO_OPEN_TRUNC,FALSE,0,FALSE,0,
		ph7_function_name(pCtx)) : 0;
	if( pHandle == 0 ){
		xmlFree(zOut);
		VfsThrowOpenWarning(pCtx,zFile);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nOut > 0 && pStream->xWrite(pHandle,(const void *)zOut,nOut) < 0 ){
		nOut = -1;
	}
	PH7_StreamCloseHandle(pStream,pHandle);
	xmlFree(zOut);
	if( nOut < 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_int(pCtx,nOut);
	return PH7_OK;
}
/*
 * DOMNode::__sleep(): array and DOMNode::__wakeup(): void
 *
 * php declares both on DOMNode and both do one thing: refuse. They are the
 * MECHANISM behind the refusal, not decoration -- `serialize()` finds `__sleep`
 * and `unserialize()` calls `__wakeup`, which is why a subclass that declares
 * its own escapes both. Without them, PHL refused serialize() from its own deny
 * handler (same sentence) but UNSERIALIZE went through in silence and handed
 * back a DOM object with no node behind it, which then answered nothing for
 * every property a program read off it.
 */
DOM_METHOD(vm_builtin_DOMNode_sleep)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pThis == 0 ){
		return PH7_OK;
	}
	return PH7_VmThrowException(pCtx,"Exception",
		"Serialization of '%z' is not allowed, unless serialization methods "
		"are implemented in a subclass",&pThis->pClass->sDisp);
}
DOM_METHOD(vm_builtin_DOMNode_wakeup)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pThis == 0 ){
		return PH7_OK;
	}
	return PH7_VmThrowException(pCtx,"Exception",
		"Unserialization of '%z' is not allowed, unless unserialization methods "
		"are implemented in a subclass",&pThis->pClass->sDisp);
}

/* ===== DOMNodeList and DOMNamedNodeMap ===== */

/*
 * A node list is one of three things, and which one it is decides both count()
 * and item(). Two of the three are LIVE views (they re-walk the tree on every
 * question, which is what makes getElementsByTagName track mutations); the third
 * is the document-order snapshot DOMXPath::query froze.
 */
#define DNL_CHILD 0   /* $node->childNodes */
#define DNL_GEBTN 1   /* getElementsByTagName($name) */
#define DNL_SNAP  2   /* DOMXPath::query() */
#define DNL_GEBTNNS 3 /* getElementsByTagNameNS($uri, $localName) */
/* ...and a NAMED map is one of two: an element's attribute list, or one of the
 * two DTD declaration TABLES, which are libxml hash tables rather than node
 * lists -- the reason a parameter entity, which is a child of the DTD like
 * every other declaration, is not in `entities`. */
#define DNL_ENTS  4   /* $doctype->entities */
#define DNL_NOTS  5   /* $doctype->notations */
/* ...and php 8.4's `children`, a third live view: the element-only half of
 * childNodes, which is a `Dom\HTMLCollection` and not a node list. */
#define DNL_ECHILD 6  /* $parent->children */
/* ...and the fourth live view, whose stored name is a whitespace-separated
 * SET rather than one name (DomGebcnMatch above owns that reading). */
#define DNL_GEBCN 7   /* getElementsByClassName($classNames) */
#define DNL_KIND  "__kind"
#define DNL_OWNER "__owner"
#define DNL_NAME  "__name"
#define DNL_URI   "__uri"
#define DNL_SNAP_SLOT "__snap"

/* The node a live list is a view OF. */
static phl_domnode * DomListOwner(ph7_class_instance *pList)
{
	return DomResOf(PH7_NativeAttrObj(pList,DNL_OWNER));
}
static ph7_hashmap * DomListSnap(ph7_class_instance *pList)
{
	ph7_value *pVal = PH7_NativeAttr(pList,DNL_SNAP_SLOT);
	if( pVal == 0 || (pVal->iFlags & MEMOBJ_HASHMAP) == 0 ){
		return 0;
	}
	return (ph7_hashmap *)pVal->x.pOther;
}
static int DomListCount(ph7_class_instance *pList)
{
	phl_domnode *pOwner;
	const char *zName,*zUri = 0;
	int nName,nUri = -1,iCount = 0;
	if( pList == 0 ){
		return 0;
	}
	if( PH7_NativeAttrInt(pList,DNL_KIND) == DNL_SNAP ){
		ph7_hashmap *pMap = DomListSnap(pList);
		return pMap ? (int)pMap->nEntry : 0;
	}
	pOwner = DomListOwner(pList);
	if( pOwner == 0 ){
		return 0;
	}
	if( PH7_NativeAttrInt(pList,DNL_KIND) == DNL_CHILD ){
		return DomChildCount((xmlNodePtr)pOwner->pNode,0);
	}
	if( PH7_NativeAttrInt(pList,DNL_KIND) == DNL_ECHILD ){
		return DomChildCount((xmlNodePtr)pOwner->pNode,1);
	}
	/* An empty declared string slot reads back as a NULL one, so the query
	 * `""` arrives here as zName == 0 with nName == 0 -- which is the
	 * no-token query, and matches nothing. */
	PH7_NativeAttrStr(pList,DNL_NAME,&zName,&nName);
	if( PH7_NativeAttrInt(pList,DNL_KIND) == DNL_GEBCN ){
		DomGebcnWalk((xmlNodePtr)pOwner->pNode,zName,nName,-1,&iCount);
		return iCount;
	}
	if( PH7_NativeAttrInt(pList,DNL_KIND) == DNL_GEBTNNS ){
		PH7_NativeAttrStr(pList,DNL_URI,&zUri,&nUri);
	}
	DomGebtnWalk((xmlNodePtr)pOwner->pNode,zUri,nUri,zName,nName,
		nUri < 0 && DomDocFlag(PH7_NativeAttrObj(pList,DOM_DOC),DOM_F_MODERN),-1,&iCount);
	return iCount;
}
/* The wrapper at one index, or NULL past the end. BORROWED, like every wrap. */
static ph7_class_instance * DomListItem(ph7_vm *pVm,ph7_class_instance *pList,int iIndex)
{
	ph7_class_instance *pDoc;
	phl_domnode *pOwner;
	xmlNodePtr pNode = 0;
	const char *zName,*zUri = 0;
	int nName,nUri = -1;
	if( pList == 0 || iIndex < 0 ){
		return 0;
	}
	pDoc = PH7_NativeAttrObj(pList,DOM_DOC);
	if( PH7_NativeAttrInt(pList,DNL_KIND) == DNL_SNAP ){
		ph7_hashmap *pMap = DomListSnap(pList);
		ph7_hashmap_node *pEntry = 0;
		ph7_value sKey,*pHit;
		phl_domnode *pRes;
		if( pMap == 0 ){
			return 0;
		}
		PH7_MemObjInitFromInt(&(*pVm),&sKey,(sxi64)iIndex);
		if( PH7_HashmapLookup(pMap,&sKey,&pEntry) != SXRET_OK ){
			pEntry = 0;
		}
		PH7_MemObjRelease(&sKey);
		pHit = pEntry ? HashmapExtractNodeValue(pEntry) : 0;
		if( pHit && (pHit->iFlags & MEMOBJ_OBJ) ){
			/* A namespace:: axis entry holds the DOMNameSpaceNode ITSELF (a
			 * fresh object per query, one object per list -- php's answer);
			 * the snapshot owns it, so this one is borrowed and referenced
			 * here to answer with the same contract DomWrap's does. */
			ph7_class_instance *pNs = (ph7_class_instance *)pHit->x.pOther;
			pNs->iRef++;
			return pNs;
		}
		pRes = (pHit && (pHit->iFlags & MEMOBJ_RES)) ? (phl_domnode *)pHit->x.pOther : 0;
		return pRes ? DomWrap(&(*pVm),pDoc,pRes->pShell,(xmlNodePtr)pRes->pNode) : 0;
	}
	pOwner = DomListOwner(pList);
	if( pOwner == 0 ){
		return 0;
	}
	if( PH7_NativeAttrInt(pList,DNL_KIND) == DNL_CHILD ){
		pNode = DomChildAt((xmlNodePtr)pOwner->pNode,iIndex);
	}else if( PH7_NativeAttrInt(pList,DNL_KIND) == DNL_ECHILD ){
		pNode = DomElemChildAt((xmlNodePtr)pOwner->pNode,iIndex);
	}else{
		PH7_NativeAttrStr(pList,DNL_NAME,&zName,&nName);
		if( PH7_NativeAttrInt(pList,DNL_KIND) == DNL_GEBCN ){
			pNode = DomGebcnWalk((xmlNodePtr)pOwner->pNode,zName,nName,iIndex,0);
			return DomWrap(&(*pVm),pDoc,pOwner->pShell,pNode);
		}
		if( PH7_NativeAttrInt(pList,DNL_KIND) == DNL_GEBTNNS ){
			PH7_NativeAttrStr(pList,DNL_URI,&zUri,&nUri);
		}
		pNode = DomGebtnWalk((xmlNodePtr)pOwner->pNode,zUri,nUri,zName,nName,
			nUri < 0 && DomDocFlag(pDoc,DOM_F_MODERN),iIndex,0);
	}
	return DomWrap(&(*pVm),pDoc,pOwner->pShell,pNode);
}
/*
 * Build one. pOwnerObj is the node the live view is of (NULL for a snapshot),
 * pSnap the frozen list (NULL otherwise). The caller owns the reference.
 */
static ph7_class_instance * DomNewCollection(ph7_vm *pVm,const char *zClass,
	ph7_class_instance *pDoc,int iKind,ph7_class_instance *pOwnerObj,
	const char *zName,const char *zUri,ph7_value *pSnap)
{
	ph7_class *pClass = PH7_VmExtractClass(&(*pVm),zClass,(sxu32)SyStrlen(zClass),FALSE,0);
	ph7_class_instance *pObj = pClass ? PH7_NewClassInstance(&(*pVm),pClass) : 0;
	if( pObj == 0 ){
		return 0;
	}
	PH7_NativeSetAttrInt(&(*pVm),pObj,DNL_KIND,iKind);
	PH7_NativeSetAttrObj(&(*pVm),pObj,DOM_DOC,pDoc);
	if( pOwnerObj ){
		PH7_NativeSetAttrObj(&(*pVm),pObj,DNL_OWNER,pOwnerObj);
	}
	if( zName ){
		PH7_NativeSetAttrStr(&(*pVm),pObj,DNL_NAME,zName,(int)SyStrlen(zName));
	}
	if( zUri ){
		PH7_NativeSetAttrStr(&(*pVm),pObj,DNL_URI,zUri,(int)SyStrlen(zUri));
	}
	if( pSnap ){
		ph7_value *pSlot = PH7_NativeAttr(pObj,DNL_SNAP_SLOT);
		if( pSlot ){
			PH7_MemObjStore(pSnap,pSlot);
		}
	}
	return pObj;
}
/* DOMNodeList::count(): int and ::item(int $index): ?DOMNode */
DOM_METHOD(vm_builtin_DOMNodeList_count)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	ph7_result_int(pCtx,DomListCount(PH7_ContextThis(pCtx)));
	return PH7_OK;
}
/*
 * The index both collections take, screened before it is narrowed.
 *
 * php's is a `int` position in a list that cannot hold more than INT_MAX
 * entries, so everything outside [0, INT_MAX] is out of range -- and the two
 * classes then disagree about what to DO with one: the list answers null and
 * the named map raises a ValueError naming the bound.  Narrowing first was a
 * silent wrong answer either way: `item(4294967296)` and `item(PHP_INT_MIN)`
 * truncate to 0 and answered the FIRST node of the collection.
 *
 * Answers 1 when the index is usable.
 */
#define DOM_INDEX_MAX 2147483647
static int DomCollectionIndex(int nArg,ph7_value **apArg,int *piIndex)
{
	ph7_int64 iWant = nArg > 0 ? ph7_value_to_int64(apArg[0]) : 0;
	*piIndex = 0;
	if( iWant < 0 || iWant > DOM_INDEX_MAX ){
		return 0;
	}
	*piIndex = (int)iWant;
	return 1;
}
DOM_METHOD(vm_builtin_DOMNodeList_item)
{
	int iIndex;
	if( !DomCollectionIndex(nArg,apArg,&iIndex) ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	return DomResultOwned(pCtx,DomListItem(pCtx->pVm,PH7_ContextThis(pCtx),iIndex));
}
/* php exposes `length` on both collections as a virtual property; the
 * property HOOK below turns each recognizer into php's read and has handlers. */
static int DomListProp(ph7_context *pCtx,const char *zName)
{
	if( DomNameIs(zName,"length") ){
		ph7_result_int(pCtx,DomListCount(PH7_ContextThis(pCtx)));
		return 1;
	}
	return 0;
}
/*
 * DOMNamedNodeMap: an element's attributes, keyed by name.
 *
 * It shares DOMNodeList's slots (the owner element in $__owner) but walks the
 * attribute list rather than the child list, so it gets its own two readers.
 */
/* Is this map one of the DTD DECLARATION tables rather than an element's
 * attribute list? The two are walked with entirely different machinery. */
/* Defined with the by-name lookup below: a collection has no receiver to read
 * the family off, so it reads the document it was made against. */
static int DomMapModern(ph7_class_instance *pMap);
static int DomMapIsTable(ph7_class_instance *pMap)
{
	sxi64 iKind = pMap ? PH7_NativeAttrInt(pMap,DNL_KIND) : (sxi64)DNL_CHILD;
	return iKind == DNL_ENTS || iKind == DNL_NOTS;
}
/*
 * The table itself, which is NULL for a doctype that declares nothing of that
 * kind: libxml allocates the hash only when the first declaration arrives, so
 * an absent table is an EMPTY map and not an error.
 */
static xmlHashTablePtr DomMapHash(ph7_class_instance *pMap,phl_domnode *pOwner)
{
	xmlDtdPtr pDtd = pOwner ? (xmlDtdPtr)pOwner->pNode : 0;
	if( !DomMapIsTable(pMap) || pDtd == 0
	 || (pDtd->type != XML_DTD_NODE && pDtd->type != XML_DOCUMENT_TYPE_NODE) ){
		return 0;
	}
	return (xmlHashTablePtr)(PH7_NativeAttrInt(pMap,DNL_KIND) == DNL_NOTS
		? pDtd->notations : pDtd->entities);
}
/*
 * A NOTATION declaration answered as a node.
 *
 * libxml's xmlNotation is `{name, PublicID, SystemID}` -- three strings and no
 * type field -- so it cannot be handed to anything that walks a node.  php
 * builds an entity-shaped stand-in around it (the two structs share their
 * header, which is why the same reader answers both) with NO document and NO
 * parent, and that absence is php-visible: a notation's `ownerDocument` is
 * null, its `isConnected` false and its `getRootNode()` itself.
 *
 * php builds a FRESH one per lookup and frees it with the object; PHL builds
 * one per declaration and keeps it on the document's shell, so the wrapper
 * identity every other node has holds here too (recorded: `$map->item(0) ===
 * $map->item(0)` is true here and false there).
 */
static xmlNodePtr DomNotationNode(phl_xmldoc *pShell,xmlNotationPtr pNot)
{
	xmlEntityPtr *apHave;
	xmlEntityPtr pNode;
	sxu32 n;
	if( pShell == 0 || pNot == 0 ){
		return 0;
	}
	apHave = (xmlEntityPtr *)SySetBasePtr(&pShell->aNotations);
	for( n = 0 ; n < SySetUsed(&pShell->aNotations) ; ++n ){
		if( apHave[n]->_private == (void *)pNot ){
			return (xmlNodePtr)apHave[n];
		}
	}
	pNode = (xmlEntityPtr)xmlMalloc(sizeof(xmlEntity));
	if( pNode == 0 ){
		return 0;
	}
	SyZero(pNode,sizeof(xmlEntity));
	pNode->type = XML_NOTATION_NODE;
	pNode->name = xmlStrdup(pNot->name);
	pNode->ExternalID = xmlStrdup(pNot->PublicID);
	pNode->SystemID = xmlStrdup(pNot->SystemID);
	/* The declaration this stands for, so a second lookup finds it again. */
	pNode->_private = (void *)pNot;
	if( SySetPut(&pShell->aNotations,(const void *)&pNode) != SXRET_OK ){
		if( pNode->name ){
			xmlFree((xmlChar *)pNode->name);
		}
		if( pNode->ExternalID ){
			xmlFree((xmlChar *)pNode->ExternalID);
		}
		if( pNode->SystemID ){
			xmlFree((xmlChar *)pNode->SystemID);
		}
		xmlFree(pNode);
		return 0;
	}
	return (xmlNodePtr)pNode;
}
/* The payload a table map hands back, as a node: an entity declaration IS one,
 * a notation declaration needs its stand-in. */
static xmlNodePtr DomTablePayload(ph7_class_instance *pMap,phl_domnode *pOwner,void *pPayload)
{
	if( pPayload == 0 ){
		return 0;
	}
	if( PH7_NativeAttrInt(pMap,DNL_KIND) == DNL_NOTS ){
		return DomNotationNode(pOwner->pShell,(xmlNotationPtr)pPayload);
	}
	return (xmlNodePtr)pPayload;
}
/*
 * php walks these tables with xmlHashScan and takes the n-th thing it is
 * handed, so the ORDER a map answers in is the hash's and not the document's.
 * The same walk, so the same order.
 */
typedef struct DomHashPick DomHashPick;
struct DomHashPick {
	int iWant;              /* index still to be stepped over */
	void *pHit;             /* the payload at index 0 of what is left */
};
static void DomHashPickOne(void *pPayload,void *pData,const xmlChar *zName)
{
	DomHashPick *pPick = (DomHashPick *)pData;
	SXUNUSED(zName);
	if( pPick->iWant > 0 ){
		pPick->iWant--;
	}else if( pPick->pHit == 0 ){
		pPick->pHit = pPayload;
	}
}
static void * DomHashAt(xmlHashTablePtr pTab,int iIndex)
{
	DomHashPick sPick;
	if( pTab == 0 || iIndex < 0 || iIndex >= xmlHashSize(pTab) ){
		return 0;
	}
	sPick.iWant = iIndex;
	sPick.pHit = 0;
	xmlHashScan(pTab,DomHashPickOne,&sPick);
	return sPick.pHit;
}
static ph7_class_instance * DomMapItem(ph7_vm *pVm,ph7_class_instance *pMap,int iIndex)
{
	phl_domnode *pOwner = pMap ? DomListOwner(pMap) : 0;
	xmlNodePtr pNode;
	if( pOwner == 0 || iIndex < 0 ){
		return 0;
	}
	if( DomMapIsTable(pMap) ){
		pNode = DomTablePayload(pMap,pOwner,DomHashAt(DomMapHash(pMap,pOwner),iIndex));
	}else{
		/* php 8.4's map answers the element's declarations and its attributes
		 * as one chain, each declaration where the element makes it; the 2004
		 * map lists no declaration at all, so it is libxml's list alone. */
		pNode = DomMapModern(pMap)
			? DomMapNodeAt(pOwner->pShell,(xmlNodePtr)pOwner->pNode,iIndex)
			: (xmlNodePtr)DomAttrAt((xmlNodePtr)pOwner->pNode,iIndex);
	}
	return DomWrap(&(*pVm),PH7_NativeAttrObj(pMap,DOM_DOC),pOwner->pShell,pNode);
}
static int DomMapCount(ph7_class_instance *pMap)
{
	phl_domnode *pOwner = pMap ? DomListOwner(pMap) : 0;
	if( DomMapIsTable(pMap) ){
		xmlHashTablePtr pTab = DomMapHash(pMap,pOwner);
		return pTab ? xmlHashSize(pTab) : 0;
	}
	if( pOwner == 0 ){
		return 0;
	}
	return DomAttrCount((xmlNodePtr)pOwner->pNode)
		+ (DomMapModern(pMap) ? DomNsMapCount((xmlNodePtr)pOwner->pNode) : 0);
}
DOM_METHOD(vm_builtin_DOMNamedNodeMap_count)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	ph7_result_int(pCtx,DomMapCount(PH7_ContextThis(pCtx)));
	return PH7_OK;
}
DOM_METHOD(vm_builtin_DOMNamedNodeMap_item)
{
	int iIndex;
	if( !DomCollectionIndex(nArg,apArg,&iIndex) ){
		/* The map REFUSES what the list answers null for, and names the bound. */
		return PH7_VmThrowException(pCtx,"ValueError",
			"DOMNamedNodeMap::item(): Argument #1 ($index) must be between 0 and %d",
			DOM_INDEX_MAX);
	}
	return DomResultOwned(pCtx,DomMapItem(pCtx->pVm,PH7_ContextThis(pCtx),iIndex));
}
/*
 * The by-NAME lookup, which `getNamedItem()` and the `$map['href']` subscript
 * share.
 *
 * The MAP asks libxml's name-only question, where DOMElement's own
 * getAttributeNode resolves the prefix: `getNamedItem('k')` finds the
 * namespaced `p:k` that `getAttribute('k')` does not. A DECLARATION table is
 * keyed by that name to begin with, so it is one lookup.
 */
/* A collection is not a node, so it has no receiver to read the family off:
 * the tree comes from the document it was made against, the way every other
 * live view reads its own. */
static int DomMapModern(ph7_class_instance *pMap)
{
	return pMap != 0 && DomDocFlag(PH7_NativeAttrObj(pMap,DOM_DOC),DOM_F_MODERN);
}
static ph7_class_instance * DomMapNamedIn(ph7_vm *pVm,ph7_class_instance *pMap,
	phl_domnode *pOwner,const char *zName);
static ph7_class_instance * DomMapNamed(ph7_vm *pVm,ph7_class_instance *pMap,const char *zName)
{
	phl_domnode *pOwner = pMap ? DomListOwner(pMap) : 0;
	SyBlob sFold;
	ph7_class_instance *pRes;
	if( pOwner == 0 ){
		return 0;
	}
	SyBlobInit(&sFold,&pVm->sAllocator);
	if( !DomMapIsTable(pMap) && DomMapModern(pMap)
	 && DomNodeIsHtmlNs((xmlNodePtr)pOwner->pNode)
	 && DomDocFlag(PH7_NativeAttrObj(pMap,DOM_DOC),DOM_F_HTML) ){
		/* The map's by-name door folds as the element's does: an HTML
		 * element in an HTML document is asked in ASCII lowercase, so
		 * `getNamedItem('FOO:BAR')` and `$attributes['XmLnS:foo']` find
		 * `foo:bar` and `xmlns:foo`. */
		const char *z;
		for( z = zName ; *z ; ++z ){
			char c = (*z >= 'A' && *z <= 'Z') ? (char)(*z - 'A' + 'a') : *z;
			SyBlobAppend(&sFold,(const void *)&c,1);
		}
		SyBlobNullAppend(&sFold);
		zName = (const char *)SyBlobData(&sFold);
	}
	pRes = DomMapNamedIn(pVm,pMap,pOwner,zName);
	SyBlobRelease(&sFold);
	return pRes;
}
static ph7_class_instance * DomMapNamedIn(ph7_vm *pVm,ph7_class_instance *pMap,
	phl_domnode *pOwner,const char *zName)
{
	xmlNodePtr pHit;
	if( DomMapIsTable(pMap) ){
		pHit = DomTablePayload(pMap,pOwner,
			xmlHashLookup(DomMapHash(pMap,pOwner),(const xmlChar *)zName));
	}else if( DomMapModern(pMap) ){
		/* A declaration is in this map under the name php spells it with, and
		 * ahead of the attributes -- so it is asked first. */
		xmlNsPtr pDecl = DomNsMapSpelt(DomNsDeclByName((xmlNodePtr)pOwner->pNode,zName,0));
		pHit = pDecl
			? (xmlNodePtr)DomNsAttr(pOwner->pShell,(xmlNodePtr)pOwner->pNode,pDecl)
			: (xmlNodePtr)DomAttrBySpec((xmlNodePtr)pOwner->pNode,zName);
	}else{
		pHit = (xmlNodePtr)DomAttrByLocal((xmlNodePtr)pOwner->pNode,zName);
	}
	if( pHit == 0 ){
		return 0;
	}
	return DomWrap(&(*pVm),PH7_NativeAttrObj(pMap,DOM_DOC),pOwner->pShell,pHit);
}
/* DOMNamedNodeMap::getNamedItem(string $qualifiedName): ?DOMAttr */
DOM_METHOD(vm_builtin_DOMNamedNodeMap_getNamedItem)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	const char *zName = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	return DomResultOwned(pCtx,DomMapNamed(pCtx->pVm,pThis,zName));
}
/* DOMNamedNodeMap::getNamedItemNS(?string $namespace, string $localName): ?DOMNode */
DOM_METHOD(vm_builtin_DOMNamedNodeMap_getNamedItemNS)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	phl_domnode *pOwner = pThis ? DomListOwner(pThis) : 0;
	const char *zLocal = nArg > 1 ? ph7_value_to_string(apArg[1],0) : "";
	const xmlChar *zUri = DomArgUri(nArg,apArg,0);
	/* A NULL namespace is the map's ANY here, not the element's "in no
	 * namespace": `$el->attributes->getNamedItemNS(null,'k')` answers a
	 * namespaced `p:k` where `$el->getAttributeNodeNS(null,'k')` answers null.
	 * An EMPTY namespace is neither -- it matches a URI no document has.
	 * A DECLARATION table has no namespaces at all and php reads right past
	 * the argument there: the URI decides nothing, the name decides
	 * everything. */
	xmlNodePtr pHit;
	if( zUri && zUri[0] == 0 && DomMapModern(pThis) ){
		/* ...in the 2004 map.  php 8.4's reads `''` as null, as every
		 * namespace argument on that tree does, so it is the same ANY. */
		zUri = 0;
	}
	if( pOwner == 0 ){
		pHit = 0;
	}else if( DomMapIsTable(pThis) ){
		pHit = DomTablePayload(pThis,pOwner,
			xmlHashLookup(DomMapHash(pThis,pOwner),(const xmlChar *)zLocal));
	}else if( zUri && DomMapModern(pThis) && DomUriIs((const char *)zUri,DOM_XMLNS_NS_URI) ){
		/* In php 8.4's map the xmlns namespace names the DECLARATIONS, and the
		 * local name is the prefix each declares -- `xmlns` naming the default
		 * one, which the element's own getAttributeNodeNS cannot reach in the
		 * 2004 tree. */
		xmlNsPtr pDecl = DomNsMapSpelt(DomNsDeclByLocal((xmlNodePtr)pOwner->pNode,zLocal));
		pHit = pDecl
			? (xmlNodePtr)DomNsAttr(pOwner->pShell,(xmlNodePtr)pOwner->pNode,pDecl)
			: 0;
	}else if( zUri ){
		pHit = (xmlNodePtr)DomAttrByNs((xmlNodePtr)pOwner->pNode,zUri,zLocal);
	}else if( DomMapModern(pThis) ){
		/* The map's ANY, which reads the whole QUALIFIED name -- so a
		 * declaration answers here under `xmlns:p` as it does by name. */
		xmlNsPtr pDecl = DomNsMapSpelt(DomNsDeclByName((xmlNodePtr)pOwner->pNode,zLocal,0));
		pHit = pDecl
			? (xmlNodePtr)DomNsAttr(pOwner->pShell,(xmlNodePtr)pOwner->pNode,pDecl)
			: (xmlNodePtr)DomAttrBySpec((xmlNodePtr)pOwner->pNode,zLocal);
	}else{
		pHit = (xmlNodePtr)DomAttrByLocal((xmlNodePtr)pOwner->pNode,zLocal);
	}
	if( pHit == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	return DomResultOwned(pCtx,DomWrap(pCtx->pVm,PH7_NativeAttrObj(pThis,DOM_DOC),
		pOwner->pShell,pHit));
}
static int DomMapProp(ph7_context *pCtx,const char *zName)
{
	if( DomNameIs(zName,"length") ){
		ph7_result_int(pCtx,DomMapCount(PH7_ContextThis(pCtx)));
		return 1;
	}
	return 0;
}
/*
 * `$list[0]`, `$map['href']` and `isset($list[0])` -- ph7_class::xDim for the
 * two collections, which are php's read_dimension / has_dimension handlers.
 *
 * php 8.3 gave both classes those handlers WITHOUT declaring ArrayAccess, so
 * `$list instanceof ArrayAccess` is FALSE there and the subscript reads anyway
 * -- which is how every modern DOM example is written, and which no interface
 * list can state. Only the READ half exists: a store, an append and an unset
 * are all `Cannot use object of type C as array`, which is what the opcode
 * answers for a class carrying no ArrayAccess.
 *
 * What an offset MEANS is one rule for both classes, and it is not the array
 * one. A STRING that STARTS with a number is an INDEX -- `"1x"` is 1 and
 * `" 2 "` is 2, silently, php's is_numeric_string with errors allowed -- and
 * one that does not is a NAME, which the list has no door for at all (so
 * `$list['x']` is null even on a document whose child element is named x).
 * Every other offset type takes the ordinary int cast, warning exactly where
 * php's `(int)` warns (`$map[new stdClass]` is index 1 and a warning).
 *
 * Then the two classes DISAGREE about an index outside [0, INT_MAX]: the list
 * answers null and the map raises `item()`'s own ValueError -- worded the way
 * php words it with no function frame active to name the argument, so the
 * `DOMNamedNodeMap::item(): Argument #1 ($index) ` head is not there. isset()
 * never refuses: php asks has_dimension, and that one answers a plain false.
 */
/*
 * Classify one offset. Answers 1 for a NAME (pScratch holds the string), 0 for
 * an INDEX in *piIndex. Works on a COPY: the conversion is destructive, the
 * caller's offset must survive it (empty() asks the same offset twice), and
 * php's own `$map[$k]` leaves $k alone. The caller releases pScratch.
 */
static int DomDimClassify(ph7_vm *pVm,ph7_value *pOffset,ph7_value *pScratch,sxi64 *piIndex)
{
	PH7_MemObjInit(&(*pVm),pScratch);
	PH7_MemObjStore(pOffset,pScratch);
	*piIndex = 0;
	if( (pScratch->iFlags & MEMOBJ_STRING) && !PH7_MemObjStringNumericPrefix(pScratch,0) ){
		return 1; /* a NAME: the caller reads the bytes out of the copy */
	}
	/* php reads an int out of every other offset type -- null is 0, a bool its
	 * value, a float truncated, an array 0 or 1 by emptiness, an object 1 behind
	 * `could not be converted to int`. The cast is what hands back the reference
	 * an object / array copy took (MemObjIntValue unrefs before it overwrites the
	 * type in place), so the release below has only a string blob left to free. */
	PH7_MemObjWarnIntCast(pScratch);
	*piIndex = ph7_value_to_int64(pScratch);
	return 0;
}
/* Hand the hook's answer back: the node, or nothing at all for a miss (which
 * the caller initialized NULL, and which isset() reads as false). Consumes the
 * reference DomWrap handed the caller. */
static void DomDimAnswer(ph7_vm *pVm,PH7_NativeDimCtx *pCtx,ph7_class_instance *pHit)
{
	ph7_value sVal;
	if( pCtx->iMode == PH7_NATIVE_DIM_ISSET ){
		pCtx->pResult->x.iVal = pHit ? 1 : 0;
		MemObjSetType(pCtx->pResult,MEMOBJ_BOOL);
		if( pHit ){
			PH7_ClassInstanceUnref(pHit);
		}
		return;
	}
	if( pHit == 0 ){
		return;
	}
	PH7_MemObjInit(&(*pVm),&sVal);
	sVal.x.pOther = pHit;
	sVal.iFlags = MEMOBJ_OBJ;
	PH7_MemObjStore(&sVal,pCtx->pResult);   /* takes its own reference */
	PH7_ClassInstanceUnref(pHit);           /* ...and ours goes back */
}
/* php's refusal for the keyless spelling (`$list[][1] = v`), which reaches the
 * handler with no offset at all. The 2004 classes word it as an access, the
 * namespaced ones as an append -- each family's read_dimension has its own. */
static void DomDimNoOffsetEx(ph7_class_instance *pThis,PH7_NativeDimCtx *pCtx,int bModern)
{
	SyString *pName = &pThis->pClass->sName;
	pCtx->zThrowClass = "Error";
	if( bModern ){
		SyBufferFormat(pCtx->zThrowMsg,sizeof(pCtx->zThrowMsg),
			"Cannot append to %.*s",(int)pName->nByte,pName->zString);
	}else{
		SyBufferFormat(pCtx->zThrowMsg,sizeof(pCtx->zThrowMsg),
			"Cannot access %.*s without offset",(int)pName->nByte,pName->zString);
	}
}
static void DomDimNoOffset(ph7_class_instance *pThis,PH7_NativeDimCtx *pCtx)
{
	DomDimNoOffsetEx(pThis,pCtx,FALSE);
}
/* The collection's by-NAME walk is the standard's id-then-name one and is
 * written with `Dom\HTMLCollection` below; the handler here needs it. */
static ph7_class_instance * DomCollectionNamed(ph7_vm *pVm,ph7_class_instance *pColl,
	const char *zKey);
/* ===== the namespaced collections' OWN dimension rules =====
 *
 * php 8.4 gave `Dom\NodeList`, `Dom\NamedNodeMap`, `Dom\DtdNamedNodeMap` and
 * `Dom\HTMLCollection` handlers of their own rather than the 2004 classes', and
 * the two differ in both directions -- swept over every offset type on both
 * families:
 *
 *   - The 2004 classes take php's ordinary offset cast, so `null`, `false` and
 *     `[1]` all become an integer index and answer null. The namespaced four
 *     REFUSE every one of those: `Cannot access offset of type null on
 *     Dom\NodeList`, and `... in isset or empty` for the isset face, which is
 *     the one wording that does not name the class.
 *   - `DOMNamedNodeMap[-1]` raises the ValueError its item() raises; the
 *     namespaced maps answer null to the same subscript and keep the refusal on
 *     the METHOD alone. `Dom\NamedNodeMap::item(-1)` still throws.
 *
 * What a namespaced offset may be: an int, a float (truncated, so `[1.9]` is
 * index 1 and `[-1.9]` is -1 -> null), and for the three by-NAME collections a
 * string. A LIST refuses a string outright unless it is php's canonical integer
 * spelling -- `'12'` and `'-1'` are indices, while `'007'`, `'+1'`, `' 1'`,
 * `'-0'` and `'9223372036854775808'` are refused as strings, which is
 * _zend_handle_numeric_str_ex's rule and not a numeric-prefix one.
 */
static int DomModernIntStr(ph7_value *pOffset,sxi64 *piIndex)
{
	const char *zIn,*zEnd;
	int nLen;
	sxi64 iVal = 0;
	int bNeg = 0;
	zIn = ph7_value_to_string(pOffset,&nLen);
	if( nLen < 1 ){
		return 0;
	}
	zEnd = &zIn[nLen];
	if( zIn[0] == '-' ){
		bNeg = 1;
		zIn++;
	}
	if( zIn >= zEnd ){
		return 0;
	}
	/* A leading zero disqualifies unless the WHOLE key is "0" -- so "-0", "00"
	 * and "007" stay strings, exactly as they stay string ARRAY keys. */
	if( zIn[0] == '0' && nLen > 1 ){
		return 0;
	}
	while( zIn < zEnd ){
		if( !SyisDigit(zIn[0]) ){
			return 0;
		}
		/* Overflow is a refusal, not a saturation: php's rule only says yes to
		 * what fits, which is why '9223372036854775808' is a string. */
		if( iVal > (SXI64_HIGH - 9) / 10 ){
			return 0;
		}
		iVal = iVal * 10 + (zIn[0] - '0');
		zIn++;
	}
	*piIndex = bNeg ? -iVal : iVal;
	return 1;
}
/*
 * Classify a namespaced collection's offset. Answers 1 for an INDEX (written to
 * *piIndex), 2 for a NAME the caller reads out of *pScratch, and 0 when the
 * offset's type is refused -- with the refusal already worded into pCtx.
 */
#define DOM_MODERN_INDEX 1
#define DOM_MODERN_NAME  2
static int DomModernDimClassify(ph7_vm *pVm,ph7_class_instance *pThis,
	PH7_NativeDimCtx *pCtx,ph7_value *pScratch,sxi64 *piIndex,int bByName)
{
	ph7_value *pOffset = pCtx->pOffset;
	SyString *pClass = &pThis->pClass->sName;
	const char *zType;
	*piIndex = 0;
	if( pOffset->iFlags & MEMOBJ_INT ){
		*piIndex = pOffset->x.iVal;
		return DOM_MODERN_INDEX;
	}
	if( pOffset->iFlags & MEMOBJ_REAL ){
		*piIndex = (sxi64)pOffset->rVal;
		return DOM_MODERN_INDEX;
	}
	if( pOffset->iFlags & MEMOBJ_STRING ){
		if( DomModernIntStr(pOffset,piIndex) ){
			return DOM_MODERN_INDEX;
		}
		if( bByName ){
			PH7_MemObjInit(&(*pVm),pScratch);
			PH7_MemObjStore(pOffset,pScratch);
			return DOM_MODERN_NAME;
		}
		zType = "string";
	}else if( pOffset->iFlags & MEMOBJ_OBJ ){
		/* php names the CLASS, as get_debug_type() does. */
		ph7_class_instance *pInst = (ph7_class_instance *)pOffset->x.pOther;
		SyString *pName = pInst && pInst->pClass ? &pInst->pClass->sName : 0;
		pCtx->zThrowClass = "TypeError";
		if( pCtx->iMode == PH7_NATIVE_DIM_ISSET ){
			SyBufferFormat(pCtx->zThrowMsg,sizeof(pCtx->zThrowMsg),
				"Cannot access offset of type %z in isset or empty",pName);
		}else{
			SyBufferFormat(pCtx->zThrowMsg,sizeof(pCtx->zThrowMsg),
				"Cannot access offset of type %z on %z",pName,pClass);
		}
		return 0;
	}else{
		zType = ph7_type_name(pOffset);
	}
	pCtx->zThrowClass = "TypeError";
	if( pCtx->iMode == PH7_NATIVE_DIM_ISSET ){
		SyBufferFormat(pCtx->zThrowMsg,sizeof(pCtx->zThrowMsg),
			"Cannot access offset of type %s in isset or empty",zType);
	}else{
		SyBufferFormat(pCtx->zThrowMsg,sizeof(pCtx->zThrowMsg),
			"Cannot access offset of type %s on %z",zType,pClass);
	}
	return 0;
}
/* The namespaced LIST and COLLECTION: index-only and index-or-name, over the
 * same two walks their 2004 counterparts use. */
static void DomModernDim(ph7_vm *pVm,ph7_class_instance *pThis,PH7_NativeDimCtx *pCtx,
	int bByName,int bMapWalk)
{
	ph7_value sKey;
	sxi64 iIndex;
	int iKind;
	if( pCtx->iMode != PH7_NATIVE_DIM_READ && pCtx->iMode != PH7_NATIVE_DIM_ISSET ){
		return;   /* see DomListDim: the write side is php's generic sentence */
	}
	if( pCtx->pOffset == 0 ){
		DomDimNoOffsetEx(pThis,pCtx,TRUE);
		return;
	}
	iKind = DomModernDimClassify(&(*pVm),pThis,pCtx,&sKey,&iIndex,bByName);
	if( iKind == 0 ){
		return;   /* the offset's TYPE is refused, and the refusal is worded */
	}
	if( iKind == DOM_MODERN_NAME ){
		ph7_class_instance *pHit = bMapWalk
			? DomMapNamed(&(*pVm),pThis,ph7_value_to_string(&sKey,0))
			: DomCollectionNamed(&(*pVm),pThis,ph7_value_to_string(&sKey,0));
		DomDimAnswer(&(*pVm),pCtx,pHit);
		PH7_MemObjRelease(&sKey);
		return;
	}
	/* No range REFUSAL here, unlike DomMapDim: the namespaced maps answer null
	 * to an out-of-range subscript and keep the ValueError on item(). */
	if( iIndex < 0 || iIndex > DOM_INDEX_MAX ){
		return;
	}
	DomDimAnswer(&(*pVm),pCtx,bMapWalk
		? DomMapItem(&(*pVm),pThis,(int)iIndex)
		: DomListItem(&(*pVm),pThis,(int)iIndex));
}
static void DomModernListDim(ph7_vm *pVm,ph7_class_instance *pThis,PH7_NativeDimCtx *pCtx)
{
	DomModernDim(&(*pVm),pThis,pCtx,0,0);
}
static void DomModernCollDim(ph7_vm *pVm,ph7_class_instance *pThis,PH7_NativeDimCtx *pCtx)
{
	DomModernDim(&(*pVm),pThis,pCtx,1,0);
}
static void DomModernMapDim(ph7_vm *pVm,ph7_class_instance *pThis,PH7_NativeDimCtx *pCtx)
{
	DomModernDim(&(*pVm),pThis,pCtx,1,1);
}
static void DomListDim(ph7_vm *pVm,ph7_class_instance *pThis,PH7_NativeDimCtx *pCtx)
{
	ph7_value sKey;
	sxi64 iIndex;
	int bNamed;
	if( pCtx->iMode != PH7_NATIVE_DIM_READ && pCtx->iMode != PH7_NATIVE_DIM_ISSET ){
		/* The WRITE modes only ask for a refusal WORDING, and these two classes
		 * have none of their own: php answers `Cannot use object of type C as
		 * array` for a store, an append and an unset, which is what the caller
		 * formats when the hook declines. */
		return;
	}
	if( pCtx->pOffset == 0 ){
		DomDimNoOffset(pThis,pCtx);
		return;
	}
	bNamed = DomDimClassify(&(*pVm),pCtx->pOffset,&sKey,&iIndex);
	PH7_MemObjRelease(&sKey);
	if( bNamed || iIndex < 0 || iIndex > DOM_INDEX_MAX ){
		return; /* a name the list cannot answer, or an index it answers null to */
	}
	DomDimAnswer(&(*pVm),pCtx,DomListItem(&(*pVm),pThis,(int)iIndex));
}
static void DomMapDim(ph7_vm *pVm,ph7_class_instance *pThis,PH7_NativeDimCtx *pCtx)
{
	ph7_value sKey;
	sxi64 iIndex;
	int bNamed;
	if( pCtx->iMode != PH7_NATIVE_DIM_READ && pCtx->iMode != PH7_NATIVE_DIM_ISSET ){
		return;   /* see DomListDim: the write side is php's generic sentence */
	}
	if( pCtx->pOffset == 0 ){
		DomDimNoOffset(pThis,pCtx);
		return;
	}
	bNamed = DomDimClassify(&(*pVm),pCtx->pOffset,&sKey,&iIndex);
	if( bNamed ){
		DomDimAnswer(&(*pVm),pCtx,DomMapNamed(&(*pVm),pThis,ph7_value_to_string(&sKey,0)));
		PH7_MemObjRelease(&sKey);
		return;
	}
	PH7_MemObjRelease(&sKey);
	if( iIndex < 0 || iIndex > DOM_INDEX_MAX ){
		/* The range is screened BEFORE the map is looked at, so a map with no
		 * owner at all -- `(new DOMNamedNodeMap())[-1]` -- refuses too. */
		if( pCtx->iMode == PH7_NATIVE_DIM_READ ){
			pCtx->zThrowClass = "ValueError";
			SyBufferFormat(pCtx->zThrowMsg,sizeof(pCtx->zThrowMsg),
				"must be between 0 and %d",DOM_INDEX_MAX);
		}
		return;
	}
	DomDimAnswer(&(*pVm),pCtx,DomMapItem(&(*pVm),pThis,(int)iIndex));
}
/*
 * Both collections are IteratorAggregates, as php's are -- the chunk made
 * DOMNodeList an `Iterator` with its own cursor (so `$list instanceof Iterator`
 * was true where php says false) and gave DOMNamedNodeMap no iteration at all,
 * which meant `foreach ($el->attributes as $a)` walked the map's own private
 * slots instead of the attributes.
 *
 * The cursor lives in the shared InternalIterator (oo_native.c); a vtable states
 * only how to REACH a position. DOMNodeList keys by index, DOMNamedNodeMap by
 * attribute name, which is what php answers for each.
 */
static void DomIterSettle(ph7_vm *pVm,ph7_class_instance *pIt,int bNamed)
{
	ph7_class_instance *pSrc = PH7_NativeAttrObj(pIt,PH7_NATIVE_IT_SRC);
	sxi64 iPos = PH7_NativeAttrInt(pIt,PH7_NATIVE_IT_POS);
	ph7_class_instance *pCur;
	pCur = bNamed ? DomMapItem(&(*pVm),pSrc,(int)iPos) : DomListItem(&(*pVm),pSrc,(int)iPos);
	if( pCur == 0 ){
		PH7_NativeSetAttrBool(&(*pVm),pIt,PH7_NATIVE_IT_DONE,1);
		return;
	}
	PH7_NativeSetAttrObj(&(*pVm),pIt,PH7_NATIVE_IT_CUR,pCur);
	PH7_ClassInstanceUnref(pCur);   /* the slot took its own; pCur lives on it */
	if( bNamed ){
		phl_domnode *pNd = DomResOf(pCur);
		xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
		const char *zKey = (pNode && pNode->name) ? (const char *)pNode->name : "";
		/* The key is the name the map is KEYED by, which is the tree's by-name
		 * rule and not the node's identity: `p:b` walks past as `b` on the 2004
		 * map and as `p:b` on php 8.4's. */
		if( pNode && pNode->ns && pNode->ns->prefix && DomMapModern(pSrc) ){
			SyBlob sQ;
			SyBlobInit(&sQ,&pVm->sAllocator);
			SyBlobFormat(&sQ,"%s:%s",(const char *)pNode->ns->prefix,zKey);
			PH7_NativeSetAttrStr(&(*pVm),pIt,PH7_NATIVE_IT_KEY,
				(const char *)SyBlobData(&sQ),(int)SyBlobLength(&sQ));
			SyBlobRelease(&sQ);
		}else{
			PH7_NativeSetAttrStr(&(*pVm),pIt,PH7_NATIVE_IT_KEY,zKey,(int)SyStrlen(zKey));
		}
	}else{
		PH7_NativeSetAttrInt(&(*pVm),pIt,PH7_NATIVE_IT_KEY,iPos);
	}
	PH7_NativeSetAttrBool(&(*pVm),pIt,PH7_NATIVE_IT_DONE,0);
}
static void DomListRewind(ph7_vm *pVm,ph7_class_instance *pIt)
{
	PH7_NativeSetAttrInt(&(*pVm),pIt,PH7_NATIVE_IT_POS,0);
	DomIterSettle(&(*pVm),pIt,0);
}
/*
 * The 2004 tree's two LINKED walks. php steps a childNodes list or an
 * attribute map by the current node's `next` -- not by index, which is what
 * every other list (and every list of php 8.4's tree) does -- so a walk whose
 * current node is removed ends there, and one whose earlier sibling is removed
 * carries on to the current node's real successor under the next key.
 * Answers 1 when it settled the cursor itself.
 */
static int DomIterLinkedNext(ph7_vm *pVm,ph7_class_instance *pIt,int bNamed)
{
	ph7_class_instance *pSrc = PH7_NativeAttrObj(pIt,PH7_NATIVE_IT_SRC);
	ph7_class_instance *pCurObj,*pNextObj;
	phl_domnode *pCurNd;
	xmlNodePtr pNext;
	sxi64 iPos;
	if( pSrc == 0 ){
		return 0;
	}
	if( bNamed ){
		if( DomMapIsTable(pSrc) || DomMapModern(pSrc) ){
			return 0;
		}
	}else if( PH7_NativeAttrInt(pSrc,DNL_KIND) != DNL_CHILD
	 || DomDocFlag(PH7_NativeAttrObj(pSrc,DOM_DOC),DOM_F_MODERN) ){
		return 0;
	}
	pCurObj = PH7_NativeAttrObj(pIt,PH7_NATIVE_IT_CUR);
	pCurNd = pCurObj ? DomResOf(pCurObj) : 0;
	if( pCurNd == 0 || pCurNd->pNode == 0 ){
		return 0;
	}
	iPos = PH7_NativeAttrInt(pIt,PH7_NATIVE_IT_POS) + 1;
	PH7_NativeSetAttrInt(&(*pVm),pIt,PH7_NATIVE_IT_POS,iPos);
	pNext = ((xmlNodePtr)pCurNd->pNode)->next;
	pNextObj = pNext ? DomWrap(&(*pVm),PH7_NativeAttrObj(pSrc,DOM_DOC),pCurNd->pShell,pNext) : 0;
	if( pNextObj == 0 ){
		PH7_NativeSetAttrBool(&(*pVm),pIt,PH7_NATIVE_IT_DONE,1);
		return 1;
	}
	PH7_NativeSetAttrObj(&(*pVm),pIt,PH7_NATIVE_IT_CUR,pNextObj);
	PH7_ClassInstanceUnref(pNextObj);   /* the slot took its own */
	if( bNamed ){
		const char *zKey = pNext->name ? (const char *)pNext->name : "";
		PH7_NativeSetAttrStr(&(*pVm),pIt,PH7_NATIVE_IT_KEY,zKey,(int)SyStrlen(zKey));
	}else{
		PH7_NativeSetAttrInt(&(*pVm),pIt,PH7_NATIVE_IT_KEY,iPos);
	}
	PH7_NativeSetAttrBool(&(*pVm),pIt,PH7_NATIVE_IT_DONE,0);
	return 1;
}
/* php's move_forward advances only from a current object that still has its
 * node: one an XInclude pass cut loose ends the walk there. */
static int DomIterCurGone(ph7_vm *pVm,ph7_class_instance *pIt)
{
	ph7_class_instance *pCur = PH7_NativeAttrObj(pIt,PH7_NATIVE_IT_CUR);
	phl_domnode *pNd;
	if( pCur == 0 || PH7_NativeAttr(pCur,DOM_RES) == 0 ){
		return 0;
	}
	pNd = DomResOf(pCur);
	if( pNd != 0 && pNd->pNode != 0 ){
		return 0;
	}
	PH7_NativeSetAttrBool(&(*pVm),pIt,PH7_NATIVE_IT_DONE,1);
	return 1;
}
static void DomListNext(ph7_vm *pVm,ph7_class_instance *pIt)
{
	if( DomIterCurGone(&(*pVm),pIt) ){
		return;
	}
	if( DomIterLinkedNext(&(*pVm),pIt,0) ){
		return;
	}
	PH7_NativeSetAttrInt(&(*pVm),pIt,PH7_NATIVE_IT_POS,
		PH7_NativeAttrInt(pIt,PH7_NATIVE_IT_POS) + 1);
	DomIterSettle(&(*pVm),pIt,0);
}
static void DomMapRewind(ph7_vm *pVm,ph7_class_instance *pIt)
{
	PH7_NativeSetAttrInt(&(*pVm),pIt,PH7_NATIVE_IT_POS,0);
	DomIterSettle(&(*pVm),pIt,1);
}
static void DomMapNext(ph7_vm *pVm,ph7_class_instance *pIt)
{
	if( DomIterCurGone(&(*pVm),pIt) ){
		return;
	}
	if( DomIterLinkedNext(&(*pVm),pIt,1) ){
		return;
	}
	PH7_NativeSetAttrInt(&(*pVm),pIt,PH7_NATIVE_IT_POS,
		PH7_NativeAttrInt(pIt,PH7_NATIVE_IT_POS) + 1);
	DomIterSettle(&(*pVm),pIt,1);
}
/* php's dom iterator funcs carry no rewind: a walk that has moved cannot be
 * restarted through its InternalIterator (bug79852's IteratorIterator). */
static const PH7_NativeIterVtab sDomListIterVtab = { DomListRewind, DomListNext, 0, 0, 1 };
static const PH7_NativeIterVtab sDomMapIterVtab  = { DomMapRewind,  DomMapNext, 0, 0, 1 };
/* Both getIterator()s: a fresh InternalIterator per call, as php's are. */
DOM_METHOD(vm_builtin_Dom_getIterator)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	ph7_class_instance *pIt;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pThis == 0 ){
		return PH7_OK;
	}
	pIt = PH7_NativeIteratorNew(pCtx->pVm,pThis);
	if( pIt == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	PH7_NativeResultObject(pCtx,pIt);
	return PH7_OK;
}

/* ===== php 8.4's Dom\ namespace: the collection half =====
 *
 * php 8.4 re-faces ext/dom under a `Dom\` namespace whose classes are declared,
 * typed and named the way the DOM standard writes them rather than the way the
 * 2004 binding did. The node classes are the bulk of it; the three names here
 * are the ones that stand on their own -- two pure interfaces, and a collection
 * whose bare instance is a complete object in php:
 *
 *     var_dump(new Dom\HTMLCollection());   // object(Dom\HTMLCollection)#1 (1) { ["length"]=> int(0) }
 *
 * `Dom\HTMLCollection` therefore ships whole: it wears DOMNodeList's slot layout
 * (rule: a live view is of an $__owner, wrapped against a $__doc), so the walk
 * that fills it is the one the node classes bring with them, and an instance with
 * no owner -- the only one obtainable until they land -- answers 0/null/empty,
 * which is exactly what php answers for the same object.
 *
 * The two interfaces state php's abstract signatures verbatim. Their parameter
 * and return types name `Dom\Node`, `Dom\Element` and `Dom\NodeList`, which do
 * not exist yet; that is not a forward declaration problem in either engine,
 * because a type in a signature is resolved when a call is checked against it
 * and an interface method is never called.
 */
/* An element is "in the HTML namespace" only when it carries a namespace whose
 * URI is that one. A no-namespace element is NOT in it -- an unprefixed <a> in
 * a plain XML document answers false here, and that is the whole reason a
 * `name=` on it is not a key. */
static int DomNodeIsHtmlNs(xmlNodePtr pNode)
{
	return pNode && pNode->ns && pNode->ns->href
		&& xmlStrEqual(pNode->ns->href,(const xmlChar *)DOM_XHTML_NS);
}
/* The same question about the SVG namespace. */
static int DomNodeIsSvgNs(xmlNodePtr pNode)
{
	return pNode && pNode->ns && pNode->ns->href
		&& xmlStrEqual(pNode->ns->href,(const xmlChar *)DOM_SVG_NS);
}
/* Does one element answer to `zKey` under the collection rule? */
static int DomNamedAttrHit(xmlNodePtr pNode,const char *zAttr,const char *zKey)
{
	xmlChar *zVal = xmlGetNoNsProp(pNode,(const xmlChar *)zAttr);
	int bHit = 0;
	if( zVal ){
		sxu32 nKey = (sxu32)SyStrlen(zKey);
		bHit = SyStrlen((const char *)zVal) == nKey
			&& SyStrncmp((const char *)zVal,zKey,nKey) == 0;
		xmlFree(zVal);
	}
	return bHit;
}
/*
 * Dom\HTMLCollection::namedItem(): the standard's rule, which is not
 * DOMNamedNodeMap's -- a *collection* is keyed by the `id` attribute of the
 * elements in it, and falls back to `name`. It walks the collection rather than
 * a node's attribute list, so it is its own reader, and it is the single reader
 * behind all three doors: the method, `$col[$key]` and `isset($col[$key])`.
 *
 * Two rules the phrase "falls back to `name`" hides, both swept from php:
 *
 *   - The fallback is on a MISMATCH, not on an absence. An element that has an
 *     `id` which is not the key is still asked for its `name`; only an `id`
 *     that MATCHES ends the walk. So <e id="x" name="y"> answers to both keys.
 *   - `name` keys only an element in the HTML namespace. In an XML document
 *     that is the prefixed one, so <d name="n"/> under no namespace answers to
 *     nothing while <h:c name="n"/> answers -- and `id` keys either.
 *
 * php's own walk over `$element->children` does not terminate when the first
 * child node is an element that does not match (its iterator refuses to advance
 * off the head of the list), so that one collection hangs there and cannot be
 * used as an oracle. Ours walks the collection by index and answers.
 */
static ph7_class_instance * DomCollectionNamed(ph7_vm *pVm,ph7_class_instance *pColl,
	const char *zKey)
{
	int nItem,i;
	if( pColl == 0 || zKey == 0 || zKey[0] == 0 ){
		return 0;
	}
	nItem = DomListCount(pColl);
	for( i = 0 ; i < nItem ; ++i ){
		ph7_class_instance *pItem = DomListItem(&(*pVm),pColl,i);
		phl_domnode *pNd = pItem ? DomResOf(pItem) : 0;
		xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
		if( pNode == 0 || pNode->type != XML_ELEMENT_NODE ){
			continue;
		}
		if( DomNamedAttrHit(pNode,"id",zKey) ){
			return pItem;
		}
		if( DomNodeIsHtmlNs(pNode) && DomNamedAttrHit(pNode,"name",zKey) ){
			return pItem;
		}
	}
	return 0;
}
/*
 * The namespaced maps' item(). php's ValueError names the DECLARING class --
 * a userland subclass of Dom\DtdNamedNodeMap still reads
 * `Dom\DtdNamedNodeMap::item()` -- so each row states its own name rather
 * than reading it off $this.
 */
static int DomModernMapItem(ph7_context *pCtx,int nArg,ph7_value **apArg,const char *zClass)
{
	int iIndex;
	if( !DomCollectionIndex(nArg,apArg,&iIndex) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s::item(): Argument #1 ($index) must be between 0 and %d",
			zClass,DOM_INDEX_MAX);
	}
	return DomResultOwned(pCtx,DomMapItem(pCtx->pVm,PH7_ContextThis(pCtx),iIndex));
}
DOM_METHOD(vm_builtin_DomNamedNodeMap_item)
{
	return DomModernMapItem(pCtx,nArg,apArg,"Dom\\NamedNodeMap");
}
DOM_METHOD(vm_builtin_DomDtdNamedNodeMap_item)
{
	return DomModernMapItem(pCtx,nArg,apArg,"Dom\\DtdNamedNodeMap");
}
DOM_METHOD(vm_builtin_DomHTMLCollection_namedItem)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	const char *zKey = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	return DomResultOwned(pCtx,DomCollectionNamed(pCtx->pVm,pThis,zKey));
}

/* ===== Dom\TokenList: an element's `class` attribute as an ordered set =====
 *
 * php 8.4's `Dom\Element::$classList` is a live view of ONE attribute, read
 * and written through the DOM standard's "ordered set" grammar rather than as
 * a string. Four rules, all measured against php and none of them guessable:
 *
 *   - The parse splits on ASCII whitespace, which is space, `\t`, `\n`, `\f`
 *     and `\r` and NOTHING else -- a vertical tab is an ordinary token byte
 *     and U+00A0 is too, so `class="\x0bx"` is the single token `\x0bx`.
 *   - The set is UNIQUE: `class=" x  y x z "` has length 3, and `x` is at
 *     index 0 alone.
 *   - Every mutator re-SERIALIZES the whole set back over the attribute, so a
 *     `remove()` of a token that was never there still rewrites ` a  a  b ` as
 *     `a b`. The two exceptions are the ones the standard returns early from,
 *     and they leave the raw bytes alone: `toggle($t, true)` on a token
 *     already present, and a `replace()` whose token is not there.
 *   - That rewrite does not CREATE the attribute: an element with no `class`
 *     whose set ends up empty keeps none. `$list->value = ''` is the other
 *     door and does create it, because the value setter writes bytes.
 *
 * The list is the ELEMENT's -- `$e->classList === $e->classList` in php --
 * so the element parks the one it minted. It parks it BORROWED, the way the
 * document's identity cache holds a wrapper: the list holds a reference to
 * its element and the element holds only the address back, so the pair is
 * not a cycle and the list's own release takes the entry out again.
 */
/* (DOM_TLIST and DOM_CLIST, the two parking slots, are defined with the clone
 * hooks above, which forget them on a copy.) */
/*
 * The set is carried as its own serialization -- the tokens joined by single
 * spaces -- because that is what a mutator has to write back anyway, and the
 * membership test a unique append needs is the same walk the reader makes.
 */
/* Append a token to the set unless it is already in it. */
static void DomTokAppend(SyBlob *pSet,const char *zTok,int nTok)
{
	if( DomTokHas((const char *)SyBlobData(pSet),(int)SyBlobLength(pSet),zTok,nTok) ){
		return;
	}
	if( SyBlobLength(pSet) > 0 ){
		SyBlobAppend(pSet," ",sizeof(char));
	}
	SyBlobAppend(pSet,zTok,(sxu32)nTok);
}
/* The element behind a list, and its `class` attribute's bytes. The attribute
 * is read with libxml's no-namespace getter, so an `n:class` in some other
 * namespace is not this list's attribute -- php's answer too. */
static xmlNodePtr DomTokNode(ph7_class_instance *pThis)
{
	ph7_value *pVal = pThis ? PH7_NativeAttr(pThis,DNL_OWNER) : 0;
	ph7_class_instance *pOwner = (pVal && (pVal->iFlags & MEMOBJ_OBJ))
		? (ph7_class_instance *)pVal->x.pOther : 0;
	phl_domnode *pNd = pOwner ? DomResOf(pOwner) : 0;
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	return (pNode && pNode->type == XML_ELEMENT_NODE) ? pNode : 0;
}
/* Is the attribute THERE at all? The update steps below turn on this and not
 * on the value, which is why an empty `class=""` survives a remove(). */
static int DomTokHasAttr(xmlNodePtr pNode)
{
	xmlAttrPtr pAttr;
	for( pAttr = pNode ? pNode->properties : 0 ; pAttr ; pAttr = pAttr->next ){
		if( pAttr->ns == 0 && pAttr->name
		 && SyStrncmp((const char *)pAttr->name,"class",sizeof("class")) == 0 ){
			return 1;
		}
	}
	return 0;
}
/* The raw attribute bytes into a blob; empty when the attribute is absent. */
static void DomTokValue(ph7_vm *pVm,xmlNodePtr pNode,SyBlob *pOut)
{
	xmlChar *zVal = pNode ? xmlGetNoNsProp(pNode,(const xmlChar *)"class") : 0;
	SyBlobInit(pOut,&pVm->sAllocator);
	if( zVal ){
		SyBlobAppend(pOut,(const char *)zVal,(sxu32)SyStrlen((const char *)zVal));
		xmlFree(zVal);
	}
}
/* The unique set of the element's tokens, serialized. */
static void DomTokSet(ph7_vm *pVm,xmlNodePtr pNode,SyBlob *pSet)
{
	SyBlob sRaw;
	const char *zTok;
	int nTok,iOff = 0,nRaw;
	const char *zRaw;
	DomTokValue(&(*pVm),pNode,&sRaw);
	zRaw = (const char *)SyBlobData(&sRaw);
	nRaw = (int)SyBlobLength(&sRaw);
	SyBlobInit(pSet,&pVm->sAllocator);
	while( DomTokNext(zRaw,nRaw,&iOff,&zTok,&nTok) ){
		DomTokAppend(pSet,zTok,nTok);
	}
	SyBlobRelease(&sRaw);
}
/*
 * The standard's "update steps", which every mutator ends with: write the
 * serialized set back -- unless the element never had the attribute and the
 * set is empty, in which case nothing is written and none is created.
 */
static void DomTokUpdate(xmlNodePtr pNode,SyBlob *pSet)
{
	if( pNode == 0 ){
		return;
	}
	if( SyBlobLength(pSet) < 1 && !DomTokHasAttr(pNode) ){
		return;
	}
	SyBlobNullAppend(pSet);
	DomSetPropGoing(pNode,0,(const xmlChar *)"class");
	xmlSetProp(pNode,(const xmlChar *)"class",(const xmlChar *)SyBlobData(pSet));
}
/*
 * Every token a mutator is GIVEN is screened first, and the whole argument
 * list before any of it is applied -- `add('ok','')` adds nothing. The two
 * refusals are php's, under the level-2 codes its own DOMException carries.
 */
static int DomTokScreen(ph7_context *pCtx,int iFrom,int nArg,ph7_value **apArg)
{
	int i;
	for( i = iFrom ; i < nArg ; ++i ){
		int nTok = 0,j;
		const char *zTok = ph7_value_to_string(apArg[i],&nTok);
		if( nTok < 1 ){
			return DomThrowSentence(pCtx,DOM_ERR_SYNTAX,
				"The empty string is not a valid token");
		}
		for( j = 0 ; j < nTok ; ++j ){
			if( DomTokIsWs(zTok[j]) ){
				return DomThrowSentence(pCtx,DOM_ERR_INVALID_CHAR,
					"The token must not contain any ASCII whitespace");
			}
		}
	}
	return PH7_OK;
}
/* Dom\TokenList::count(): int -- and the reader $length answers through it. */
static int DomTokCount(ph7_vm *pVm,ph7_class_instance *pThis)
{
	SyBlob sSet;
	const char *zTok;
	int nTok,iOff = 0,nCount = 0;
	DomTokSet(&(*pVm),DomTokNode(pThis),&sSet);
	while( DomTokNext((const char *)SyBlobData(&sSet),(int)SyBlobLength(&sSet),
		&iOff,&zTok,&nTok) ){
		++nCount;
	}
	SyBlobRelease(&sSet);
	return nCount;
}
DOM_METHOD(vm_builtin_DomTokenList_count)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	ph7_result_int(pCtx,DomTokCount(pCtx->pVm,PH7_ContextThis(pCtx)));
	return PH7_OK;
}
/* Dom\TokenList::item(int $index): ?string. Out of range is null on either
 * side -- this class states no ValueError, where the two named maps do. */
static int DomTokItem(ph7_context *pCtx,ph7_int64 iWant)
{
	SyBlob sSet;
	const char *zTok;
	int nTok,iOff = 0;
	ph7_int64 i = 0;
	int bHit = 0;
	DomTokSet(pCtx->pVm,DomTokNode(PH7_ContextThis(pCtx)),&sSet);
	while( DomTokNext((const char *)SyBlobData(&sSet),(int)SyBlobLength(&sSet),
		&iOff,&zTok,&nTok) ){
		if( i == iWant ){
			ph7_result_string(pCtx,zTok,nTok);
			bHit = 1;
			break;
		}
		++i;
	}
	SyBlobRelease(&sSet);
	if( !bHit ){
		ph7_result_null(pCtx);
	}
	return PH7_OK;
}
DOM_METHOD(vm_builtin_DomTokenList_item)
{
	return DomTokItem(pCtx,nArg > 0 ? ph7_value_to_int64(apArg[0]) : 0);
}
/* Dom\TokenList::contains(string $token): bool -- no screen at all: the empty
 * string and a token with a space in it are simply not members. */
DOM_METHOD(vm_builtin_DomTokenList_contains)
{
	SyBlob sSet;
	int nTok = 0;
	const char *zTok = nArg > 0 ? ph7_value_to_string(apArg[0],&nTok) : "";
	DomTokSet(pCtx->pVm,DomTokNode(PH7_ContextThis(pCtx)),&sSet);
	ph7_result_bool(pCtx,nTok > 0
		&& DomTokHas((const char *)SyBlobData(&sSet),(int)SyBlobLength(&sSet),zTok,nTok));
	SyBlobRelease(&sSet);
	return PH7_OK;
}
/* Dom\TokenList::add(string ...$tokens): void */
DOM_METHOD(vm_builtin_DomTokenList_add)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	xmlNodePtr pNode = DomTokNode(pThis);
	SyBlob sSet;
	int i;
	if( DomTokScreen(pCtx,0,nArg,apArg) != PH7_OK ){
		return PH7_OK;
	}
	DomTokSet(pCtx->pVm,pNode,&sSet);
	for( i = 0 ; i < nArg ; ++i ){
		int nTok = 0;
		const char *zTok = ph7_value_to_string(apArg[i],&nTok);
		DomTokAppend(&sSet,zTok,nTok);
	}
	DomTokUpdate(pNode,&sSet);
	SyBlobRelease(&sSet);
	return PH7_OK;
}
/* Dom\TokenList::remove(string ...$tokens): void */
DOM_METHOD(vm_builtin_DomTokenList_remove)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	xmlNodePtr pNode = DomTokNode(pThis);
	SyBlob sRaw,sSet;
	const char *zTok,*zRaw;
	int nTok,iOff = 0,nRaw;
	if( DomTokScreen(pCtx,0,nArg,apArg) != PH7_OK ){
		return PH7_OK;
	}
	DomTokValue(pCtx->pVm,pNode,&sRaw);
	zRaw = (const char *)SyBlobData(&sRaw);
	nRaw = (int)SyBlobLength(&sRaw);
	SyBlobInit(&sSet,&pCtx->pVm->sAllocator);
	while( DomTokNext(zRaw,nRaw,&iOff,&zTok,&nTok) ){
		int i,bDrop = 0;
		for( i = 0 ; i < nArg && !bDrop ; ++i ){
			int nDrop = 0;
			const char *zDrop = ph7_value_to_string(apArg[i],&nDrop);
			bDrop = nDrop == nTok && SyMemcmp(zDrop,zTok,(sxu32)nTok) == 0;
		}
		if( !bDrop ){
			DomTokAppend(&sSet,zTok,nTok);
		}
	}
	DomTokUpdate(pNode,&sSet);
	SyBlobRelease(&sSet);
	SyBlobRelease(&sRaw);
	return PH7_OK;
}
/*
 * Dom\TokenList::toggle(string $token, ?bool $force = null): bool
 *
 * The standard's four arms, and only two of them write. `toggle($t, true)` on
 * a token already in the set returns true having touched nothing -- so the
 * raw bytes keep their whitespace, where a toggle that DOES add re-serializes.
 */
DOM_METHOD(vm_builtin_DomTokenList_toggle)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	xmlNodePtr pNode = DomTokNode(pThis);
	SyBlob sSet;
	int nTok = 0,bHas,bForce = 0,bHasForce = 0;
	const char *zTok;
	if( DomTokScreen(pCtx,0,nArg > 1 ? 1 : nArg,apArg) != PH7_OK ){
		return PH7_OK;
	}
	zTok = nArg > 0 ? ph7_value_to_string(apArg[0],&nTok) : "";
	if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		bHasForce = 1;
		bForce = ph7_value_to_bool(apArg[1]) != 0;
	}
	DomTokSet(pCtx->pVm,pNode,&sSet);
	bHas = DomTokHas((const char *)SyBlobData(&sSet),(int)SyBlobLength(&sSet),zTok,nTok);
	if( bHas && (!bHasForce || !bForce) ){
		/* Remove it: rebuild the set without it. */
		SyBlob sKeep;
		const char *zCur;
		int nCur,iOff = 0;
		SyBlobInit(&sKeep,&pCtx->pVm->sAllocator);
		while( DomTokNext((const char *)SyBlobData(&sSet),(int)SyBlobLength(&sSet),
			&iOff,&zCur,&nCur) ){
			if( nCur != nTok || SyMemcmp(zCur,zTok,(sxu32)nTok) != 0 ){
				DomTokAppend(&sKeep,zCur,nCur);
			}
		}
		DomTokUpdate(pNode,&sKeep);
		SyBlobRelease(&sKeep);
		ph7_result_bool(pCtx,0);
	}else if( !bHas && (!bHasForce || bForce) ){
		DomTokAppend(&sSet,zTok,nTok);
		DomTokUpdate(pNode,&sSet);
		ph7_result_bool(pCtx,1);
	}else{
		/* The two early returns: nothing is written, not even a re-serialize. */
		ph7_result_bool(pCtx,bHas);
	}
	SyBlobRelease(&sSet);
	return PH7_OK;
}
/*
 * Dom\TokenList::replace(string $token, string $newToken): bool
 *
 * In PLACE, and the set stays unique: `a b c` with `b` replaced by `c` is
 * `a c`, because the substitution runs before the uniqueness does. A token
 * that is not there is false and leaves the attribute's bytes alone.
 */
DOM_METHOD(vm_builtin_DomTokenList_replace)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	xmlNodePtr pNode = DomTokNode(pThis);
	SyBlob sSet,sOut;
	const char *zOld,*zNew,*zCur;
	int nOld = 0,nNew = 0,nCur,iOff = 0;
	if( DomTokScreen(pCtx,0,nArg > 2 ? 2 : nArg,apArg) != PH7_OK ){
		return PH7_OK;
	}
	zOld = nArg > 0 ? ph7_value_to_string(apArg[0],&nOld) : "";
	zNew = nArg > 1 ? ph7_value_to_string(apArg[1],&nNew) : "";
	DomTokSet(pCtx->pVm,pNode,&sSet);
	if( !DomTokHas((const char *)SyBlobData(&sSet),(int)SyBlobLength(&sSet),zOld,nOld) ){
		SyBlobRelease(&sSet);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	while( DomTokNext((const char *)SyBlobData(&sSet),(int)SyBlobLength(&sSet),
		&iOff,&zCur,&nCur) ){
		if( nCur == nOld && SyMemcmp(zCur,zOld,(sxu32)nOld) == 0 ){
			DomTokAppend(&sOut,zNew,nNew);
		}else{
			DomTokAppend(&sOut,zCur,nCur);
		}
	}
	DomTokUpdate(pNode,&sOut);
	SyBlobRelease(&sOut);
	SyBlobRelease(&sSet);
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * Dom\TokenList::supports(string $token): bool
 *
 * The standard asks the attribute for its "supported tokens" and `class` has
 * none, so php's only answer here is the refusal -- a TypeError and not a
 * DOMException, naming the attribute rather than the argument.
 */
DOM_METHOD(vm_builtin_DomTokenList_supports)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	return PH7_VmThrowException(pCtx,"TypeError",
		"Attribute \"class\" does not define any supported tokens");
}
/* The walk: index => token, over the unique set, re-read at every step so a
 * mutation inside the loop shows -- php's live view. */
static void DomTokIterSettle(ph7_vm *pVm,ph7_class_instance *pIt)
{
	ph7_class_instance *pSrc = PH7_NativeAttrObj(pIt,PH7_NATIVE_IT_SRC);
	ph7_int64 iPos = PH7_NativeAttrInt(pIt,PH7_NATIVE_IT_POS);
	SyBlob sSet;
	const char *zTok;
	int nTok,iOff = 0;
	ph7_int64 i = 0;
	int bHit = 0;
	DomTokSet(&(*pVm),DomTokNode(pSrc),&sSet);
	while( DomTokNext((const char *)SyBlobData(&sSet),(int)SyBlobLength(&sSet),
		&iOff,&zTok,&nTok) ){
		if( i == iPos ){
			PH7_NativeSetAttrStr(&(*pVm),pIt,PH7_NATIVE_IT_CUR,zTok,nTok);
			bHit = 1;
			break;
		}
		++i;
	}
	SyBlobRelease(&sSet);
	if( !bHit ){
		PH7_NativeSetAttrBool(&(*pVm),pIt,PH7_NATIVE_IT_DONE,1);
		return;
	}
	PH7_NativeSetAttrInt(&(*pVm),pIt,PH7_NATIVE_IT_KEY,iPos);
	PH7_NativeSetAttrBool(&(*pVm),pIt,PH7_NATIVE_IT_DONE,0);
}
static void DomTokRewind(ph7_vm *pVm,ph7_class_instance *pIt)
{
	PH7_NativeSetAttrInt(&(*pVm),pIt,PH7_NATIVE_IT_POS,0);
	DomTokIterSettle(&(*pVm),pIt);
}
static void DomTokNextStep(ph7_vm *pVm,ph7_class_instance *pIt)
{
	PH7_NativeSetAttrInt(&(*pVm),pIt,PH7_NATIVE_IT_POS,
		PH7_NativeAttrInt(pIt,PH7_NATIVE_IT_POS) + 1);
	DomTokIterSettle(&(*pVm),pIt);
}
static const PH7_NativeIterVtab sDomTokIterVtab = { DomTokRewind, DomTokNextStep, 0, 0, 0 };
/*
 * The element's parked list, minted on the first read.
 *
 * The element holds the ADDRESS and not a reference, so the two objects are
 * not a cycle; the list's release below takes the entry out again, and a read
 * after that mints a fresh one -- which nothing can observe, because there is
 * no surviving list to compare it against.
 */
static ph7_class_instance * DomTokListOf(ph7_vm *pVm,ph7_class_instance *pElem)
{
	ph7_class_instance *pList;
	ph7_class *pClass;
	ph7_value *pSlot = pElem ? PH7_NativeAttr(pElem,DOM_TLIST) : 0;
	if( pSlot && (pSlot->iFlags & MEMOBJ_INT) && pSlot->x.iVal != 0 ){
		pList = (ph7_class_instance *)(sxuptr)pSlot->x.iVal;
		pList->iRef++;   /* the caller owns one, as it does of a fresh list */
		return pList;
	}
	pClass = PH7_VmExtractClass(&(*pVm),"Dom\\TokenList",
		(sxu32)SyStrlen("Dom\\TokenList"),FALSE,0);
	pList = pClass ? PH7_NewClassInstance(&(*pVm),pClass) : 0;
	if( pList == 0 ){
		return 0;
	}
	PH7_NativeSetAttrObj(&(*pVm),pList,DNL_OWNER,pElem);
	PH7_NativeSetAttrInt(&(*pVm),pElem,DOM_TLIST,(sxi64)(sxuptr)pList);
	return pList;
}
/* ph7_class::xRelease for the list: drop the element's borrowed entry. */
static void DomTokRelease(ph7_vm *pVm,ph7_class_instance *pThis)
{
	ph7_class_instance *pOwner = PH7_NativeAttrObj(pThis,DNL_OWNER);
	ph7_value *pSlot = pOwner ? PH7_NativeAttr(pOwner,DOM_TLIST) : 0;
	SXUNUSED(pVm);
	if( pSlot && (pSlot->iFlags & MEMOBJ_INT)
	 && pSlot->x.iVal == (sxi64)(sxuptr)pThis ){
		pSlot->x.iVal = 0;
	}
}
/*
 * The parent's parked `children`, minted on the first read.
 *
 * php answers the SAME collection every time -- `$e->children === $e->children`
 * is true where `$e->childNodes === $e->childNodes` is false, and
 * getElementsByTagName mints a fresh list per call -- so this one is remembered
 * on the node it is a view of. The parking is the token list's exactly: the
 * parent holds the ADDRESS and not a reference, so the pair is not a cycle, and
 * the release below takes the entry out again.
 */
static ph7_class_instance * DomChildrenOf(ph7_vm *pVm,ph7_class_instance *pThis,
	ph7_class_instance *pDoc)
{
	ph7_class_instance *pList;
	ph7_value *pSlot = pThis ? PH7_NativeAttr(pThis,DOM_CLIST) : 0;
	if( pSlot && (pSlot->iFlags & MEMOBJ_INT) && pSlot->x.iVal != 0 ){
		pList = (ph7_class_instance *)(sxuptr)pSlot->x.iVal;
		pList->iRef++;   /* the caller owns one, as it does of a fresh list */
		return pList;
	}
	pList = DomNewCollection(&(*pVm),"Dom\\HTMLCollection",pDoc,DNL_ECHILD,
		pThis,0,0,0);
	if( pList == 0 ){
		return 0;
	}
	PH7_NativeSetAttrInt(&(*pVm),pThis,DOM_CLIST,(sxi64)(sxuptr)pList);
	return pList;
}
/* ph7_class::xRelease for the collection. Only a parked `children` has an entry
 * to drop; getElementsByTagName's lists are minted per call and own none. */
static void DomCollRelease(ph7_vm *pVm,ph7_class_instance *pThis)
{
	ph7_class_instance *pOwner;
	ph7_value *pSlot;
	SXUNUSED(pVm);
	if( PH7_NativeAttrInt(pThis,DNL_KIND) != DNL_ECHILD ){
		return;
	}
	pOwner = PH7_NativeAttrObj(pThis,DNL_OWNER);
	pSlot = pOwner ? PH7_NativeAttr(pOwner,DOM_CLIST) : 0;
	if( pSlot && (pSlot->iFlags & MEMOBJ_INT)
	 && pSlot->x.iVal == (sxi64)(sxuptr)pThis ){
		pSlot->x.iVal = 0;
	}
}

/* ===== DOMXPath ===== */

/* The prefix => URI table registerNamespace() feeds, replayed onto the fresh
 * evaluation context each query. Hidden slot, materialized by DomXPathSlotMap
 * below with the same three moves the document's identity cache needs. */
#define XP_NSREG "__nsreg"
/* php declares `document` and `registerNodeNamespaces` VIRTUAL -- its object holds
 * neither, and both are read_property handlers -- so the two values live in hidden
 * slots and the class declares the php-visible names with no storage at all. */
#define XP_DOC   "__xdoc"
#define XP_NSDEF "__xnsdef"
/* How many evaluations of THIS object are running: a PHP callback inside one
 * may not reconstruct the object under it (php's evaluation_depth). */
#define XP_DEPTH "__xdepth"
/*
 * DOMXPath::quote(string $str): string  (static, php 8.4)
 *
 * XPath 1.0 has no escape inside a string literal, so a value is quotable
 * only with the quote character it does not contain: no `'` and it goes in
 * single quotes, no `"` in double ones, and a value carrying BOTH becomes a
 * `concat()` of runs, split by the rule stated at the loop below. php's
 * algorithm exactly, and its output byte for byte.
 */
DOM_METHOD(vm_builtin_DOMXPath_quote)
{
	int nStr = 0;
	const char *zStr = nArg > 0 ? ph7_value_to_string(apArg[0],&nStr) : "";
	int bSq = 0,bDq = 0,i;
	SyBlob sOut;
	for( i = 0 ; i < nStr ; ++i ){
		if( zStr[i] == '\'' ){
			bSq = 1;
		}else if( zStr[i] == '"' ){
			bDq = 1;
		}
	}
	if( !bSq ){
		ph7_result_string_format(pCtx,"'%.*s'",nStr,zStr);
		return PH7_OK;
	}
	if( !bDq ){
		ph7_result_string_format(pCtx,"\"%.*s\"",nStr,zStr);
		return PH7_OK;
	}
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	SyBlobAppend(&sOut,"concat(",sizeof("concat(")-1);
	i = 0;
	while( i < nStr ){
		/* Whichever quote kind appears FIRST in what is left decides the run:
		 * the run is wrapped in the OTHER kind and reaches to that first
		 * occurrence, so it swallows every quote of the kind it is not wrapped
		 * in. `a'b"c'd"e` is four runs that way, and `0"&'<` is two -- the
		 * first single-quoted, because its first quote character is the double
		 * one. */
		int iStart = i,j;
		char cQuote = '"';
		for( j = i ; j < nStr ; ++j ){
			if( zStr[j] == '\'' || zStr[j] == '"' ){
				cQuote = zStr[j] == '"' ? '\'' : '"';
				break;
			}
		}
		while( i < nStr && zStr[i] != cQuote ){
			i++;
		}
		if( iStart > 0 ){
			SyBlobAppend(&sOut,",",1);
		}
		SyBlobAppend(&sOut,&cQuote,1);
		SyBlobAppend(&sOut,zStr + iStart,(sxu32)(i - iStart));
		SyBlobAppend(&sOut,&cQuote,1);
	}
	SyBlobAppend(&sOut,")",1);
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return PH7_OK;
}

/* ===== The PHP-function bridge (php:function / php:functionString / own-URI) ===== */

/* php's reserved URI: `php:function()` is reached through whatever PREFIX the
 * caller bound to it, so every lookup here is by URI. */
#define XP_PHPNS "http://php.net/xpath"
/* Which callables an evaluation may reach: php's register_phpfunctions. */
#define XP_MODE_NONE   0   /* registerPhpFunctions() never called -- nothing runs */
#define XP_MODE_ALL    1   /* called bare -- any callable name runs */
#define XP_MODE_LIST   2   /* called with a restriction -- the table below decides */
#define XP_FNMODE "__fnmode"
#define XP_FNREG  "__fnreg"    /* restricted: xpath name => the callable to run */
#define XP_NSFN   "__nsfn"     /* own-URI: "<uri>\x01<name>" => callable */
static ph7_hashmap * DomXPathSlotMap(ph7_vm *pVm,ph7_class_instance *pThis,const char *zSlot)
{
	ph7_value *pSlot = pThis ? PH7_NativeAttr(pThis,zSlot) : 0;
	if( pSlot == 0 ){
		return 0;
	}
	if( (pSlot->iFlags & MEMOBJ_HASHMAP) == 0 ){
		if( PH7_MemObjToHashmap(pSlot) != SXRET_OK ){
			return 0;
		}
	}
	return PH7_HashmapCowSeparate(&(*pVm),pSlot);
}
/* Insert (or replace) one string-keyed entry. */
static void DomXPathMapPut(ph7_vm *pVm,ph7_hashmap *pMap,const char *zKey,int nKey,ph7_value *pVal)
{
	ph7_value sKey;
	PH7_MemObjInitFromString(&(*pVm),&sKey,0);
	PH7_MemObjStringAppend(&sKey,zKey,(sxu32)nKey);
	PH7_HashmapInsert(pMap,&sKey,pVal);
	PH7_MemObjRelease(&sKey);
}
/* ...and the matching read, or NULL. The value BELONGS to the map. */
static ph7_value * DomXPathMapGet(ph7_vm *pVm,ph7_class_instance *pThis,const char *zSlot,
	const char *zKey,int nKey)
{
	ph7_hashmap *pMap = DomXPathSlotMap(&(*pVm),pThis,zSlot);
	ph7_hashmap_node *pEntry = 0;
	ph7_value sKey,*pHit;
	if( pMap == 0 ){
		return 0;
	}
	PH7_MemObjInitFromString(&(*pVm),&sKey,0);
	PH7_MemObjStringAppend(&sKey,zKey,(sxu32)nKey);
	if( PH7_HashmapLookup(pMap,&sKey,&pEntry) != SXRET_OK ){
		pEntry = 0;
	}
	PH7_MemObjRelease(&sKey);
	pHit = pEntry ? HashmapExtractNodeValue(pEntry) : 0;
	return pHit;
}
/*
 * What one evaluation needs to reach PHP from inside libxml, and what it
 * brings BACK.
 *
 * The bringing back is the whole design problem: a refusal raised from the
 * callback would run the enclosing catch RIGHT THERE, in the middle of
 * libxml's own recursion (the builtin-throw rail), so nothing is raised here.
 * The reason is PARKED -- a code and the name it quotes -- the evaluation is
 * stopped by setting the parser's error field (not xmlXPathErr, which would
 * queue a libxml diagnostic php does not print), and DomXPathEvalRun raises
 * once libxml has unwound. A throw from the CALLBACK ITSELF is the same
 * story one level up: its dispatch status is parked in rcUnwound and returned
 * from the method verbatim, which is what makes `php:function("boom") or
 * php:function("after")` run neither the `or` arm nor anything past it --
 * php's answer.
 */
#define XP_FN_OK        0
#define XP_FN_NOREG     1   /* registerPhpFunctions() was never called */
#define XP_FN_NOHANDLER 2   /* restricted, and this name is not in the table */
#define XP_FN_NOTSTR    3   /* the handler name argument is not a string */
#define XP_FN_NONAME    4   /* php:function() with no arguments at all */
#define XP_FN_BADCB     5   /* the name is not callable */
#define XP_FN_NOTNODE   6   /* the callback answered an object that is not a node */
typedef struct DomXPathFnCtx DomXPathFnCtx;
struct DomXPathFnCtx {
	ph7_context *pCtx;            /* the method's own call context */
	ph7_class_instance *pThis;    /* the DOMXPath */
	ph7_class_instance *pDoc;     /* its document object (where wrappers cache) */
	phl_domnode *pDocNd;
	int iErr;                     /* XP_FN_* -- raised after libxml unwinds */
	SyBlob sErrName;              /* the name that refusal quotes */
	sxi32 rcUnwound;              /* a callback that did not return */
	SySet aHold;                  /* every value handed to a callback, held until the
	                               * evaluation's result is built: php keeps the node
	                               * objects alive for the whole evaluation, so a
	                               * callback that unlinks one cannot free a node
	                               * libxml's node-set still points at */
};
/* Let go of the held callback arguments: the evaluation is over. */
static void DomXPathFnReleaseHold(DomXPathFnCtx *pFn)
{
	ph7_value *aVal = (ph7_value *)SySetBasePtr(&pFn->aHold);
	sxu32 i;
	for( i = 0 ; i < SySetUsed(&pFn->aHold) ; ++i ){
		PH7_MemObjRelease(&aVal[i]);
	}
	SySetRelease(&pFn->aHold);
}
/* Stop the evaluation without emitting a libxml diagnostic. */
static void DomXPathFnStop(xmlXPathParserContextPtr pPCtx,DomXPathFnCtx *pFn,int iErr,
	const char *zName,int nName)
{
	if( pFn->iErr == XP_FN_OK ){
		pFn->iErr = iErr;
		SyBlobReset(&pFn->sErrName);
		if( zName && nName > 0 ){
			SyBlobAppend(&pFn->sErrName,zName,(sxu32)nName);
		}
	}
	pPCtx->error = XPATH_EXPR_ERROR;
}
/*
 * What a callback that did not RETURN leaves behind, which php's two
 * dispatchers do differently and both visibly.
 *
 * The one that looks a callable up in a REGISTERED table -- restricted
 * php:function, and every own-URI name -- returns without pushing, and libxml,
 * finding its value stack one short, queues its own "Stack usage error" before
 * unwinding; that entry is then on the list libxml_get_errors() answers. The
 * UNRESTRICTED php:function path pushes a value first, so its queue stays
 * clean. Either way the exception is the answer, and nothing further of the
 * expression runs.
 */
static void DomXPathFnUnwound(xmlXPathParserContextPtr pPCtx,int bRegistered)
{
	if( !bRegistered ){
		valuePush(pPCtx,xmlXPathNewCString(""));
		pPCtx->error = XPATH_EXPR_ERROR;
	}
}
/* One XPath argument as php sees it: a nodeset becomes an ARRAY of wrappers
 * (php's own conversion), the three scalars their php types. bAsString is
 * php:functionString's flag, under which a nodeset arrives as its string
 * value instead. */
static void DomXPathArgToValue(DomXPathFnCtx *pFn,xmlXPathObjectPtr pArg,int bAsString,
	ph7_value *pOut)
{
	ph7_vm *pVm = pFn->pCtx->pVm;
	if( pArg == 0 ){
		PH7_MemObjInit(pVm,pOut);
		return;
	}
	if( pArg->type == XPATH_NODESET && !bAsString ){
		/* The array is built on its OWN reference rather than the method's call
		 * context: a predicate calls this once per node, and a context-owned
		 * one would live until the whole evaluation ended. */
		ph7_hashmap *pMap = PH7_NewHashmap(pVm,0,0);
		int i;
		PH7_MemObjInit(pVm,pOut);
		if( pMap == 0 ){
			return;
		}
		/* pOut CARRIES the map's only reference, and the caller's release of
		 * it after the call is what frees it. */
		pOut->x.pOther = pMap;
		pOut->iFlags = MEMOBJ_HASHMAP;
		for( i = 0 ; pArg->nodesetval && i < pArg->nodesetval->nodeNr ; ++i ){
			xmlNodePtr pNode = pArg->nodesetval->nodeTab[i];
			ph7_value sElem;
			ph7_class_instance *pObj;
			if( pNode == 0 ){
				continue;
			}
			if( pNode->type == XML_NAMESPACE_DECL ){
				xmlNsPtr pNs = (xmlNsPtr)pNode;
				xmlNodePtr pElem = (xmlNodePtr)pNs->next;
				xmlNsPtr pOrig = (pElem && pElem->type == XML_ELEMENT_NODE)
					? xmlSearchNs((xmlDocPtr)pFn->pDocNd->pNode,pElem,pNs->prefix) : 0;
				if( pOrig == 0 ){
					continue;
				}
				pObj = DomNewNsNode(pVm,pFn->pDoc,pFn->pDocNd->pShell,pOrig,pElem);
				if( pObj == 0 ){
					continue;
				}
				PH7_MemObjInit(pVm,&sElem);
				sElem.x.pOther = pObj;
				sElem.iFlags = MEMOBJ_OBJ;
				ph7_array_add_elem(pOut,0,&sElem);   /* takes its own reference */
				PH7_ClassInstanceUnref(pObj);        /* ...and ours goes back */
				continue;
			}
			pObj = DomWrap(pVm,pFn->pDoc,pFn->pDocNd->pShell,pNode);
			if( pObj == 0 ){
				continue;
			}
			PH7_MemObjInit(pVm,&sElem);
			sElem.x.pOther = pObj;
			sElem.iFlags = MEMOBJ_OBJ;
			ph7_array_add_elem(pOut,0,&sElem);   /* takes its own reference */
			PH7_ClassInstanceUnref(pObj);        /* ...and ours goes back */
		}
		return;
	}
	switch( pArg->type ){
	case XPATH_BOOLEAN:
		PH7_MemObjInitFromBool(pVm,pOut,pArg->boolval);
		break;
	case XPATH_NUMBER:
		PH7_MemObjInitFromReal(pVm,pOut,pArg->floatval);
		break;
	default: {
		xmlChar *zStr = xmlXPathCastToString(pArg);
		PH7_MemObjInitFromString(pVm,pOut,0);
		if( zStr ){
			PH7_MemObjStringAppend(pOut,(const char *)zStr,(sxu32)SyStrlen((const char *)zStr));
			xmlFree(zStr);
		}
		break;
	}
	}
}
/* The callback's ANSWER, pushed back on the XPath stack: a bool stays a
 * boolean, a DOM node becomes a one-node set, and everything else is php's
 * string conversion -- the SAME three for both spellings, since
 * functionString's flag is about the ARGUMENTS. The conversion is the
 * user-visible one (an array draws php's "Array to string conversion" notice
 * and reads "Array"); a non-node object is the TypeError parked above. */
static void DomXPathPushResult(xmlXPathParserContextPtr pPCtx,DomXPathFnCtx *pFn,
	ph7_value *pRes)
{
	if( (pRes->iFlags & MEMOBJ_BOOL) && (pRes->iFlags & MEMOBJ_STRING) == 0 ){
		valuePush(pPCtx,xmlXPathNewBoolean(pRes->x.iVal != 0));
		return;
	}
	if( pRes->iFlags & MEMOBJ_OBJ ){
		ph7_class_instance *pObj = (ph7_class_instance *)pRes->x.pOther;
		phl_domnode *pNd = DomResOf(pObj);
		xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
		if( pNode == 0 || pNode->type == XML_NAMESPACE_DECL ){
			DomXPathFnStop(pPCtx,pFn,XP_FN_NOTNODE,0,0);
			return;
		}
		valuePush(pPCtx,xmlXPathNewNodeSet(pNode));
		return;
	}
	{
		int nStr = 0;
		const char *zStr;
		xmlChar *zDup;
		if( (pRes->iFlags & MEMOBJ_STRING) == 0 ){
			sxi32 rcStr = PH7_MemObjToStringUV(pRes);
			if( PH7_CALLBACK_UNWOUND(rcStr) ){
				/* A __toString() that threw: the same rail as the callback's
				 * own throw, one conversion later. */
				pFn->rcUnwound = rcStr;
				return;
			}
		}
		zStr = ph7_value_to_string(pRes,&nStr);
		zDup = xmlStrndup((const xmlChar *)zStr,nStr);
		valuePush(pPCtx,xmlXPathWrapString(zDup));
	}
}
/*
 * The one C function behind every PHP-backed XPath name. libxml reaches it
 * through the lookup below, with the called name and URI on the context.
 */
static void DomXPathPhpFn(xmlXPathParserContextPtr pPCtx,int nArgs)
{
	xmlXPathContextPtr pXCtx = pPCtx ? pPCtx->context : 0;
	DomXPathFnCtx *pFn = pXCtx ? (DomXPathFnCtx *)pXCtx->funcLookupData : 0;
	const xmlChar *zFn = pXCtx ? pXCtx->function : 0;
	const xmlChar *zUri = pXCtx ? pXCtx->functionURI : 0;
	int bPhpNs = zUri && xmlStrEqual(zUri,(const xmlChar *)XP_PHPNS);
	int bAsString = bPhpNs && zFn && xmlStrEqual(zFn,(const xmlChar *)"functionString");
	int bRegistered = !bPhpNs;   /* a table lookup rather than the name itself */
	xmlXPathObjectPtr *apArg;
	ph7_value *apVal = 0,sResult,sName;
	ph7_value *pCallable = 0;
	int bNameOwned = 0;
	ph7_vm *pVm;
	int nSkip = bPhpNs ? 1 : 0;   /* php:function's first argument NAMES the callback */
	int i,nCall;
	sxi32 rc;
	if( pFn == 0 ){
		return;
	}
	pVm = pFn->pCtx->pVm;
	/* Take the arguments off the stack FIRST (valuePop answers them last-first),
	 * so every exit below leaves libxml's stack where it found it. */
	apArg = nArgs > 0
		? (xmlXPathObjectPtr *)SyMemBackendAlloc(&pVm->sAllocator,
			sizeof(xmlXPathObjectPtr) * (sxu32)nArgs)
		: 0;
	if( nArgs > 0 && apArg == 0 ){
		pPCtx->error = XPATH_MEMORY_ERROR;
		return;
	}
	for( i = nArgs - 1 ; i >= 0 ; --i ){
		apArg[i] = valuePop(pPCtx);
	}
	if( pFn->iErr != XP_FN_OK || pFn->rcUnwound != 0 ){
		goto done;   /* a previous call already stopped this evaluation */
	}
	if( bPhpNs ){
		int nName = 0;
		const char *zName;
		sxi64 iMode = PH7_NativeAttrInt(pFn->pThis,XP_FNMODE);
		if( nArgs < 1 ){
			DomXPathFnStop(pPCtx,pFn,XP_FN_NONAME,0,0);
			goto done;
		}
		if( apArg[0] == 0 || apArg[0]->type != XPATH_STRING ){
			DomXPathFnStop(pPCtx,pFn,XP_FN_NOTSTR,0,0);
			goto done;
		}
		zName = apArg[0]->stringval ? (const char *)apArg[0]->stringval : "";
		nName = (int)SyStrlen(zName);
		if( iMode == XP_MODE_NONE ){
			DomXPathFnStop(pPCtx,pFn,XP_FN_NOREG,0,0);
			goto done;
		}
		if( iMode == XP_MODE_LIST ){
			bRegistered = 1;
			pCallable = DomXPathMapGet(pVm,pFn->pThis,XP_FNREG,zName,nName);
			if( pCallable == 0 ){
				DomXPathFnStop(pPCtx,pFn,XP_FN_NOHANDLER,zName,nName);
				goto done;
			}
		}else{
			/* Unrestricted: the NAME ITSELF is the callable, screened here
			 * because no registration screened it. */
			PH7_MemObjInitFromString(pVm,&sName,0);
			PH7_MemObjStringAppend(&sName,zName,(sxu32)nName);
			bNameOwned = 1;
			if( !PH7_VmIsCallable(pVm,&sName,TRUE) ){
				DomXPathFnStop(pPCtx,pFn,XP_FN_BADCB,zName,nName);
				goto done;
			}
			pCallable = &sName;
		}
	}else{
		SyBlob sKey;
		SyBlobInit(&sKey,&pVm->sAllocator);
		SyBlobAppend(&sKey,(const char *)zUri,zUri ? (sxu32)SyStrlen((const char *)zUri) : 0);
		SyBlobAppend(&sKey,"\1",1);
		SyBlobAppend(&sKey,(const char *)zFn,zFn ? (sxu32)SyStrlen((const char *)zFn) : 0);
		pCallable = DomXPathMapGet(pVm,pFn->pThis,XP_NSFN,
			(const char *)SyBlobData(&sKey),(int)SyBlobLength(&sKey));
		SyBlobRelease(&sKey);
		if( pCallable == 0 ){
			goto done;   /* not ours after all: libxml reports the unknown function */
		}
	}
	nCall = nArgs - nSkip;
	if( nCall > 0 ){
		apVal = (ph7_value *)SyMemBackendAlloc(&pVm->sAllocator,
			sizeof(ph7_value) * (sxu32)nCall);
		if( apVal == 0 ){
			pPCtx->error = XPATH_MEMORY_ERROR;
			goto done;
		}
		for( i = 0 ; i < nCall ; ++i ){
			DomXPathArgToValue(pFn,apArg[i + nSkip],bAsString,&apVal[i]);
		}
	}
	PH7_MemObjInit(pVm,&sResult);
	{
		ph7_value **apPtr = nCall > 0
			? (ph7_value **)SyMemBackendAlloc(&pVm->sAllocator,
				sizeof(ph7_value *) * (sxu32)nCall)
			: 0;
		if( nCall > 0 && apPtr == 0 ){
			pPCtx->error = XPATH_MEMORY_ERROR;
			PH7_MemObjRelease(&sResult);
			goto done;
		}
		/* Dispatch off a COPY: pCallable points into a registration map this
		 * very callback can rewrite (a callback calling registerPhpFunctions
		 * on its own DOMXPath), and the map's value would go out from under
		 * the dispatch. */
		ph7_value sCall;
		PH7_MemObjInit(pVm,&sCall);
		PH7_MemObjStore(pCallable,&sCall);
		for( i = 0 ; i < nCall ; ++i ){
			apPtr[i] = &apVal[i];
		}
		rc = PH7_VmCallCallbackByValue(pVm,&sCall,nCall,apPtr,&sResult,0);
		PH7_MemObjRelease(&sCall);
		if( apPtr ){
			SyMemBackendFree(&pVm->sAllocator,apPtr);
		}
	}
	if( PH7_CALLBACK_UNWOUND(rc) ){
		pFn->rcUnwound = rc;
		DomXPathFnUnwound(pPCtx,bRegistered);
	}else{
		DomXPathPushResult(pPCtx,pFn,&sResult);
	}
	if( sResult.iFlags & MEMOBJ_OBJ ){
		/* The node set now points at the returned node, and its object may be
		 * the only thing naming its tree (a fresh wrapper the callback built
		 * on return): php keeps every returned object until the evaluation
		 * ends, so the result is wrapped by that node's own document. Moved
		 * into the hold rather than released. */
		SySetPut(&pFn->aHold,(const void *)&sResult);
	}else{
		PH7_MemObjRelease(&sResult);
	}
done:
	if( bNameOwned ){
		PH7_MemObjRelease(&sName);
	}
	if( apVal ){
		for( i = 0 ; i < nArgs - nSkip ; ++i ){
			/* moved into the hold rather than released (see aHold) */
			SySetPut(&pFn->aHold,(const void *)&apVal[i]);
		}
		SyMemBackendFree(&pVm->sAllocator,apVal);
	}
	for( i = 0 ; i < nArgs ; ++i ){
		if( apArg[i] ){
			xmlXPathFreeObject(apArg[i]);
		}
	}
	if( apArg ){
		SyMemBackendFree(&pVm->sAllocator,apArg);
	}
}
/*
 * libxml's function-resolution hook: answer the bridge for php's two reserved
 * names and for any (URI, name) this object registered, and NULL for
 * everything else -- which is what makes libxml fall through to its own table
 * (so `count()` and friends still resolve).
 */
static xmlXPathFunction DomXPathFnLookup(void *pUserData,const xmlChar *zName,const xmlChar *zUri)
{
	DomXPathFnCtx *pFn = (DomXPathFnCtx *)pUserData;
	SyBlob sKey;
	ph7_value *pHit;
	if( pFn == 0 || zUri == 0 || zName == 0 ){
		return 0;
	}
	if( xmlStrEqual(zUri,(const xmlChar *)XP_PHPNS) ){
		if( xmlStrEqual(zName,(const xmlChar *)"function")
		 || xmlStrEqual(zName,(const xmlChar *)"functionString") ){
			return DomXPathPhpFn;
		}
		return 0;
	}
	SyBlobInit(&sKey,&pFn->pCtx->pVm->sAllocator);
	SyBlobAppend(&sKey,(const char *)zUri,(sxu32)SyStrlen((const char *)zUri));
	SyBlobAppend(&sKey,"\1",1);
	SyBlobAppend(&sKey,(const char *)zName,(sxu32)SyStrlen((const char *)zName));
	pHit = DomXPathMapGet(pFn->pCtx->pVm,pFn->pThis,XP_NSFN,
		(const char *)SyBlobData(&sKey),(int)SyBlobLength(&sKey));
	SyBlobRelease(&sKey);
	return pHit ? DomXPathPhpFn : 0;
}
/* The parked refusal, raised once libxml has unwound. */
static int DomXPathFnRaise(ph7_context *pCtx,DomXPathFnCtx *pFn)
{
	const char *zName = (const char *)SyBlobData(&pFn->sErrName);
	int nName = (int)SyBlobLength(&pFn->sErrName);
	switch( pFn->iErr ){
	case XP_FN_NOREG:
		return PH7_VmThrowException(pCtx,"Error","No callbacks were registered");
	case XP_FN_NOHANDLER:
		return PH7_VmThrowException(pCtx,"Error",
			"No callback handler \"%.*s\" registered",nName,zName);
	case XP_FN_NOTSTR:
		return PH7_VmThrowException(pCtx,"TypeError","Handler name must be a string");
	case XP_FN_NONAME:
		return PH7_VmThrowException(pCtx,"Error",
			"Function name must be passed as the first argument");
	case XP_FN_BADCB:
		return PH7_VmThrowException(pCtx,"Error",
			"Invalid callback %.*s, function \"%.*s\" not found or invalid function name",
			nName,zName,nName,zName);
	case XP_FN_NOTNODE:
		return PH7_VmThrowException(pCtx,"TypeError",
			"Only objects that are instances of DOM nodes can be converted to an XPath expression");
	default:
		break;
	}
	return PH7_OK;
}
/*
 * Build the evaluation context for one query()/evaluate() call: a FRESH
 * xmlXPathContext (php keeps a persistent one; replaying the registration
 * table onto a fresh one answers the same), anchored at the explicit context
 * node -- or, with none, at the document ELEMENT, php's own substitution (so
 * query('file') matches a child of the root; an explicitly PASSED document
 * node is NOT substituted and carries no namespaces).
 *
 * bRegNodeNs is php's $registerNodeNS: the context NODE's in-scope
 * declarations go into pXCtx->namespaces, the array xmlXPathNsLookup consults
 * BEFORE the registered table -- which is why a document prefix beats a
 * registerNamespace() one only for that call. The caller frees the returned
 * list with xmlFree AFTER evaluating (the xmlNs entries belong to the tree;
 * only the array is owned).
 */
static xmlNsPtr * DomXPathCtxOpen(ph7_context *pCtx,phl_domnode *pDocNd,
	phl_domnode *pCtxNd,int bRegNodeNs,xmlXPathContextPtr *ppXCtx)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	xmlXPathContextPtr pXCtx;
	ph7_value *pNsReg;
	xmlNsPtr *aNs = 0;
	*ppXCtx = 0;
	pXCtx = xmlXPathNewContext((xmlDocPtr)pDocNd->pNode);
	if( pXCtx == 0 ){
		return 0;
	}
	if( pCtxNd ){
		pXCtx->node = (xmlNodePtr)pCtxNd->pNode;
	}else{
		pXCtx->node = xmlDocGetRootElement((xmlDocPtr)pDocNd->pNode);
	}
	pNsReg = pThis ? PH7_NativeAttr(pThis,XP_NSREG) : 0;
	if( pNsReg && (pNsReg->iFlags & MEMOBJ_HASHMAP) ){
		ph7_array_walk(pNsReg,DomC14NRegisterNs,pXCtx);
	}
	if( bRegNodeNs && pXCtx->node ){
		aNs = xmlGetNsList((xmlDocPtr)pDocNd->pNode,pXCtx->node);
		if( aNs ){
			int nNs = 0;
			while( aNs[nNs] ){
				nNs++;
			}
			pXCtx->namespaces = aNs;
			pXCtx->nsNr = nNs;
		}
	}
	*ppXCtx = pXCtx;
	return aNs;
}
/*
 * Freeze a nodeset result into the document-order snapshot a DNL_SNAP
 * DOMNodeList serves (php's query() is not live), and answer the list. A
 * non-nodeset pObj answers the EMPTY list: php's query() gives that for a
 * scalar-typed expression (`count(//x)`), not false.
 */
static ph7_class_instance * DomXPathForeignWrap(ph7_vm *pVm,xmlNodePtr pNode)
{
	xmlNodePtr pUp;
	for( pUp = pNode ; pUp ; pUp = pUp->parent ){
		ph7_class_instance *pHeld;
		phl_domnode *pHeldNd;
		ph7_class_instance *pHeldDoc;
		if( pUp->type == XML_NOTATION_NODE || pUp->_private == 0 ){
			continue;
		}
		pHeld = (ph7_class_instance *)pUp->_private;
		pHeldNd = DomResOf(pHeld);
		pHeldDoc = PH7_NativeAttrObj(pHeld,DOM_DOC);
		if( pHeldNd == 0 || pHeldNd->pShell == 0 || pHeldDoc == 0 ){
			return 0;
		}
		return DomWrap(&(*pVm),pHeldDoc,pHeldNd->pShell,pNode);
	}
	return 0;
}
static int DomXPathResultList(ph7_context *pCtx,ph7_class_instance *pDoc,
	phl_domnode *pDocNd,xmlXPathObjectPtr pObj)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pList;
	ph7_value *pSnap = ph7_context_new_array(pCtx);
	if( pSnap == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	if( pObj && pObj->type == XPATH_NODESET && pObj->nodesetval ){
		int i;
		for( i = 0 ; i < pObj->nodesetval->nodeNr ; i++ ){
			xmlNodePtr pNode = pObj->nodesetval->nodeTab[i];
			ph7_value *pRes;
			if( pNode == 0 ){
				continue;
			}
			if( pNode->type == XML_NAMESPACE_DECL ){
				/*
				 * php 8.4 REFUSES the axis rather than wrapping it: the living
				 * DOM has no namespace node, so `Dom\XPath` throws where the
				 * 2004 class answers a list of DOMNameSpaceNode. The refusal is
				 * per RESULT and not per expression -- an axis step that selects
				 * nothing evaluates to an empty list under both trees, and only
				 * a declaration actually reaching the set raises.
				 */
				if( DomDocFlag(pDoc,DOM_F_MODERN) ){
					return DomThrowSentence(pCtx,DOM_ERR_NOT_SUPPORTED,
						"The namespace axis is not well-defined in the living DOM "
						"specification. Use Dom\\Element::getInScopeNamespaces() or "
						"Dom\\Element::getDescendantNamespaces() instead.");
				}
				/*
				 * A namespace:: axis result. libxml hands the set a COPY that
				 * dies with the XPath object (xmlXPathNodeSetDupNs, its `next`
				 * pointing at the element the axis ran ON), so the snapshot
				 * wraps the ORIGINAL in-scope declaration found back through
				 * that element -- as php answers it: a DOMNameSpaceNode whose
				 * parentNode is the axis element even for a declaration an
				 * ANCESTOR made, fresh per query, stored as the OBJECT itself
				 * (item() twice on one list is one object, php's answer too).
				 */
				xmlNsPtr pNs = (xmlNsPtr)pNode;
				xmlNodePtr pElem = (xmlNodePtr)pNs->next;
				xmlNsPtr pOrig;
				ph7_class_instance *pNsObj;
				if( pElem == 0 || pElem->type != XML_ELEMENT_NODE ){
					continue; /* not derivable: no element behind the copy */
				}
				pOrig = xmlSearchNs((xmlDocPtr)pDocNd->pNode,pElem,pNs->prefix);
				if( pOrig == 0 ){
					continue;
				}
				pNsObj = DomNewNsNode(pVm,pDoc,pDocNd->pShell,pOrig,pElem);
				pRes = ph7_context_new_scalar(pCtx);
				if( pNsObj == 0 || pRes == 0 ){
					if( pNsObj ){
						PH7_ClassInstanceUnref(pNsObj);
					}
					break;
				}
				/* pRes CARRIES the constructor's reference (no bump here): the
				 * array's insert takes its own, and the call context's release
				 * of pRes at method end consumes ours -- ending at exactly the
				 * array's one. */
				pRes->x.pOther = pNsObj;
				pRes->iFlags = MEMOBJ_OBJ;
				ph7_array_add_elem(pSnap,0,pRes);
				continue;
			}
			if( pNode->parent == 0 && pNode->type != XML_DOCUMENT_NODE
			 && pNode->type != XML_HTML_DOCUMENT_NODE ){
				/* A node a php:function() callback UNLINKED during the
				 * evaluation: only its object keeps it alive now (php builds
				 * every result object up front), so the snapshot holds the
				 * object itself, as it does a namespace node's. */
				ph7_class_instance *pNodeObj = DomWrap(pVm,pDoc,pDocNd->pShell,pNode);
				pRes = ph7_context_new_scalar(pCtx);
				if( pNodeObj == 0 || pRes == 0 ){
					if( pNodeObj ){
						PH7_ClassInstanceUnref(pNodeObj);
					}
					break;
				}
				pRes->x.pOther = pNodeObj;   /* (carries DomWrap's reference) */
				pRes->iFlags = MEMOBJ_OBJ;
				ph7_array_add_elem(pSnap,0,pRes);
				continue;
			}
			if( pNode->doc != (xmlDocPtr)pDocNd->pNode ){
				/* A node of ANOTHER document, which only a php:function()
				 * callback can put in the set: php wraps it by its own tree,
				 * so its ownerDocument is that document. The tree is named by
				 * the wrapper on the node or on its nearest wrapped ancestor
				 * (the callback's returned object is one). */
				ph7_class_instance *pNodeObj = DomXPathForeignWrap(pVm,pNode);
				if( pNodeObj ){
					pRes = ph7_context_new_scalar(pCtx);
					if( pRes == 0 ){
						PH7_ClassInstanceUnref(pNodeObj);
						break;
					}
					pRes->x.pOther = pNodeObj;   /* (carries DomWrap's reference) */
					pRes->iFlags = MEMOBJ_OBJ;
					ph7_array_add_elem(pSnap,0,pRes);
					continue;
				}
			}
			{
				/* Every result is held as its OBJECT, as php builds them up
				 * front: a node libxml later frees on its own (an XInclude
				 * pass) has its wrapper cut loose, and the list then answers
				 * that node-less object instead of a pointer into freed
				 * memory. */
				ph7_class_instance *pNodeObj = DomWrap(pVm,pDoc,pDocNd->pShell,pNode);
				pRes = ph7_context_new_scalar(pCtx);
				if( pNodeObj == 0 || pRes == 0 ){
					if( pNodeObj ){
						PH7_ClassInstanceUnref(pNodeObj);
					}
					break;
				}
				pRes->x.pOther = pNodeObj;   /* (carries DomWrap's reference) */
				pRes->iFlags = MEMOBJ_OBJ;
				ph7_array_add_elem(pSnap,0,pRes);
			}
		}
	}
	pList = DomNewCollection(pVm,DomCollClass(pDoc,"DOMNodeList","Dom\\NodeList"),
		pDoc,DNL_SNAP,0,0,0,pSnap);
	if( pList == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	PH7_NativeResultObject(pCtx,pList);
	return PH7_OK;
}
/*
 * The one evaluation body under DOMXPath::query and DOMXPath::evaluate. The
 * two differ only in what they make of the RESULT: query wants a node list
 * (a scalar gets the empty one), evaluate answers the XPath TYPE as php's
 * value -- boolean as bool, number as float, string as string, nodeset as
 * the same snapshot list. An expression that does not evaluate (bad grammar,
 * unknown function, unresolved prefix) answers false from both, with the
 * libxml diagnostics on the shared queue.
 */
/* php 8.4's two evaluators DECLARE an answer -- `Dom\NodeList` for query(), a
 * union without `false` for evaluate() -- so an evaluation that does not happen
 * cannot be reported as `false` the way the 2004 pair reports it. php raises its
 * own plain Error after the libxml warning it has already printed. */
static int DomXPathNoAnswer(ph7_context *pCtx,int bModern)
{
	if( bModern ){
		return PH7_VmThrowException(pCtx,"Error",
			"Could not evaluate XPath expression");
	}
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
static int DomXPathEvalRun(ph7_context *pCtx,int nArg,ph7_value **apArg,
	const char *zName,int bTyped)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	ph7_class_instance *pDoc = pThis ? PH7_NativeAttrObj(pThis,XP_DOC) : 0;
	phl_domnode *pDocNd = DomResOf(pDoc);
	/* The diagnostic names the class the CALL was made on, and the answer shape
	 * follows the document's family -- the same C body serving both trees. */
	int bModern = DomDocFlag(pDoc,DOM_F_MODERN);
	char zMethod[64];
	const char *zExpr = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	phl_domnode *pCtxNd = (nArg > 1 && !ph7_value_is_null(apArg[1])) ? DomObjArg(apArg[1]) : 0;
	/* php's stub says `= true`, but the live default of the third argument is
	 * the registerNodeNamespaces PROPERTY (the constructor's second argument
	 * lands there, and a later property write moves the default with it). */
	int bRegNodeNs = nArg > 2 ? ph7_value_to_bool(apArg[2])
		: (pThis ? PH7_NativeAttrTruthy(pThis,XP_NSDEF) : 1);
	xmlXPathContextPtr pXCtx;
	xmlXPathObjectPtr pObj;
	xmlNsPtr *aNodeNs;
	DomXPathFnCtx sFn;
	sxu32 nMark;
	sxi32 rc;
	SyBufferFormat(zMethod,sizeof(zMethod),"%s::%s",DomXPathClassName(pThis),zName);
	if( pDocNd == 0 ){
		/* A subclass whose constructor never called the parent's has no
		 * context at all: php's plain Error, on both trees. */
		return PH7_VmThrowException(pCtx,"Error","Invalid XPath Context");
	}
	if( pCtxNd && pCtxNd->pNode
	 && ((xmlNodePtr)pCtxNd->pNode)->doc != (xmlDocPtr)pDocNd->pNode ){
		/* php's plain Error, no DOM code -- a context node of another document
		 * (or of none, a constructed node) cannot anchor this evaluation. */
		return PH7_VmThrowException(pCtx,"Error","Node from wrong document");
	}
	aNodeNs = DomXPathCtxOpen(pCtx,pDocNd,pCtxNd,bRegNodeNs,&pXCtx);
	if( pXCtx == 0 ){
		return DomXPathNoAnswer(pCtx,bModern);
	}
	/* The PHP-function bridge rides this one evaluation: the record lives on
	 * THIS stack frame, and libxml carries a pointer to it as its lookup data. */
	sFn.pCtx = pCtx;
	sFn.pThis = pThis;
	sFn.pDoc = pDoc;
	sFn.pDocNd = pDocNd;
	sFn.iErr = XP_FN_OK;
	sFn.rcUnwound = 0;
	SyBlobInit(&sFn.sErrName,&pVm->sAllocator);
	SySetInit(&sFn.aHold,&pVm->sAllocator,sizeof(ph7_value));
	xmlXPathRegisterFuncLookup(pXCtx,DomXPathFnLookup,&sFn);
	nMark = PH7_LibxmlCaptureBegin(pVm);
	if( pThis ){
		PH7_NativeSetAttrInt(pVm,pThis,XP_DEPTH,PH7_NativeAttrInt(pThis,XP_DEPTH) + 1);
	}
	pObj = xmlXPathEvalExpression((const xmlChar *)zExpr,pXCtx);
	if( pThis ){
		PH7_NativeSetAttrInt(pVm,pThis,XP_DEPTH,PH7_NativeAttrInt(pThis,XP_DEPTH) - 1);
	}
	PH7_LibxmlCaptureEnd(pVm,nMark,zMethod);
	if( aNodeNs ){
		pXCtx->namespaces = 0;
		pXCtx->nsNr = 0;
		xmlFree(aNodeNs);
	}
	if( sFn.rcUnwound != 0 || sFn.iErr != XP_FN_OK ){
		/* A callback did not return, or the bridge parked a refusal it could
		 * not raise from inside libxml's recursion. Either way the evaluation
		 * is over and this is its answer -- raised HERE, where the enclosing
		 * catch runs with libxml already unwound. */
		sxi32 rcFn = sFn.rcUnwound;
		if( pObj ){
			xmlXPathFreeObject(pObj);
		}
		xmlXPathFreeContext(pXCtx);
		if( rcFn == 0 ){
			rcFn = DomXPathFnRaise(pCtx,&sFn);
		}else{
			pCtx->nThrowRc = rcFn;
		}
		SyBlobRelease(&sFn.sErrName);
		DomXPathFnReleaseHold(&sFn);
		return rcFn;
	}
	SyBlobRelease(&sFn.sErrName);
	if( pObj == 0 ){
		xmlXPathFreeContext(pXCtx);
		DomXPathFnReleaseHold(&sFn);
		return DomXPathNoAnswer(pCtx,bModern);
	}
	if( !bTyped ){
		rc = DomXPathResultList(pCtx,pDoc,pDocNd,pObj);
	}else{
		switch( pObj->type ){
		case XPATH_BOOLEAN:
			ph7_result_bool(pCtx,pObj->boolval);
			rc = PH7_OK;
			break;
		case XPATH_NUMBER:
			ph7_result_double(pCtx,pObj->floatval);
			rc = PH7_OK;
			break;
		case XPATH_STRING:
			ph7_result_string(pCtx,pObj->stringval ? (const char *)pObj->stringval : "",-1);
			rc = PH7_OK;
			break;
		case XPATH_NODESET:
			rc = DomXPathResultList(pCtx,pDoc,pDocNd,pObj);
			break;
		default:
			ph7_result_bool(pCtx,0);
			rc = PH7_OK;
			break;
		}
	}
	xmlXPathFreeObject(pObj);
	xmlXPathFreeContext(pXCtx);
	DomXPathFnReleaseHold(&sFn);   /* the result's own wrappers hold their nodes now */
	return rc;
}
/*
 * DOMXPath::query(string $expression, ?DOMNode $contextNode = null,
 *                 bool $registerNodeNS = true): DOMNodeList|false
 */
DOM_METHOD(vm_builtin_DOMXPath_query)
{
	return DomXPathEvalRun(pCtx,nArg,apArg,"query",0);
}
/*
 * DOMXPath::evaluate(string $expression, ?DOMNode $contextNode = null,
 *                    bool $registerNodeNS = true): mixed
 */
DOM_METHOD(vm_builtin_DOMXPath_evaluate)
{
	return DomXPathEvalRun(pCtx,nArg,apArg,"evaluate",1);
}
/* DOMXPath::__construct(DOMDocument $document, bool $registerNodeNS = true) */
DOM_METHOD(vm_builtin_DOMXPath_construct)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	if( pThis && PH7_NativeAttrInt(pThis,XP_DEPTH) > 0 ){
		/* A PHP callback of a running evaluation would pull the document and
		 * the registrations out from under it -- php refuses AFTER the
		 * argument screen, so a bad document argument still names itself. */
		return PH7_VmThrowException(pCtx,"Error",
			"Cannot call %z::__construct() while an XPath evaluation is in progress",
			&pThis->pClass->sDisp);
	}
	if( pThis && nArg > 0 && (apArg[0]->iFlags & MEMOBJ_OBJ) ){
		static const char *azForget[] = { XP_NSREG, XP_FNREG, XP_NSFN };
		ph7_value *pSlot;
		int i;
		PH7_NativeSetAttrObj(pCtx->pVm,pThis,XP_DOC,
			(ph7_class_instance *)apArg[0]->x.pOther);
		/* A second construct is php's FRESH context: the prefixes and the PHP
		 * functions registered on the old one are gone, and the namespace
		 * default is the argument's (true when it is omitted), not the old
		 * value. */
		for( i = 0 ; i < (int)SX_ARRAYSIZE(azForget) ; ++i ){
			pSlot = PH7_NativeAttr(pThis,azForget[i]);
			if( pSlot ){
				PH7_MemObjRelease(pSlot);
			}
		}
		PH7_NativeSetAttrInt(pCtx->pVm,pThis,XP_FNMODE,XP_MODE_NONE);
		PH7_NativeSetAttrBool(pCtx->pVm,pThis,XP_NSDEF,
			nArg > 1 ? ph7_value_to_bool(apArg[1]) : 1);
	}
	return PH7_OK;
}
/*
 * DOMXPath::registerNamespace(string $prefix, string $namespace): bool
 *
 * php hands the pair to xmlXPathRegisterNs on its persistent context and
 * answers its status: only the EMPTY prefix refuses (an invalid NCName one is
 * taken, and an empty URI is a registration too -- the prefix then resolves,
 * to a namespace nothing is in). Here the pair goes into the per-object table
 * the next evaluation replays.
 */
DOM_METHOD(vm_builtin_DOMXPath_registerNamespace)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	int nPfx = 0;
	const char *zPfx = nArg > 0 ? ph7_value_to_string(apArg[0],&nPfx) : "";
	ph7_hashmap *pMap;
	ph7_value sKey,sVal;
	if( pThis == 0 || DomResOf(PH7_NativeAttrObj(pThis,XP_DOC)) == 0 ){
		/* Never constructed -- php's context guard comes before anything. */
		return PH7_VmThrowException(pCtx,"Error","Invalid XPath Context");
	}
	if( nPfx < 1 || nArg < 2 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pMap = DomXPathSlotMap(pVm,pThis,XP_NSREG);
	if( pMap == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	PH7_MemObjInitFromString(pVm,&sKey,0);
	PH7_MemObjStringAppend(&sKey,zPfx,(sxu32)nPfx);
	PH7_MemObjInitFromString(pVm,&sVal,0);
	{
		int nUri = 0;
		const char *zUri = ph7_value_to_string(apArg[1],&nUri);
		PH7_MemObjStringAppend(&sVal,zUri,(sxu32)nUri);
	}
	PH7_HashmapInsert(pMap,&sKey,&sVal);
	PH7_MemObjRelease(&sKey);
	PH7_MemObjRelease(&sVal);
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}

/* One row of the $restrict ARRAY: the value must be callable, and the NAME an
 * expression calls it by is the string key when there is one -- php's alias --
 * and otherwise the value coerced to a string (an array callable therefore
 * registers under "Array", with php's own conversion notice). */
struct DomXPathRestrict {
	ph7_context *pCtx;
	ph7_hashmap *pMap;
	sxi32 rc;
};
/* php's name screen for registerPhpFunctions: not empty, and no NUL byte (the
 * NCName grammar is registerPhpFunctionNS's alone). Checked AFTER the value's
 * callability, so a bad callable under a bad name reports the callable. */
static int DomXPathRestrictNameBad(const char *zName,int nName)
{
	return nName < 1 || memchr(zName,0,(size_t)nName) != 0;
}
static int DomXPathRestrictNameOk(struct DomXPathRestrict *pWalk,const char *zName,int nName)
{
	if( DomXPathRestrictNameBad(zName,nName) ){
		pWalk->rc = PH7_VmThrowException(pWalk->pCtx,"ValueError",
			"%s::registerPhpFunctions(): Argument #1 ($restrict) must be an array "
			"containing valid callback names",
			DomXPathClassName(PH7_ContextThis(pWalk->pCtx)));
		return 0;
	}
	return 1;
}
static int DomXPathRestrictRow(ph7_value *pKey,ph7_value *pVal,void *pUserData)
{
	struct DomXPathRestrict *pWalk = (struct DomXPathRestrict *)pUserData;
	ph7_vm *pVm = pWalk->pCtx->pVm;
	char zBuf[128];
	const char *zWhy;
	if( pWalk->rc != PH7_OK ){
		return PH7_OK;
	}
	zWhy = PH7_VmCallableReason(pVm,pVal,zBuf,(int)sizeof(zBuf));
	if( zWhy ){
		pWalk->rc = PH7_VmThrowException(pWalk->pCtx,"TypeError",
			"%s::registerPhpFunctions(): Argument #1 ($restrict) must be an array "
			"with valid callbacks as values, %s",
			DomXPathClassName(PH7_ContextThis(pWalk->pCtx)),zWhy);
		return PH7_ABORT;
	}
	if( pKey && ph7_value_is_string(pKey) ){
		int nKey = 0;
		const char *zKey = ph7_value_to_string(pKey,&nKey);
		if( !DomXPathRestrictNameOk(pWalk,zKey,nKey) ){
			return PH7_ABORT;
		}
		DomXPathMapPut(pVm,pWalk->pMap,zKey,nKey,pVal);
	}else{
		/* A listed callable is named by php's string conversion of it: an
		 * array callable warns and becomes "Array", an object without
		 * __toString() (a Closure) is an Error. The conversion runs on a copy,
		 * since it would otherwise rewrite the map's own value. */
		ph7_value sName;
		int nName = 0;
		const char *zName = 0;
		sxi32 rc;
		PH7_MemObjInit(pVm,&sName);
		PH7_MemObjStore(pVal,&sName);
		rc = PH7_ValueToStringUV(pWalk->pCtx,&sName,&zName,&nName);
		if( rc != PH7_OK ){
			PH7_MemObjRelease(&sName);
			pWalk->rc = rc;
			return PH7_ABORT;
		}
		if( !DomXPathRestrictNameOk(pWalk,zName,nName) ){
			PH7_MemObjRelease(&sName);
			return PH7_ABORT;
		}
		DomXPathMapPut(pVm,pWalk->pMap,zName,nName,pVal);
		PH7_MemObjRelease(&sName);
	}
	return PH7_OK;
}
/*
 * DOMXPath::registerPhpFunctions(array|string|null $restrict = null): void
 *
 * Bare (or null) opens the door to ANY callable name; a string or an array
 * restricts it to the named ones, accumulating across calls -- a later bare
 * call re-opens without forgetting the table, and a later restriction closes
 * it again with everything registered so far still reachable. Each name is
 * screened for callability HERE, so an evaluation never has to.
 */
DOM_METHOD(vm_builtin_DOMXPath_registerPhpFunctions)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	ph7_hashmap *pMap;
	if( pThis == 0 ){
		return PH7_OK;
	}
	if( nArg < 1 || ph7_value_is_null(apArg[0]) ){
		PH7_NativeSetAttrInt(pVm,pThis,XP_FNMODE,XP_MODE_ALL);
		return PH7_OK;
	}
	pMap = DomXPathSlotMap(pVm,pThis,XP_FNREG);
	if( pMap == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	/* Each row is taken as it is screened, but the mode moves only once the
	 * whole argument passed: a refusal keeps whatever mode the object had --
	 * on a fresh one `registerPhpFunctions(['strrev','nope'])` throws and the
	 * next evaluation still says no callbacks were registered, while after a
	 * successful restriction the strrev row it took is live. */
	if( ph7_value_is_array(apArg[0]) ){
		struct DomXPathRestrict sWalk;
		sWalk.pCtx = pCtx;
		sWalk.pMap = pMap;
		sWalk.rc = PH7_OK;
		ph7_array_walk(apArg[0],DomXPathRestrictRow,&sWalk);
		if( sWalk.rc != PH7_OK ){
			return sWalk.rc;
		}
	}else{
		char zBuf[128];
		const char *zWhy = PH7_VmCallableReason(pVm,apArg[0],zBuf,(int)sizeof(zBuf));
		int nName = 0;
		const char *zName = ph7_value_to_string(apArg[0],&nName);
		/* A lone name is screened BEFORE its callability, unlike an array row. */
		if( DomXPathRestrictNameBad(zName,nName) ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"%s::registerPhpFunctions(): Argument #1 ($restrict) must be a valid callback name",
				DomXPathClassName(PH7_ContextThis(pCtx)));
		}
		if( zWhy ){
			return PH7_VmThrowException(pCtx,"TypeError",
				"%s::registerPhpFunctions(): Argument #1 ($restrict) must be a callable, %s",
				DomXPathClassName(PH7_ContextThis(pCtx)),zWhy);
		}
		DomXPathMapPut(pVm,pMap,zName,nName,apArg[0]);
	}
	PH7_NativeSetAttrInt(pVm,pThis,XP_FNMODE,XP_MODE_LIST);
	return PH7_OK;
}
/* php's callback NAME grammar for registerPhpFunctionNS: an XML NCName, which
 * is what an expression can spell as a function name. */
static int DomXPathIsCallbackName(const char *zName,int nName)
{
	int i;
	if( nName < 1 ){
		return 0;
	}
	if( xmlValidateNCName((const xmlChar *)zName,0) != 0 ){
		return 0;
	}
	/* xmlValidateNCName reads to the NUL, and a name may not carry one. */
	for( i = 0 ; i < nName ; ++i ){
		if( zName[i] == 0 ){
			return 0;
		}
	}
	return (int)SyStrlen(zName) == nName;
}
/*
 * DOMXPath::registerPhpFunctionNS(string $namespaceURI, string $name,
 *                                 callable $callable): void
 *
 * php 8.4's narrow door: one callable under one name in the caller's OWN
 * namespace -- no `php:function("name")` indirection, and independent of
 * registerPhpFunctions' mode (it neither needs it nor opens it). php's own
 * URI is refused, the name must be an NCName, and the callable is screened
 * here.
 */
DOM_METHOD(vm_builtin_DOMXPath_registerPhpFunctionNS)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	int nUri = 0,nName = 0;
	const char *zUri = nArg > 0 ? ph7_value_to_string(apArg[0],&nUri) : "";
	const char *zName = nArg > 1 ? ph7_value_to_string(apArg[1],&nName) : "";
	char zBuf[128];
	const char *zWhy;
	ph7_hashmap *pMap;
	SyBlob sKey;
	if( pThis == 0 || nArg < 3 ){
		return PH7_OK;
	}
	if( nUri == (int)sizeof(XP_PHPNS)-1 && SyMemcmp(zUri,XP_PHPNS,(sxu32)nUri) == 0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s::registerPhpFunctionNS(): Argument #1 ($namespaceURI) must not be "
			"\"%s\" because it is reserved by PHP",DomXPathClassName(pThis),XP_PHPNS);
	}
	if( !DomXPathIsCallbackName(zName,nName) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s::registerPhpFunctionNS(): Argument #2 ($name) must be a valid callback name",
			DomXPathClassName(pThis));
	}
	zWhy = PH7_VmCallableReason(pVm,apArg[2],zBuf,(int)sizeof(zBuf));
	if( zWhy ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s::registerPhpFunctionNS(): Argument #3 ($callable) must be a valid callback, %s",
			DomXPathClassName(pThis),zWhy);
	}
	pMap = DomXPathSlotMap(pVm,pThis,XP_NSFN);
	if( pMap == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	/* One key from the pair: a URI cannot carry \x01, so the join is
	 * unambiguous without escaping. */
	SyBlobInit(&sKey,&pVm->sAllocator);
	SyBlobAppend(&sKey,zUri,(sxu32)nUri);
	SyBlobAppend(&sKey,"\1",1);
	SyBlobAppend(&sKey,zName,(sxu32)nName);
	DomXPathMapPut(pVm,pMap,(const char *)SyBlobData(&sKey),(int)SyBlobLength(&sKey),apArg[2]);
	SyBlobRelease(&sKey);
	return PH7_OK;
}

/* ===== Schema validation ===== */

/*
 * The four schema doors -- {XML Schema, RelaxNG} x {a FILE, a STRING} -- and
 * php's `validate()` beside them, all one shape:
 *
 *   parse the schema (loudly: every libxml complaint reaches the caller's
 *   error handler), and if that fails say "Invalid Schema" / "Invalid RelaxNG"
 *   and answer false; otherwise validate the document and answer whether it
 *   came back clean.
 *
 * Only the pair of libxml families differs, so the switch is four calls wide
 * and the plumbing -- the argument screens, the diagnostic capture, the
 * refusals -- is written once.  The names a caller sees are php's: a filename
 * that is empty or carries a NUL is a ValueError naming the argument, raised
 * before anything is opened.
 */
#define DOM_VAL_SCHEMA 0
#define DOM_VAL_RELAX  1

/*
 * A validation run's diagnostics are libxml's printf-style ones, as php's are:
 * php gives the schema and RelaxNG contexts its generic handler (see
 * DomValidateRun), so a validity error reads as the bare message and a schema
 * that will not parse reads as libxml's own report. With
 * `libxml_use_internal_errors(true)` the global structured handler the raw
 * capture window installs takes precedence and feeds `libxml_get_errors()`.
 */
/* php's own last word when a schema will not parse, under the method's name. */
static void DomValidateSaySo(ph7_vm *pVm,const char *zFn,const char *zWhat)
{
	SyBlob sMsg;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	SyBlobFormat(&sMsg,"%s(): %s",zFn,zWhat);
	SyBlobNullAppend(&sMsg);
	PH7_VmThrowError(&(*pVm),0,PH7_CTX_WARNING,(const char *)SyBlobData(&sMsg));
	SyBlobRelease(&sMsg);
}
/*
 * The argument every schema door takes: a filename or the schema itself. The
 * two refusals are php's own and answer before any parse.
 */
static int DomValidateArg(ph7_context *pCtx,int nArg,ph7_value **apArg,int bFile,
	const char *zFn,const char **pzSrc,int *pnSrc,int *pRc)
{
	int nSrc = 0;
	const char *zSrc = nArg > 0 ? ph7_value_to_string(apArg[0],&nSrc) : "";
	const char *zParam = bFile ? "filename" : "source";
	if( bFile && nSrc != (int)SyStrlen(zSrc) ){
		*pRc = PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #1 ($%s) must not contain any null bytes",zFn,zParam);
		return 0;
	}
	if( nSrc < 1 ){
		*pRc = PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #1 ($%s) must not be empty",zFn,zParam);
		return 0;
	}
	*pzSrc = zSrc;
	*pnSrc = nSrc;
	return 1;
}
static int DomValidateRun(ph7_context *pCtx,int nArg,ph7_value **apArg,int iKind,
	int bFile,const char *zFn)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_domnode *pDocNd = DomThisNode(pCtx);
	int nSrc = 0,rc = PH7_OK,iRc;
	const char *zSrc = "";
	sxu32 nMark;
	/* php reads the option word from the SCHEMA pair only; RelaxNG's two
	 * declare no second parameter at all. LIBXML_SCHEMA_CREATE is the one bit
	 * it acts on -- "write the schema's default values into the document". */
	int bCreate = iKind == DOM_VAL_SCHEMA && nArg > 1
		&& (ph7_value_to_int(apArg[1]) & XML_SCHEMA_VAL_VC_I_CREATE) != 0;
	if( !DomValidateArg(pCtx,nArg,apArg,bFile,zFn,&zSrc,&nSrc,&rc) ){
		return rc;
	}
	if( pDocNd == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( bFile && !DomPathResolvable(pCtx,zSrc,nSrc) ){
		DomValidateSaySo(pVm,zFn,iKind == DOM_VAL_SCHEMA
			? "Invalid Schema file source" : "Invalid RelaxNG file source");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php hands every context of the run its printf-style handler and installs
	 * no structured one: a validity error arrives as the bare message (no
	 * "in <file>, line: n"), and a schema that will not even parse arrives as
	 * libxml's own multi-line report. The raw window is that channel, with the
	 * structured handler kept for libxml_use_internal_errors() alone. */
	nMark = PH7_LibxmlCaptureBeginRaw(pVm);
	if( iKind == DOM_VAL_SCHEMA ){
		xmlSchemaParserCtxtPtr pParser = bFile ? xmlSchemaNewParserCtxt(zSrc)
		                                       : xmlSchemaNewMemParserCtxt(zSrc,nSrc);
		xmlSchemaPtr pSchema;
		xmlSchemaValidCtxtPtr pValid;
		if( pParser == 0 ){
			PH7_LibxmlCaptureEnd(pVm,nMark,zFn);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		xmlSchemaSetParserErrors(pParser,(xmlSchemaValidityErrorFunc)PH7_LibxmlGenericErr,
			(xmlSchemaValidityWarningFunc)PH7_LibxmlGenericErr,pVm);
		pSchema = xmlSchemaParse(pParser);
		xmlSchemaFreeParserCtxt(pParser);
		if( pSchema == 0 ){
			PH7_LibxmlCaptureEnd(pVm,nMark,zFn);
			DomValidateSaySo(pVm,zFn,"Invalid Schema");
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		pValid = xmlSchemaNewValidCtxt(pSchema);
		if( pValid == 0 ){
			xmlSchemaFree(pSchema);
			PH7_LibxmlCaptureEnd(pVm,nMark,zFn);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		if( bCreate ){
			xmlSchemaSetValidOptions(pValid,XML_SCHEMA_VAL_VC_I_CREATE);
		}
		xmlSchemaSetValidErrors(pValid,(xmlSchemaValidityErrorFunc)PH7_LibxmlGenericErr,
			(xmlSchemaValidityWarningFunc)PH7_LibxmlGenericErr,pVm);
		iRc = xmlSchemaValidateDoc(pValid,(xmlDocPtr)pDocNd->pNode);
		xmlSchemaFreeValidCtxt(pValid);
		xmlSchemaFree(pSchema);
	}else{
		xmlRelaxNGParserCtxtPtr pParser = bFile ? xmlRelaxNGNewParserCtxt(zSrc)
		                                        : xmlRelaxNGNewMemParserCtxt(zSrc,nSrc);
		xmlRelaxNGPtr pSchema;
		xmlRelaxNGValidCtxtPtr pValid;
		if( pParser == 0 ){
			PH7_LibxmlCaptureEnd(pVm,nMark,zFn);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		xmlRelaxNGSetParserErrors(pParser,(xmlRelaxNGValidityErrorFunc)PH7_LibxmlGenericErr,
			(xmlRelaxNGValidityWarningFunc)PH7_LibxmlGenericErr,pVm);
		pSchema = xmlRelaxNGParse(pParser);
		xmlRelaxNGFreeParserCtxt(pParser);
		if( pSchema == 0 ){
			PH7_LibxmlCaptureEnd(pVm,nMark,zFn);
			DomValidateSaySo(pVm,zFn,"Invalid RelaxNG");
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		pValid = xmlRelaxNGNewValidCtxt(pSchema);
		if( pValid == 0 ){
			xmlRelaxNGFree(pSchema);
			PH7_LibxmlCaptureEnd(pVm,nMark,zFn);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		xmlRelaxNGSetValidErrors(pValid,(xmlRelaxNGValidityErrorFunc)PH7_LibxmlGenericErr,
			(xmlRelaxNGValidityWarningFunc)PH7_LibxmlGenericErr,pVm);
		iRc = xmlRelaxNGValidateDoc(pValid,(xmlDocPtr)pDocNd->pNode);
		xmlRelaxNGFreeValidCtxt(pValid);
		xmlRelaxNGFree(pSchema);
	}
	PH7_LibxmlCaptureEnd(pVm,nMark,zFn);
	ph7_result_bool(pCtx,iRc == 0);
	return PH7_OK;
}
/* DOMDocument::schemaValidate(string $filename, int $flags = 0): bool */
DOM_METHOD(vm_builtin_DOMDocument_schemaValidate)
{
	return DomValidateRun(pCtx,nArg,apArg,DOM_VAL_SCHEMA,TRUE,"DOMDocument::schemaValidate");
}
/* DOMDocument::schemaValidateSource(string $source, int $flags = 0): bool */
DOM_METHOD(vm_builtin_DOMDocument_schemaValidateSource)
{
	return DomValidateRun(pCtx,nArg,apArg,DOM_VAL_SCHEMA,FALSE,"DOMDocument::schemaValidateSource");
}
/* DOMDocument::relaxNGValidate(string $filename): bool */
DOM_METHOD(vm_builtin_DOMDocument_relaxNGValidate)
{
	return DomValidateRun(pCtx,nArg,apArg,DOM_VAL_RELAX,TRUE,"DOMDocument::relaxNGValidate");
}
/* DOMDocument::relaxNGValidateSource(string $source): bool */
DOM_METHOD(vm_builtin_DOMDocument_relaxNGValidateSource)
{
	return DomValidateRun(pCtx,nArg,apArg,DOM_VAL_RELAX,FALSE,"DOMDocument::relaxNGValidateSource");
}
/*
 * php 8.4 declares the same four on the namespaced tree, and declares them on
 * `Dom\Document` -- the ABSTRACT document. A native method answers under the
 * name of the class that DECLARED it and not under the receiver's, so every
 * diagnostic these four raise reads `Dom\Document::` even though the only
 * instance that can reach them is a `Dom\XMLDocument` or a `Dom\HTMLDocument`.
 *
 * The RelaxNG pair is spelled `relaxNg` here where the 2004 tree spells it
 * `relaxNG`: method lookup folds case so the spelling changes no call, but it
 * is what reflection lists and what a ValueError prints, so it is the new
 * tree's own text and not a copy of the old one's.
 */
DOM_METHOD(vm_builtin_DomDocument_schemaValidate)
{
	return DomValidateRun(pCtx,nArg,apArg,DOM_VAL_SCHEMA,TRUE,"Dom\\Document::schemaValidate");
}
DOM_METHOD(vm_builtin_DomDocument_schemaValidateSource)
{
	return DomValidateRun(pCtx,nArg,apArg,DOM_VAL_SCHEMA,FALSE,
		"Dom\\Document::schemaValidateSource");
}
DOM_METHOD(vm_builtin_DomDocument_relaxNgValidate)
{
	return DomValidateRun(pCtx,nArg,apArg,DOM_VAL_RELAX,TRUE,"Dom\\Document::relaxNgValidate");
}
DOM_METHOD(vm_builtin_DomDocument_relaxNgValidateSource)
{
	return DomValidateRun(pCtx,nArg,apArg,DOM_VAL_RELAX,FALSE,
		"Dom\\Document::relaxNgValidateSource");
}
/*
 * DOMDocument::validate(): bool -- against the document's OWN DTD, which is
 * the one question of the five that takes no argument. libxml's validity
 * complaints ("no DTD found!", "root and DTD name do not match") reach the
 * caller through the same per-VM queue every other diagnostic here does.
 */
static int DomValidateDtd(ph7_context *pCtx,const char *zFn)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_domnode *pDocNd = DomThisNode(pCtx);
	xmlValidCtxtPtr pValid;
	sxu32 nMark;
	int iRc;
	if( pDocNd == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	nMark = PH7_LibxmlCaptureBegin(pVm);
	pValid = xmlNewValidCtxt();
	if( pValid == 0 ){
		PH7_LibxmlCaptureEnd(pVm,nMark,zFn);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	iRc = xmlValidateDocument(pValid,(xmlDocPtr)pDocNd->pNode);
	xmlFreeValidCtxt(pValid);
	PH7_LibxmlCaptureEnd(pVm,nMark,zFn);
	ph7_result_bool(pCtx,iRc != 0);
	return PH7_OK;
}
DOM_METHOD(vm_builtin_DOMDocument_validate)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	return DomValidateDtd(pCtx,"DOMDocument::validate");
}
/*
 * php declares the DTD pass on `Dom\XMLDocument` and not on the abstract
 * document above it, because an HTML document has no DTD of its own to be
 * valid against -- so this one answers under the FINAL class's name where the
 * schema four answer under the abstract one's.
 */
DOM_METHOD(vm_builtin_DomXMLDocument_validate)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	return DomValidateDtd(pCtx,"Dom\\XMLDocument::validate");
}
/*
 * The MARKERS libxml leaves around everything it substituted.
 *
 * An XInclude pass wraps each replacement in an XML_XINCLUDE_START /
 * XML_XINCLUDE_END pair, which are nodes in the tree like any other: they
 * answer from `childNodes`, they shift every index after them, and the first
 * child of an element whose only content was an `<xi:include>` is one of them
 * rather than what was included.  php takes them out before answering, so the
 * document a caller gets back is the substituted one and nothing else.  They
 * are parked on the orphan set rather than freed, like every other node this
 * file unlinks.
 */
static void DomDropXIncludeMarks(phl_xmldoc *pShell,xmlNodePtr pNode)
{
	xmlNodePtr pNext;
	while( pNode ){
		pNext = pNode->next;
		if( pNode->type == XML_XINCLUDE_START || pNode->type == XML_XINCLUDE_END ){
			xmlUnlinkNode(pNode);
			DomOrphanAdd(pShell,pNode);
		}else{
			DomDropXIncludeMarks(pShell,pNode->children);
		}
		pNode = pNext;
	}
}
/*
 * A wrapper CUT LOOSE from its node: libxml is about to free the node on its
 * own, so the object stops naming it -- its handle is dropped and it reads
 * from then on as an object with no node behind it (Invalid State from a
 * property, "Couldn't fetch" from a method), which is what php's
 * php_libxml_node_free_resource leaves.
 */
static void DomSeverHeld(ph7_vm *pVm,ph7_hashmap *pCache,xmlNodePtr pNode)
{
	ph7_class_instance *pObj;
	phl_domnode *pNd;
	if( pNode->type == XML_NOTATION_NODE || pNode->_private == 0 ){
		return;
	}
	pObj = (ph7_class_instance *)pNode->_private;
	pNode->_private = 0;
	pNd = DomResOf(pObj);
	if( pNd == 0 || pNd->pNode != (void *)pNode ){
		return;
	}
	if( pCache ){
		ph7_hashmap_node *pEntry = 0;
		ph7_value sKey;
		PH7_MemObjInitFromInt(&(*pVm),&sKey,(sxi64)(sxuptr)pNode);
		if( PH7_HashmapLookup(pCache,&sKey,&pEntry) == SXRET_OK && pEntry ){
			ph7_value *pHit = HashmapExtractNodeValue(pEntry);
			if( pHit && (pHit->iFlags & MEMOBJ_INT)
			 && (ph7_class_instance *)(sxuptr)pHit->x.iVal == pObj ){
				PH7_HashmapUnlinkNode(pEntry,TRUE);
			}
		}
		PH7_MemObjRelease(&sKey);
	}
	DomClearParked(&(*pVm),pObj);
	SyMemBackendFree(&pVm->sAllocator,pNd);
	DomSetSlotNull(&(*pVm),pObj,DOM_RES,sizeof(DOM_RES)-1);
}
static void DomSeverAttrs(ph7_vm *pVm,ph7_hashmap *pCache,xmlNodePtr pElem)
{
	xmlAttrPtr pAttr;
	xmlNodePtr pKid;
	for( pAttr = pElem->properties ; pAttr ; pAttr = pAttr->next ){
		DomSeverHeld(pVm,pCache,(xmlNodePtr)pAttr);
		for( pKid = pAttr->children ; pKid ; pKid = pKid->next ){
			DomSeverHeld(pVm,pCache,pKid);
		}
	}
}
/*
 * php's GH-14702/GH-17847 guard: libxml replaces each `xi:include` element --
 * its fallback content is CLONED into place and the originals freed -- so every
 * wrapper standing on a node of one of those subtrees is cut loose first, or
 * the next read through it walks freed memory.
 */
static void DomXIncludeSever(ph7_vm *pVm,ph7_hashmap *pCache,xmlDocPtr pDoc)
{
	xmlNodePtr pCur = pDoc->children;
	while( pCur ){
		if( pCur->type == XML_ELEMENT_NODE && pCur->ns && pCur->ns->href
		 && xmlStrEqual(pCur->name,XINCLUDE_NODE)
		 && (xmlStrEqual(pCur->ns->href,XINCLUDE_NS)
		  || xmlStrEqual(pCur->ns->href,XINCLUDE_OLD_NS)) ){
			xmlNodePtr pIn = pCur;
			while( pIn ){
				DomSeverHeld(pVm,pCache,pIn);
				if( pIn->type == XML_ELEMENT_NODE ){
					DomSeverAttrs(pVm,pCache,pIn);
				}
				pIn = DomWalkNext(pIn,pCur);
			}
			/* nothing below it can hold another include worth reaching */
			while( pCur && pCur->next == 0 ){
				pCur = pCur->parent;
				if( pCur == (xmlNodePtr)pDoc ){
					pCur = 0;
				}
			}
			pCur = pCur ? pCur->next : 0;
			continue;
		}
		pCur = DomWalkNext(pCur,(xmlNodePtr)pDoc);
	}
}
/*
 * DOMDocument::xinclude(int $options = 0): int|false
 *
 * php answers the COUNT of substitutions libxml made, -1 when one of them
 * failed -- and FALSE when there were none at all, which is not an error and
 * is the one answer a caller has to screen for separately.
 */
static int DomXIncludeRun(ph7_context *pCtx,int nArg,ph7_value **apArg,
	const char *zFn,int bModern)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_domnode *pDocNd = DomThisNode(pCtx);
	int iOpts = nArg > 0 ? ph7_value_to_int(apArg[0]) : 0;
	sxu32 nMark;
	int nDone;
	if( pDocNd == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	DomXIncludeSever(&(*pVm),DomCache(&(*pVm),DomThisDoc(pCtx)),(xmlDocPtr)pDocNd->pNode);
	nMark = PH7_LibxmlCaptureBegin(pVm);
	/* php always adds NOXINCNODE: no START/END marker pair is left around a
	 * substitution -- including the one a FAILED include would otherwise
	 * leave behind as the include element turned marker. */
	nDone = xmlXIncludeProcessFlags((xmlDocPtr)pDocNd->pNode,iOpts | XML_PARSE_NOXINCNODE);
	PH7_LibxmlCaptureEnd(pVm,nMark,zFn);
	if( nDone >= 0 ){
		DomDropXIncludeMarks(pDocNd->pShell,
			((xmlDocPtr)pDocNd->pNode)->children);
	}
	if( bModern ){
		/* The namespaced door declares a plain `int`, so it has nowhere to put
		 * either of the 2004 answers: a failed substitution is an `Invalid
		 * Modification Error` rather than -1, and NO substitutions is the count
		 * 0 rather than false. The warnings libxml queued still stand -- php
		 * raises them and then throws over the top of them. */
		if( nDone < 0 ){
			return DomThrowAlways(pCtx,DOM_ERR_INVALID_MOD);
		}
		ph7_result_int(pCtx,nDone);
		return PH7_OK;
	}
	if( nDone == 0 ){
		ph7_result_bool(pCtx,0);
	}else{
		ph7_result_int(pCtx,nDone);
	}
	return PH7_OK;
}
DOM_METHOD(vm_builtin_DOMDocument_xinclude)
{
	return DomXIncludeRun(pCtx,nArg,apArg,"DOMDocument::xinclude",FALSE);
}
DOM_METHOD(vm_builtin_DomXMLDocument_xinclude)
{
	return DomXIncludeRun(pCtx,nArg,apArg,"Dom\\XMLDocument::xinclude",TRUE);
}

/*
 * DOMDocument::registerNodeClass(string $baseClass, ?string $extendedClass): true
 * Dom\Document::registerNodeClass(string $baseClass, ?string $extendedClass): void
 *
 * php lets a program say which class a node should be WRAPPED in, per
 * document: register `MyElement` against `DOMElement` and every element of
 * that document -- read from the tree or made by a factory -- comes back a
 * MyElement, so a walk can call the program's own methods on what it finds
 * instead of carrying a parallel table of its own.
 *
 * The lookup is by the class the extension would have used and by nothing
 * else: registering against `DOMNode` or `DOMCharacterData` changes NO
 * wrapping, because an element is wrapped as a DOMElement and a text node as a
 * DOMText, and neither name is the one registered.
 *
 * The map is the document's, stored in a hidden slot beside its identity cache
 * and carried by a document CLONE the way the parser directives are.
 */
/* The map, materialized on the document the way its identity cache is. */
static ph7_hashmap * DomNodeClassMap(ph7_vm *pVm,ph7_class_instance *pDoc,int bMake)
{
	ph7_value *pSlot = pDoc ? PH7_NativeAttr(pDoc,DOM_NCLS) : 0;
	if( pSlot == 0 || (!bMake && (pSlot->iFlags & MEMOBJ_HASHMAP) == 0) ){
		return 0;
	}
	if( (pSlot->iFlags & MEMOBJ_HASHMAP) == 0 ){
		if( PH7_MemObjToHashmap(pSlot) != SXRET_OK ){
			return 0;
		}
	}
	return PH7_HashmapCowSeparate(&(*pVm),pSlot);
}
/* The class a node of pDoc's tree is wrapped in: the registered one when the
 * document names it, php's own otherwise. bModern is the FAMILY to spell it in,
 * which is the document's for every caller but ext/simplexml's import doors --
 * those name their own, and a `Dom\\Element` over a DOMDocument's tree is a
 * state php really does reach. */
static const char * DomWrapClassName(ph7_vm *pVm,ph7_class_instance *pDoc,xmlNodePtr pNode,
	int bModern,SyBlob *pOut)
{
	const char *zBase = DomClassOfKind(bModern,pNode);
	ph7_hashmap *pMap = DomNodeClassMap(&(*pVm),pDoc,FALSE);
	ph7_hashmap_node *pEntry = 0;
	ph7_value sKey,*pHit;
	if( pMap == 0 ){
		return zBase;
	}
	PH7_MemObjInitFromString(&(*pVm),&sKey,0);
	PH7_MemObjStringAppend(&sKey,zBase,(sxu32)SyStrlen(zBase));
	if( PH7_HashmapLookup(pMap,&sKey,&pEntry) == SXRET_OK && pEntry ){
		pHit = HashmapExtractNodeValue(pEntry);
		if( pHit && (pHit->iFlags & MEMOBJ_STRING) ){
			SyBlobAppend(pOut,SyBlobData(&pHit->sBlob),SyBlobLength(&pHit->sBlob));
			SyBlobNullAppend(pOut);
			zBase = (const char *)SyBlobData(pOut);
		}
	}
	PH7_MemObjRelease(&sKey);
	return zBase;
}
/* The two doors' one body. bModern picks the tree the base must be derived
 * from -- and with it the ROOT class name a refusal quotes -- while the name a
 * diagnostic answers under is the class that DECLARES the method, which on the
 * modern tree is the abstract `Dom\Document` and never the final document the
 * call was made on. php's modern door returns void where the 2004 one returns
 * true. */
static int DomRegisterNodeClassRun(ph7_context *pCtx,int nArg,ph7_value **apArg,
	int bModern)
{
	const char *zFn = bModern ? "Dom\\Document::registerNodeClass"
		: "DOMDocument::registerNodeClass";
	const char *zRoot = bModern ? "Dom\\Node" : "DOMNode";
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	int nBase = 0,nExt = 0;
	const char *zBase = nArg > 0 ? ph7_value_to_string(apArg[0],&nBase) : "";
	const char *zExt = (nArg > 1 && !ph7_value_is_null(apArg[1]))
		? ph7_value_to_string(apArg[1],&nExt) : 0;
	ph7_class *pBase,*pExt = 0,*pNode;
	ph7_hashmap *pMap;
	ph7_value sKey,sVal;
	pBase = PH7_VmExtractClass(pVm,zBase,(sxu32)nBase,FALSE,0);
	pNode = PH7_VmExtractClass(pVm,zRoot,(sxu32)SyStrlen(zRoot),FALSE,0);
	if( pBase == 0 || pNode == 0 || !PH7_VmInstanceOf(pBase,pNode) ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #1 ($baseClass) must be a class name derived from "
			"%s, %.*s given",zFn,zRoot,nBase,zBase);
	}
	/* A base nothing can be instantiated as registers nothing: php screens it
	 * on BOTH trees, and reaches the refusal on its own classes only here,
	 * where `Dom\Document` itself is abstract. */
	if( pBase->iFlags & PH7_CLASS_ABSTRACT ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #1 ($baseClass) must not be an abstract class",zFn);
	}
	if( zExt ){
		pExt = PH7_VmExtractClass(pVm,zExt,(sxu32)nExt,FALSE,0);
		if( pExt == 0 ){
			return PH7_VmThrowException(pCtx,"TypeError",
				"%s(): Argument #2 ($extendedClass) must be "
				"a valid class name or null, %.*s given",zFn,nExt,zExt);
		}
		if( !PH7_VmInstanceOf(pExt,pBase) ){
			/* php's plain Error here, not a TypeError: the name IS a class, it
			 * is simply the wrong one. */
			return PH7_VmThrowException(pCtx,"Error",
				"%s(): Argument #2 ($extendedClass) must be "
				"a class name derived from %z or null, %.*s given",
				zFn,&pBase->sDisp,nExt,zExt);
		}
		if( pExt->iFlags & PH7_CLASS_ABSTRACT ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"%s(): Argument #2 ($extendedClass) must "
				"not be an abstract class",zFn);
		}
	}
	pMap = DomNodeClassMap(pVm,pThis,TRUE);
	if( pMap == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	/* Keyed by the base's OWN spelling, which is the one the wrap looks up. */
	PH7_MemObjInitFromString(pVm,&sKey,&pBase->sName);
	if( pExt ){
		PH7_MemObjInitFromString(pVm,&sVal,&pExt->sName);
		PH7_HashmapInsert(pMap,&sKey,&sVal);
		PH7_MemObjRelease(&sVal);
	}else{
		ph7_hashmap_node *pEntry = 0;
		if( PH7_HashmapLookup(pMap,&sKey,&pEntry) == SXRET_OK && pEntry ){
			PH7_HashmapUnlinkNode(pEntry,TRUE);
		}
	}
	PH7_MemObjRelease(&sKey);
	if( !bModern ){
		ph7_result_bool(pCtx,1);
	}
	return PH7_OK;
}
DOM_METHOD(vm_builtin_DOMDocument_registerNodeClass)
{
	return DomRegisterNodeClassRun(pCtx,nArg,apArg,FALSE);
}
DOM_METHOD(vm_builtin_DomDocument_registerNodeClass)
{
	return DomRegisterNodeClassRun(pCtx,nArg,apArg,TRUE);
}

/* ===== DOMImplementation ===== */

/*
 * php's factory for the two things that cannot be made from a document that
 * does not exist yet: a DOCTYPE, and a document with a namespaced root.
 *
 * It carries no state at all -- `new DOMImplementation` is enough, its three
 * methods are ordinary instance methods, and `$doc->implementation` answers a
 * FRESH one on every read.
 */

/* A node that belongs to NO document, wrapped and owned the way a constructed
 * one is: parked on the per-VM limbo shell, its own identity-cache holder. The
 * caller owns the reference. */
static ph7_class_instance * DomLimboWrap(ph7_vm *pVm,int bModern,xmlNodePtr pNode)
{
	const char *zClass = DomClassOfKind(bModern,pNode);
	ph7_class *pClass = PH7_VmExtractClass(&(*pVm),zClass,(sxu32)SyStrlen(zClass),FALSE,0);
	ph7_class_instance *pObj = pClass ? PH7_NewClassInstance(&(*pVm),pClass) : 0;
	phl_xmldoc *pShell = pObj ? DomLimboShell(&(*pVm)) : 0;
	phl_domnode *pRes = pShell ? DomNewRes(&(*pVm),pShell,pNode) : 0;
	if( pRes == 0 ){
		if( pObj ){
			PH7_ClassInstanceUnref(pObj);
		}
		return 0;
	}
	DomOrphanAdd(pShell,pNode);
	DomSetRes(&(*pVm),pObj,pRes);
	PH7_NativeSetAttrObj(&(*pVm),pObj,DOM_DOC,pObj);
	DomCacheStore(&(*pVm),pObj,pNode,pObj);
	return pObj;
}
/*
 * DOMImplementation::hasFeature(string $feature, string $version): bool
 *
 * php's table is two rows wide and the version is compared as a STRING: only
 * "1.0", "2.0" and "" are versions at all, and of those "Core" answers for
 * "1.0" alone where "XML" answers for every one. So `hasFeature('Core','2.0')`
 * is false while `hasFeature('XML','2.0')` is true, and `hasFeature('Core','1')`
 * -- a version that is not spelled the way the table spells it -- is false.
 */
DOM_METHOD(vm_builtin_DOMImplementation_hasFeature)
{
	const char *zFeature = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	const char *zVersion = nArg > 1 ? ph7_value_to_string(apArg[1],0) : "";
	int bKnown = DomNameIs(zVersion,"1.0") || DomNameIs(zVersion,"2.0")
		|| zVersion[0] == 0;
	ph7_result_bool(pCtx,bKnown
		&& (DomNameIsCi(zFeature,"XML")
			|| (DomNameIsCi(zFeature,"Core") && DomNameIs(zVersion,"1.0"))));
	return PH7_OK;
}
/*
 * DOMImplementation::createDocumentType(string $qualifiedName,
 *     string $publicId = '', string $systemId = ''): DOMDocumentType
 *
 * The name is not checked at ALL beyond being non-empty -- `1bad`, `a b` and
 * `p:q:r` are each a doctype php builds without a word -- because nothing has
 * parsed it: the name is the bytes the `<!DOCTYPE ...>` line will carry.
 */
DOM_METHOD(vm_builtin_DOMImplementation_createDocumentType)
{
	int nName = 0;
	const char *zName = nArg > 0 ? ph7_value_to_string(apArg[0],&nName) : "";
	const char *zPub = nArg > 1 ? ph7_value_to_string(apArg[1],0) : "";
	const char *zSys = nArg > 2 ? ph7_value_to_string(apArg[2],0) : "";
	ph7_class_instance *pObj;
	xmlDtdPtr pDtd;
	if( nName < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"DOMImplementation::createDocumentType(): Argument #1 ($qualifiedName) "
			"must not be empty");
	}
	/* php reads the name as a URI first, and a percent-encoded NUL anywhere in
	 * it is refused before anything is built (bug 79971): a warning, and false
	 * rather than a doctype. (The same reading cuts a name with an OPAQUE part
	 * to that part, which libxml's parser never reports for a name.) */
	if( strstr(zName,"%00") ){
		PH7_VmThrowError(pCtx->pVm,0,PH7_CTX_WARNING,
			"DOMImplementation::createDocumentType(): URI must not contain percent-encoded NUL bytes");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pDtd = xmlNewDtd(0,(const xmlChar *)zName,
		zPub[0] ? (const xmlChar *)zPub : 0,
		zSys[0] ? (const xmlChar *)zSys : 0);
	if( pDtd == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	pObj = DomLimboWrap(pCtx->pVm,0,(xmlNodePtr)pDtd);
	if( pObj == 0 ){
		xmlFreeDtd(pDtd);
		return PH7_ContextMemoryError(pCtx);
	}
	PH7_NativeResultObject(pCtx,pObj);
	return PH7_OK;
}
/*
 * DOMImplementation::createDocument(?string $namespace = null,
 *     string $qualifiedName = '', ?DOMDocumentType $doctype = null): DOMDocument
 *
 * An empty qualified name is a document with no root at all, which is what
 * makes the three-argument call with only a doctype meaningful.  The name is a
 * QName or nothing (`1bad` and `a:b:c` are the Namespace Error), and the
 * namespace decides what becomes of its PREFIX: with a URI the element is
 * declared under it, and WITHOUT one the prefix is simply dropped -- php
 * builds the element from the local name and hangs the declaration on it
 * afterwards, so `createDocument('', 'p:root')` is `<root/>`.
 *
 * A doctype that already belongs to a document is the Wrong Document Error,
 * so the same DOMDocumentType cannot seed two documents.
 */
DOM_METHOD(vm_builtin_DOMImplementation_createDocument)
{
	ph7_vm *pVm = pCtx->pVm;
	const xmlChar *zUri = DomArgUri(nArg,apArg,0);
	int nName = 0;
	const char *zName = nArg > 1 ? ph7_value_to_string(apArg[1],&nName) : "";
	phl_domnode *pDtdNd = (nArg > 2 && !ph7_value_is_null(apArg[2])) ? DomObjArg(apArg[2]) : 0;
	xmlDtdPtr pDtd = pDtdNd ? (xmlDtdPtr)pDtdNd->pNode : 0;
	ph7_class *pClass;
	ph7_class_instance *pObj;
	phl_xmldoc *pShell;
	phl_domnode *pRes;
	xmlDocPtr pDoc;
	xmlNodePtr pRoot = 0;
	xmlNsPtr pNs = 0;
	xmlChar *zPrefix = 0,*zLocal = 0;
	if( pDtd && pDtd->doc ){
		/* php's own screen, and the reason a doctype seeds ONE document. */
		return DomThrowAlways(pCtx,DOM_ERR_WRONG_DOC);
	}
	if( nName > 0 ){
		if( xmlValidateQName((const xmlChar *)zName,0) != 0 ){
			return DomThrowAlways(pCtx,DOM_ERR_NAMESPACE);
		}
		zLocal = xmlSplitQName2((const xmlChar *)zName,&zPrefix);
		if( zLocal == 0 ){
			zLocal = xmlStrdup((const xmlChar *)zName);
		}
		if( zUri && zUri[0] ){
			/* php asks libxml for the declaration BEFORE it has a node to hang
			 * it on, and takes a refusal (the `xml` prefix over its own URI is
			 * one) as the Namespace Error. */
			pNs = xmlNewNs(0,zUri,zPrefix);
			if( pNs == 0 ){
				if( zLocal ){
					xmlFree(zLocal);
				}
				if( zPrefix ){
					xmlFree(zPrefix);
				}
				return DomThrowAlways(pCtx,DOM_ERR_NAMESPACE);
			}
		}
	}
	pDoc = xmlNewDoc((const xmlChar *)"1.0");
	pClass = pDoc ? PH7_VmExtractClass(pVm,"DOMDocument",sizeof("DOMDocument")-1,FALSE,0) : 0;
	pObj = pClass ? PH7_NewClassInstance(pVm,pClass) : 0;
	pShell = pObj ? PH7_LibxmlNewDoc(pVm,pDoc) : 0;
	pRes = pShell ? DomNewRes(pVm,pShell,pDoc) : 0;
	if( pRes == 0 ){
		if( pDoc && pShell == 0 ){
			xmlFreeDoc(pDoc);
		}
		if( pObj ){
			PH7_ClassInstanceUnref(pObj);
		}
		if( pNs ){
			xmlFreeNs(pNs);
		}
		if( zLocal ){
			xmlFree(zLocal);
		}
		if( zPrefix ){
			xmlFree(zPrefix);
		}
		return PH7_ContextMemoryError(pCtx);
	}
	DomSetRes(pVm,pObj,pRes);
	PH7_NativeSetAttrObj(pVm,pObj,DOM_DOC,pObj);
	if( pDtd ){
		/* The doctype MOVES: it leaves the limbo shell for this document's
		 * tree, and every wrapper of it -- its own and its declarations' --
		 * re-homes on adoptNode's machinery, which is what makes the doctype
		 * answer this document as its `ownerDocument` afterwards rather than
		 * the holder it was its own. */
		ph7_class_instance *pDtdObj = (ph7_class_instance *)apArg[2]->x.pOther;
		DomOrphanRemove(pDtdNd->pShell,(xmlNodePtr)pDtd);
		pDtd->doc = pDoc;
		pDoc->intSubset = pDtd;
		DomLinkLast((xmlNodePtr)pDoc,(xmlNodePtr)pDtd);
		DomAdoptWrappers(pVm,pDtdObj,pObj,pShell,(xmlNodePtr)pDtd);
	}
	if( nName > 0 ){
		pRoot = xmlNewDocNode(pDoc,0,zLocal,0);
		if( pRoot ){
			xmlDocSetRootElement(pDoc,pRoot);
			if( pNs ){
				pNs->next = pRoot->nsDef;
				pRoot->nsDef = pNs;
				xmlSetNs(pRoot,pNs);
				pNs = 0;
			}
		}
	}
	if( pNs ){
		xmlFreeNs(pNs);
	}
	if( zLocal ){
		xmlFree(zLocal);
	}
	if( zPrefix ){
		xmlFree(zPrefix);
	}
	PH7_NativeResultObject(pCtx,pObj);
	return PH7_OK;
}

/* ===== The shared __get dispatch ===== */

/*
 * DOMNode's virtual properties.
 *
 * php exposes these through property handlers on the class; PHL answers them
 * from __get, as the chunk did. Returns 1 when it recognised the name, so a
 * subclass's own __get can state its extras and then defer here -- which is
 * what `parent::__get($name)` did.
 */
static int DomNodeProp(ph7_context *pCtx,const char *zName)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	ph7_class_instance *pDoc = DomThisDoc(pCtx);
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	int bIsDoc = pNode && (pNode->type == XML_DOCUMENT_NODE || pNode->type == XML_HTML_DOCUMENT_NODE);
	if( DomThisModern(pCtx) && !DomHasNsSlot(pNode)
	 && (DomNameIs(zName,"namespaceURI") || DomNameIs(zName,"prefix")
	  || DomNameIs(zName,"localName")) ){
		/* php 8.4 declares the three on Dom\Element and Dom\Attr only, not on
		 * Dom\Node: on a document, a doctype or character data they are not
		 * properties at all, and the read is the Undefined property warning. */
		return 0;
	}
	if( DomNameIs(zName,"nodeName") ){
		DomNodeName(pCtx,pNode);
	}else if( DomNameIs(zName,"nodeValue") ){
		/* The 2004 reader answers an ELEMENT's descendant text here, which is
		 * what its `textContent` answers too. php 8.4 went back to the standard:
		 * `nodeValue` is null for everything that is not character data, a
		 * processing instruction or an attribute, and `textContent` is the only
		 * one of the pair that walks the subtree. */
		if( DomThisModern(pCtx) && pNode != 0
		 && pNode->type != XML_TEXT_NODE && pNode->type != XML_CDATA_SECTION_NODE
		 && pNode->type != XML_COMMENT_NODE && pNode->type != XML_PI_NODE
		 && pNode->type != XML_ATTRIBUTE_NODE ){
			ph7_result_null(pCtx);
		}else{
			DomNodeValue(pCtx,pNode);
		}
	}else if( DomNameIs(zName,"nodeType") ){
		ph7_result_int(pCtx,DomNodeTypeOf(pNode));
	}else if( DomNameIs(zName,"textContent") ){
		/* Null, in the new tree, for the two kinds the standard says have no
		 * text at all -- a document and a doctype -- where the 2004 reader
		 * answers "" for both. */
		if( DomThisModern(pCtx) && DomModernTextless(pNode) ){
			ph7_result_null(pCtx);
		}else{
			DomTextContent(pCtx,pNode);
		}
	}else if( DomNameIs(zName,"parentNode") ){
		DomResultNodeOf(pCtx,pNd,pNode ? pNode->parent : 0);
	}else if( DomNameIs(zName,"firstChild") ){
		/* Through the entity-reference resolver: an ADOPTED constructed
		 * reference's raw children are cleared, and php's reader answers the
		 * document's declaration anyway.
		 *
		 * Both ends are gated on php's dom_node_children_valid, which the
		 * DOCTYPE is not: libxml links a DTD's declarations as its children
		 * and php's `firstChild`/`lastChild`/`hasChildNodes()` answer null,
		 * null and false there all the same -- while `childNodes` (which does
		 * NOT consult it) lists them. */
		DomResultNodeOf(pCtx,pNd,DomNodeChildFirst(pNode));
	}else if( DomNameIs(zName,"lastChild") ){
		DomResultNodeOf(pCtx,pNd,DomNodeChildLast(pNode));
	}else if( DomNameIs(zName,"nextSibling") ){
		DomResultNodeOf(pCtx,pNd,
			DomAttrSiblingNext(DomThisModern(pCtx),pNd ? pNd->pShell : 0,pNode));
	}else if( DomNameIs(zName,"previousSibling") ){
		DomResultNodeOf(pCtx,pNd,
			DomAttrSiblingPrev(DomThisModern(pCtx),pNd ? pNd->pShell : 0,pNode));
	}else if( DomNameIs(zName,"ownerDocument") ){
		/* A document has no owner document, which is also why DomWrap answers
		 * the document itself rather than a second wrapper for it. The NODE's
		 * document is the source of truth, not the $__doc slot: a constructed
		 * ownerless node's slot points at its own holder, and php answers
		 * null there until an insertion adopts it. */
		DomResultWrap(pCtx,(bIsDoc || pNode == 0 || pNode->doc == 0) ? 0 : pDoc);
	}else if( DomNameIs(zName,"parentElement") ){
		/* php's `?DOMElement`: the parent when it IS an element, so a root
		 * element (whose parent is the document) answers null. An ATTRIBUTE
		 * answers its element -- libxml parents an attribute, and php reports
		 * that parent from both this property and `parentNode`. */
		xmlNodePtr pPar = pNode ? pNode->parent : 0;
		DomResultNodeOf(pCtx,pNd,(pPar && pPar->type == XML_ELEMENT_NODE) ? pPar : 0);
	}else if( DomNameIs(zName,"namespaceURI") ){
		DomNamespaceUri(pCtx,pNode);
	}else if( DomNameIs(zName,"prefix") ){
		/* php 8.4 declares it `?string` on the element and the attribute, where
		 * the 2004 DOMNode declares plain `string`: the same absent prefix reads
		 * null in one tree and "" in the other. */
		if( DomThisModern(pCtx)
		 && (!DomHasNsSlot(pNode) || pNode->ns == 0 || pNode->ns->prefix == 0) ){
			ph7_result_null(pCtx);
		}else{
			DomPrefix(pCtx,pNode);
		}
	}else if( DomNameIs(zName,"localName") ){
		DomLocalName(pCtx,pNode);
	}else if( DomNameIs(zName,"isConnected") ){
		ph7_result_bool(pCtx,DomIsConnected(pNode));
	}else if( DomNameIs(zName,"baseURI") ){
		/* php's is libxml's own xmlNodeGetBase(): the nearest `xml:base` on the
		 * way up, resolved against the DOCUMENT's URI, and that URI itself when
		 * no ancestor declares one. So it answers null exactly when the document
		 * was never given a URI -- a `new DOMDocument()` that was not loaded --
		 * and a node created and never appended still answers its document's. */
		xmlChar *zBase = pNode ? xmlNodeGetBase(pNode->doc,pNode) : 0;
		if( zBase ){
			ph7_result_string(pCtx,(const char *)zBase,-1);
			xmlFree(zBase);
		}else if( DomRecvIsModern(pCtx) ){
			/* php 8.4's reader (registered on the Dom\Node CLASS, so a node no
			 * document owns reads it too) never answers null: the document's
			 * URL, then `about:blank` -- which is what an HTML document's base
			 * reads, where libxml's xmlNodeGetBase looks for a `<base>` instead
			 * of falling back to the document URI. */
			ph7_result_string(pCtx,(pNode && pNode->doc && pNode->doc->URL)
				? (const char *)pNode->doc->URL : "about:blank",-1);
		}else{
			ph7_result_null(pCtx);
		}
	}else if( DomNameIs(zName,"childNodes") ){
		ph7_class_instance *pList = DomNewCollection(pVm,
			DomCollClassFor(pCtx,pDoc,"DOMNodeList","Dom\\NodeList"),pDoc,DNL_CHILD,pThis,0,0,0);
		if( pList == 0 ){
			return -1;
		}
		PH7_NativeResultObject(pCtx,pList);
	}else if( DomNameIs(zName,"attributes") ){
		/* php: NULL for anything that is not an element. */
		if( pNode == 0 || pNode->type != XML_ELEMENT_NODE ){
			ph7_result_null(pCtx);
		}else{
			ph7_class_instance *pMap = DomNewCollection(pVm,
				DomCollClassFor(pCtx,pDoc,"DOMNamedNodeMap","Dom\\NamedNodeMap"),
				pDoc,DNL_CHILD,pThis,0,0,0);
			if( pMap == 0 ){
				return -1;
			}
			PH7_NativeResultObject(pCtx,pMap);
		}
	}else{
		return 0;
	}
	return 1;
}
/*
 * Is this receiver a node class with NO node behind it?
 *
 * `new DOMNode()`, `new DOMCharacterData()`, `new DOMEntity()`, `new DOMNotation()`,
 * `new DOMDocumentType()` and `new DOMNameSpaceNode()` all construct in php and none
 * of them builds a libxml node -- so every property handler on such an object fetches
 * a null pointer and answers php's `DOMException: Invalid State Error`, on a read and
 * on an `isset()` alike. A name the class does NOT declare never reaches a handler at
 * all and keeps the ordinary undefined-property warning, which is why the test is
 * against the DECLARATION rather than against the reader.
 */
static int DomNodeLess(ph7_context *pCtx,const char *zName)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	phl_domnode *pNd;
	if( pThis == 0 || PH7_NativeAttr(pThis,DOM_RES) == 0 ){
		return 0;   /* not one of the classes that carries a node at all */
	}
	pNd = DomResOf(pThis);
	if( pNd && pNd->pNode ){
		return 0;
	}
	return PH7_ClassExtractAttribute(pThis->pClass,zName,(sxu32)SyStrlen(zName)) != 0;
}
/*
 * The write half. A per-class WRITER answers one of these; the name it does
 * not write is looked up in the class's READER by the property HOOK, which
 * decides between php's two refusals -- a property the table carries is
 * read-only, one it does not is nothing this class answers and goes back on
 * the ordinary path (where PHL's scope policy meets a dynamic property).
 */
#define DOM_SET_UNKNOWN  0   /* not a property of this class */
#define DOM_SET_DONE     1   /* written, or a refusal already raised into *pRc */
/*
 * php's `Cannot modify readonly property C::$p`, worded under the INSTANCE's
 * class so a userland subclass of DOMElement is reported under its own name.
 *
 * Three writers refuse a name of their own HERE rather than by declining it: the
 * two DTD halves whose read-only properties are DEPRECATED (php's readonly Error
 * carries no deprecation notice, and the reader would have raised one) and the
 * document's read-only four for the same reason.
 */
static sxi32 DomRefuseWrite(ph7_context *pCtx,const char *zName)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	if( pThis == 0 ){
		return PH7_OK;
	}
	return DomPropThrow(pCtx,"Error",0,"Cannot modify readonly property %z::$%s",
		&pThis->pClass->sName,zName);
}
/* A libxml string slot answered as php answers it: the bytes, or null when the
 * document never carried one (`encoding` on a declaration-less document). */
static void DomResultXmlStr(ph7_context *pCtx,const xmlChar *zVal)
{
	if( zVal ){
		ph7_result_string(pCtx,(const char *)zVal,-1);
	}else{
		ph7_result_null(pCtx);
	}
}
/*
 * The DOCUMENT's own state block.
 *
 * Nine of php's twenty-two DOMDocument properties are the XML DECLARATION and
 * the document's URI, read straight off libxml's xmlDoc -- and php spells most
 * of them twice, once under the DOM level-3 name and once under the level-1 one
 * it kept for compatibility (`version`/`xmlVersion`, `encoding`/`xmlEncoding`,
 * `standalone`/`xmlStandalone`).  The pairs are not synonyms in every
 * direction: `xmlEncoding` and `actualEncoding` READ the same slot `encoding`
 * writes and are themselves read-only, which is what makes `$d->xmlEncoding =
 * 'UTF-8'` php's readonly Error and `$d->encoding = 'UTF-8'` the write that
 * changes the bytes `saveXML()` emits.
 *
 * `actualEncoding` and `config` carry php 8.4's #[\Deprecated]: the notice
 * fires on a READ and on an `isset()` alike (both go through php's property
 * handler), which is why it is raised HERE rather than in __get -- and NOT on a
 * write, where the readonly refusal comes first and is raised by the writer
 * below without consulting this reader.
 */
/* Is the receiver a document of php 8.4's tree? Only that tree's five extra
 * names are answered, and only there does an absent encoding or URI read as ""
 * rather than null -- the new declarations are plain `string` where the 2004
 * ones are `?string`. */
static int DomThisModern(ph7_context *pCtx)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	ph7_value *pDoc = pThis ? PH7_NativeAttr(pThis,DOM_DOC) : 0;
	return pDoc != 0 && (pDoc->iFlags & MEMOBJ_OBJ) != 0
		&& DomDocFlag((ph7_class_instance *)pDoc->x.pOther,DOM_F_MODERN);
}
/*
 * The five names php 8.4's document has that the 2004 one does not: the WHATWG
 * spellings of the two things a document knows about itself, and the three HTML
 * ones. `characterSet`, `charset` and `inputEncoding` are one answer under three
 * names, and it is the EFFECTIVE encoding -- a document parsed from source that
 * carries no declaration still reads "UTF-8", where the 2004 `xmlEncoding`
 * reads null for the same document.
 *
 * `body`, `head` and `title` are the HTML document's, and an XML one answers the
 * empty shape for each rather than refusing: null, null and "".
 */
/*
 * php's `body` and `head`, which are questions about the DOCUMENT ELEMENT and
 * not searches: both answer null unless the root is an `html` element IN THE
 * HTML NAMESPACE, and then it is the first CHILD of that root -- again in the
 * HTML namespace -- whose name matches. `head` matches `head` alone; `body`
 * matches `body` OR `frameset`, so a frameset document answers its frameset
 * through `body`. Nothing below the root is looked at, so a `<body>` nested
 * inside a `<div>` is not the document's body.
 *
 * An XML document is asked the same way rather than refusing, which is why a
 * `Dom\XMLDocument` over an xhtml `<html>` root answers its two elements too.
 */
static xmlNodePtr DomHtmlDocRootChild(xmlDocPtr pDoc,int bBody)
{
	xmlNodePtr pRoot = pDoc ? xmlDocGetRootElement(pDoc) : 0;
	xmlNodePtr pCur;
	if( pRoot == 0 || !DomNodeIsHtmlNs(pRoot)
	 || !xmlStrEqual(pRoot->name,(const xmlChar *)"html") ){
		return 0;
	}
	for( pCur = pRoot->children ; pCur ; pCur = pCur->next ){
		if( pCur->type != XML_ELEMENT_NODE || !DomNodeIsHtmlNs(pCur) ){
			continue;
		}
		if( bBody ){
			if( xmlStrEqual(pCur->name,(const xmlChar *)"body")
			 || xmlStrEqual(pCur->name,(const xmlChar *)"frameset") ){
				return pCur;
			}
		}else if( xmlStrEqual(pCur->name,(const xmlChar *)"head") ){
			return pCur;
		}
	}
	return 0;
}
/* Pre-order tree walk, stopping when the climb reaches pTop. */
static xmlNodePtr DomTreeNext(xmlNodePtr pNode,xmlNodePtr pTop)
{
	if( pNode->children ){
		return pNode->children;
	}
	while( pNode && pNode != pTop ){
		if( pNode->next ){
			return pNode->next;
		}
		pNode = pNode->parent;
	}
	return 0;
}
/*
 * "The title element" is the first `title` in the HTML namespace anywhere in
 * the document in TREE ORDER -- not a child of `head`, and not confined to it:
 * a document whose only `<title>` sits in the body answers that one.
 */
static xmlNodePtr DomHtmlTitleElem(xmlDocPtr pDoc)
{
	xmlNodePtr pCur = pDoc ? pDoc->children : 0;
	while( pCur ){
		if( pCur->type == XML_ELEMENT_NODE && DomNodeIsHtmlNs(pCur)
		 && xmlStrEqual(pCur->name,(const xmlChar *)"title") ){
			return pCur;
		}
		pCur = DomTreeNext(pCur,(xmlNodePtr)pDoc);
	}
	return 0;
}
/* The SVG rule is the narrower one: a direct CHILD of the root, in the SVG
 * namespace, and no walk at all. */
static xmlNodePtr DomSvgTitleChild(xmlNodePtr pRoot)
{
	xmlNodePtr pCur;
	for( pCur = pRoot ? pRoot->children : 0 ; pCur ; pCur = pCur->next ){
		if( pCur->type == XML_ELEMENT_NODE && DomNodeIsSvgNs(pCur)
		 && xmlStrEqual(pCur->name,(const xmlChar *)"title") ){
			return pCur;
		}
	}
	return 0;
}
/* Is the document element an SVG `<svg>`? The two title rules split on it. */
static int DomRootIsSvg(xmlNodePtr pRoot)
{
	return pRoot && DomNodeIsSvgNs(pRoot)
		&& xmlStrEqual(pRoot->name,(const xmlChar *)"svg");
}
/*
 * "Child text content": the TEXT and CDATA children only, concatenated. An
 * element child contributes nothing, so a `<title>o<b>u</b>ter</title>` built
 * by hand reads "oter" -- while the same source PARSED as HTML reads
 * "o<b>u</b>ter", because `title` is raw text there and the markup never
 * became an element.
 */
static void DomChildTextContent(xmlNodePtr pNode,SyBlob *pOut)
{
	xmlNodePtr pCur;
	for( pCur = pNode ? pNode->children : 0 ; pCur ; pCur = pCur->next ){
		if( (pCur->type == XML_TEXT_NODE || pCur->type == XML_CDATA_SECTION_NODE)
		 && pCur->content ){
			SyBlobAppend(pOut,pCur->content,
				(sxu32)SyStrlen((const char *)pCur->content));
		}
	}
}
/* WHATWG's five ASCII whitespace characters. The vertical tab is NOT one of
 * them, so a title built around one keeps it. */
static int DomAsciiSpace(int c)
{
	return c == 0x09 || c == 0x0A || c == 0x0C || c == 0x0D || c == 0x20;
}
/* "Strip and collapse ASCII whitespace": leading and trailing runs go, and
 * every interior run becomes ONE space whatever it was made of. */
static void DomStripCollapse(SyBlob *pIn,SyBlob *pOut)
{
	const unsigned char *zIn = (const unsigned char *)SyBlobData(pIn);
	sxu32 n = SyBlobLength(pIn),i = 0;
	int bGap = 0;
	while( i < n && DomAsciiSpace(zIn[i]) ){
		++i;
	}
	for( ; i < n ; ++i ){
		if( DomAsciiSpace(zIn[i]) ){
			bGap = 1;
			continue;
		}
		if( bGap ){
			SyBlobAppend(pOut," ",sizeof(char));
			bGap = 0;
		}
		SyBlobAppend(pOut,&zIn[i],sizeof(char));
	}
}
static int DomModernDocProp(ph7_context *pCtx,const char *zName,xmlDocPtr pDoc)
{
	if( DomNameIs(zName,"implementation") ){
		/* ONE object per document, minted on the first read and kept in a
		 * hidden slot -- php's, and the visible difference from the 2004
		 * document, whose reader answers a fresh DOMImplementation every time.
		 * Two documents still answer two, so it is the DOCUMENT's and not the
		 * request's. */
		ph7_vm *pVm = pCtx->pVm;
		ph7_class_instance *pThis = PH7_ContextThis(pCtx);
		ph7_class_instance *pImpl = pThis ? PH7_NativeAttrObj(pThis,DOM_IMPL) : 0;
		if( pImpl == 0 && pThis ){
			ph7_class *pClass = PH7_VmExtractClass(pVm,"Dom\\Implementation",
				sizeof("Dom\\Implementation")-1,FALSE,0);
			pImpl = pClass ? PH7_NewClassInstance(pVm,pClass) : 0;
			if( pImpl ){
				/* The slot takes its own reference and this one goes back. */
				PH7_NativeSetAttrObj(pVm,pThis,DOM_IMPL,pImpl);
				PH7_ClassInstanceUnref(pImpl);
				pImpl = PH7_NativeAttrObj(pThis,DOM_IMPL);
			}
		}
		DomResultWrap(pCtx,pImpl);
		return 1;
	}
	if( DomNameIs(zName,"URL") || DomNameIs(zName,"documentURI") ){
		const xmlChar *zUrl = pDoc ? pDoc->URL : 0;
		ph7_result_string(pCtx,zUrl ? (const char *)zUrl : "",-1);
		return 1;
	}
	if( DomNameIs(zName,"characterSet") || DomNameIs(zName,"charset")
	 || DomNameIs(zName,"inputEncoding") || DomNameIs(zName,"xmlEncoding") ){
		const xmlChar *zEnc = pDoc ? pDoc->encoding : 0;
		ph7_result_string(pCtx,zEnc ? (const char *)zEnc : "UTF-8",-1);
		return 1;
	}
	if( DomNameIs(zName,"title") ){
		xmlNodePtr pRoot = pDoc ? xmlDocGetRootElement(pDoc) : 0;
		xmlNodePtr pTitle = DomRootIsSvg(pRoot) ? DomSvgTitleChild(pRoot)
			: (pRoot ? DomHtmlTitleElem(pDoc) : 0);
		SyBlob sRaw,sOut;
		SyBlobInit(&sRaw,&pCtx->pVm->sAllocator);
		SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
		DomChildTextContent(pTitle,&sRaw);
		DomStripCollapse(&sRaw,&sOut);
		ph7_result_string(pCtx,SyBlobLength(&sOut) ? (const char *)SyBlobData(&sOut) : "",
			(int)SyBlobLength(&sOut));
		SyBlobRelease(&sRaw);
		SyBlobRelease(&sOut);
		return 1;
	}
	if( DomNameIs(zName,"body") || DomNameIs(zName,"head") ){
		DomResultNodeOf(pCtx,DomThisNode(pCtx),
			DomHtmlDocRootChild(pDoc,DomNameIs(zName,"body")));
		return 1;
	}
	return 0;
}
static int DomDocStateProp(ph7_context *pCtx,const char *zName,xmlDocPtr pDoc,int bDepr)
{
	int bDeprAe = DomNameIs(zName,"actualEncoding");
	if( DomThisModern(pCtx) ){
		if( DomModernDocProp(pCtx,zName,pDoc) ){
			return 1;
		}
		if( bDeprAe || DomNameIs(zName,"config") || DomNameIs(zName,"encoding")
		 || DomNameIs(zName,"version") || DomNameIs(zName,"standalone") ){
			/* DOMDocument's own names: php 8.4's documents have none of them
			 * (no property, no isset, the undefined-property warning) */
			return 0;
		}
	}
	if( bDeprAe || DomNameIs(zName,"config") ){
		/* ...and NOT on the get_debug_info walk either: php marks the DECLARATION
		 * deprecated and its debug handler reads the C function behind it, so
		 * print_r()/var_dump() of a document raise nothing (bDepr is 0 there). */
		if( bDepr ){
			PH7_VmThrowError(pCtx->pVm,0,8192 /* E_DEPRECATED */,
				bDeprAe ? "Property DOMDocument::$actualEncoding is deprecated"
				        : "Property DOMDocument::$config is deprecated");
		}
		/* `config` is php's DOM level-3 configuration slot and has never been
		 * filled in there: the handler answers null and nothing else. */
		if( bDeprAe ){
			DomResultXmlStr(pCtx,pDoc ? pDoc->encoding : 0);
		}else{
			ph7_result_null(pCtx);
		}
		return 1;
	}
	if( DomNameIs(zName,"encoding") || DomNameIs(zName,"xmlEncoding") ){
		DomResultXmlStr(pCtx,pDoc ? pDoc->encoding : 0);
		return 1;
	}
	if( DomNameIs(zName,"version") || DomNameIs(zName,"xmlVersion") ){
		DomResultXmlStr(pCtx,pDoc ? pDoc->version : 0);
		return 1;
	}
	if( DomNameIs(zName,"documentURI") ){
		DomResultXmlStr(pCtx,pDoc ? pDoc->URL : 0);
		return 1;
	}
	if( DomNameIs(zName,"standalone") || DomNameIs(zName,"xmlStandalone") ){
		/* libxml records four states in one int -- no declaration (-1), a
		 * declaration without the attribute (-2), `no` (0) and `yes` (1) -- and
		 * php's bool is true for the last one only. */
		ph7_result_bool(pCtx,pDoc != 0 && pDoc->standalone == 1);
		return 1;
	}
	return 0;
}
/*
 * The three DOMParentNode properties.  php declares them on the three
 * implementers ONLY -- DOMDocument, DOMElement and DOMDocumentFragment -- so
 * `$text->childElementCount` is the Undefined property warning there, which
 * is why childElementCount cannot live in DomNodeProp (it did, and every node
 * kind answered 0 in silence where php warns and answers null).
 */
static int DomParentNodeProp(ph7_context *pCtx,const char *zName)
{
	int bLast;
	if( DomNameIs(zName,"children") ){
		ph7_class_instance *pThis = PH7_ContextThis(pCtx);
		ph7_class_instance *pList = DomChildrenOf(pCtx->pVm,pThis,DomThisDoc(pCtx));
		if( pList == 0 ){
			PH7_ContextMemoryError(pCtx);
		}else{
			PH7_NativeResultObject(pCtx,pList);
		}
		return 1;
	}
	bLast = DomNameIs(zName,"lastElementChild");
	if( bLast || DomNameIs(zName,"firstElementChild") ){
		phl_domnode *pNd = DomThisNode(pCtx);
		xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
		xmlNodePtr pChild = pNode ? (bLast ? pNode->last : pNode->children) : 0;
		while( pChild && pChild->type != XML_ELEMENT_NODE ){
			pChild = bLast ? pChild->prev : pChild->next;
		}
		DomResultNodeOf(pCtx,pNd,pChild);
		return 1;
	}
	if( DomNameIs(zName,"childElementCount") ){
		phl_domnode *pNd = DomThisNode(pCtx);
		ph7_result_int(pCtx,DomChildCount(pNd ? (xmlNodePtr)pNd->pNode : 0,1));
		return 1;
	}
	return 0;
}
/*
 * The two DOMChildNode-side properties.  php declares them on DOMElement and
 * DOMCharacterData only -- an attribute, a PI or the document warns Undefined
 * property -- and they skip every node kind that is not an element.
 */
static int DomChildNodeProp(ph7_context *pCtx,const char *zName)
{
	int bNext = DomNameIs(zName,"nextElementSibling");
	if( bNext || DomNameIs(zName,"previousElementSibling") ){
		phl_domnode *pNd = DomThisNode(pCtx);
		xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
		xmlNodePtr pSib = pNode ? (bNext ? pNode->next : pNode->prev) : 0;
		while( pSib && pSib->type != XML_ELEMENT_NODE ){
			pSib = bNext ? pSib->next : pSib->prev;
		}
		DomResultNodeOf(pCtx,pNd,pSib);
		return 1;
	}
	return 0;
}
/* DOMDocument adds documentElement and the state block above. */
static int DomDocPropEx(ph7_context *pCtx,const char *zName,int bDepr)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	if( DomDocFlag(PH7_ContextThis(pCtx),DOM_F_HTML)
	 && (DomNameIs(zName,"xmlEncoding") || DomNameIs(zName,"xmlVersion")
	  || DomNameIs(zName,"xmlStandalone")) ){
		/* php states all three on `Dom\\XMLDocument` and none of them on the
		 * HTML document beside it, so reading one there is an undefined
		 * property -- warning and all -- and not the tree's own answer. The
		 * screen is here rather than beside each reader because `xmlEncoding`
		 * is answered by the namespaced reader ahead of the shared one. */
		return 0;
	}
	if( DomNameIs(zName,"documentElement") ){
		DomResultNodeOf(pCtx,pNd,pNd ? xmlDocGetRootElement((xmlDocPtr)pNd->pNode) : 0);
		return 1;
	}
	if( DomNameIs(zName,"implementation") ){
		/* php 8.4's document keeps ONE and answers it every time; this reader is
		 * shared, so the namespaced receiver is handed straight over. */
		if( DomThisModern(pCtx) ){
			return DomModernDocProp(pCtx,zName,pNd ? (xmlDocPtr)pNd->pNode : 0);
		}
		/* A FRESH object on every read, which is the 2004 document's: the class
		 * has no state and nothing ties one to a document. */
		{ ph7_class *pClass = PH7_VmExtractClass(pCtx->pVm,"DOMImplementation",
			sizeof("DOMImplementation")-1,FALSE,0);
		ph7_class_instance *pImpl = pClass ? PH7_NewClassInstance(pCtx->pVm,pClass) : 0;
		if( pImpl ){
			PH7_NativeResultObject(pCtx,pImpl);
		}else{
			ph7_result_null(pCtx);
		}
		}
		return 1;
	}
	if( DomNameIs(zName,"doctype") ){
		/* The INTERNAL subset alone, which is php's: a DTD pulled in from the
		 * SYSTEM identifier lands in `extSubset` and is not what `doctype`
		 * answers. Null for a document that declares none. */
		DomResultNodeOf(pCtx,pNd,
			pNd ? (xmlNodePtr)xmlGetIntSubset((xmlDocPtr)pNd->pNode) : 0);
		return 1;
	}
	if( DomDocStateProp(pCtx,zName,pNd ? (xmlDocPtr)pNd->pNode : 0,bDepr) ){
		return 1;
	}
	{
		/* The seven directives, out of the one hidden word that holds them. */
		sxu32 i;
		for( i = 0 ; i < SX_ARRAYSIZE(aDomDocFlag) ; ++i ){
			if( DomNameIs(zName,aDomDocFlag[i].zName) ){
				if( DomThisModern(pCtx)
				 && (aDomDocFlag[i].iBit != DOM_F_FORMAT_OUTPUT
				  || DomDocFlag(PH7_ContextThis(pCtx),DOM_F_HTML)) ){
					/* the parser directives are DOMDocument's; of the seven a
					 * Dom\XMLDocument has formatOutput alone, and a
					 * Dom\HTMLDocument none */
					return 0;
				}
				ph7_result_bool(pCtx,
					DomDocFlag(PH7_ContextThis(pCtx),aDomDocFlag[i].iBit));
				return 1;
			}
		}
	}
	if( DomParentNodeProp(pCtx,zName) ){
		return 1;
	}
	return DomNodeProp(pCtx,zName);
}
static int DomDocProp(ph7_context *pCtx,const char *zName)
{
	return DomDocPropEx(pCtx,zName,1);
}
/* The same reader with php's two #[\Deprecated] notices held back: the
 * get_debug_info walk below reads the handler, not the declaration. */
static int DomDocPropQuiet(ph7_context *pCtx,const char *zName)
{
	return DomDocPropEx(pCtx,zName,0);
}
/*
 * DOMDocumentType: what the `<!DOCTYPE ...>` line SAYS.
 *
 * The DTD node has been reachable all along (`$doc->firstChild` on any document
 * carrying a doctype), so what was missing was not the node but every question
 * about it: the class, so `instanceof DOMDocumentType` and `get_class()`
 * answer, and the four identifiers a program reads off one.
 *
 * php's `publicId`/`systemId` here are plain strings that answer "" when the
 * declaration carries none -- unlike DOMEntity's, which are `?string` and null
 * for the same absence -- so the two classes cannot share a reader.
 */
static xmlDtdPtr DomThisDtd(ph7_context *pCtx)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	if( pNode == 0
	 || (pNode->type != XML_DTD_NODE && pNode->type != XML_DOCUMENT_TYPE_NODE) ){
		return 0;
	}
	return (xmlDtdPtr)pNode;
}
/*
 * `internalSubset`: the bytes BETWEEN the brackets, rebuilt by dumping each
 * declaration the subset holds.  php reads them off the DOCUMENT's internal
 * subset rather than the receiver's own children -- so a doctype cloned out of
 * a document that has none answers null -- and answers null, not "", when
 * there is no subset to dump at all.
 */
static void DomInternalSubset(ph7_context *pCtx,xmlDtdPtr pDtd)
{
	xmlDtdPtr pSub = (pDtd && pDtd->doc) ? xmlGetIntSubset(pDtd->doc) : 0;
	xmlNodePtr pChild = pSub ? pSub->children : 0;
	xmlBufferPtr pBuf;
	xmlOutputBufferPtr pOut;
	if( pChild == 0 ){
		ph7_result_null(pCtx);
		return;
	}
	pBuf = xmlBufferCreate();
	pOut = pBuf ? xmlOutputBufferCreateBuffer(pBuf,0) : 0;
	if( pOut == 0 ){
		if( pBuf ){
			xmlBufferFree(pBuf);
		}
		ph7_result_null(pCtx);
		return;
	}
	for( ; pChild ; pChild = pChild->next ){
		xmlNodeDumpOutput(pOut,pSub->doc,pChild,0,0,0);
	}
	xmlOutputBufferFlush(pOut);
	ph7_result_string(pCtx,(const char *)xmlBufferContent(pBuf),(int)xmlBufferLength(pBuf));
	xmlOutputBufferClose(pOut);
	xmlBufferFree(pBuf);
}
static int DomDocTypeProp(ph7_context *pCtx,const char *zName)
{
	xmlDtdPtr pDtd = DomThisDtd(pCtx);
	if( DomNameIs(zName,"name") ){
		/* The name the DOCTYPE declares, which is also its nodeName. */
		ph7_result_string(pCtx,(pDtd && pDtd->name) ? (const char *)pDtd->name : "",-1);
		return 1;
	}
	if( DomNameIs(zName,"publicId") ){
		ph7_result_string(pCtx,(pDtd && pDtd->ExternalID) ? (const char *)pDtd->ExternalID : "",-1);
		return 1;
	}
	if( DomNameIs(zName,"systemId") ){
		ph7_result_string(pCtx,(pDtd && pDtd->SystemID) ? (const char *)pDtd->SystemID : "",-1);
		return 1;
	}
	if( DomNameIs(zName,"internalSubset") ){
		DomInternalSubset(pCtx,pDtd);
		return 1;
	}
	if( DomNameIs(zName,"entities") || DomNameIs(zName,"notations") ){
		/* The DTD half has its OWN map class in the new tree -- a second class
		 * over the same declaration walk, so an entity table and an attribute
		 * table are no longer the same type. */
		ph7_class_instance *pMap = DomNewCollection(pCtx->pVm,
			DomCollClassFor(pCtx,DomThisDoc(pCtx),"DOMNamedNodeMap","Dom\\DtdNamedNodeMap"),
			DomThisDoc(pCtx),DomNameIs(zName,"notations") ? DNL_NOTS : DNL_ENTS,
			PH7_ContextThis(pCtx),0,0,0);
		if( pMap ){
			PH7_NativeResultObject(pCtx,pMap);
		}else{
			ph7_result_null(pCtx);
		}
		return 1;
	}
	return DomNodeProp(pCtx,zName);
}
/*
 * DOMEntity: an `<!ENTITY ...>` declaration of the internal subset.
 *
 * Its three identifiers are the DOM's "for an UNPARSED entity" rule, which php
 * follows to the letter: `publicId`, `systemId` and `notationName` answer null
 * for every entity that is not `NDATA`-declared, so the external-but-parsed
 * `<!ENTITY e SYSTEM "e.xml">` reads null from all three while
 * `<!ENTITY g SYSTEM "g.gif" NDATA gif>` reads its own two and the notation's
 * name.  (`baseURI`, which DOMNode answers, is where the resolved system
 * identifier does show for both.)
 *
 * The other three are php 8.4's deprecated block, and like DOMDocument's the
 * notice fires on a READ and on an `isset()` alike -- both go through php's
 * property handler -- and not on a write, where the readonly refusal comes
 * first and never consults this reader.
 */
static xmlEntityPtr DomThisEntity(ph7_context *pCtx)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	/* Only a real entity DECLARATION is xmlEntity-shaped. An ELEMENT
	 * declaration wears this class in php and is an xmlElement underneath,
	 * whose fields past the node header are another struct's. */
	if( pNode == 0 || pNode->type != XML_ENTITY_DECL ){
		return 0;
	}
	return (xmlEntityPtr)pNode;
}
static int DomEntityPropEx(ph7_context *pCtx,const char *zName,int bDepr)
{
	xmlEntityPtr pEnt = DomThisEntity(pCtx);
	int bUnparsed = pEnt && pEnt->etype == XML_EXTERNAL_GENERAL_UNPARSED_ENTITY;
	if( DomNameIs(zName,"publicId") ){
		DomResultXmlStr(pCtx,bUnparsed ? pEnt->ExternalID : 0);
		return 1;
	}
	if( DomNameIs(zName,"systemId") ){
		DomResultXmlStr(pCtx,bUnparsed ? pEnt->SystemID : 0);
		return 1;
	}
	if( DomNameIs(zName,"notationName") ){
		/* libxml keeps an unparsed entity's notation name in `content`. */
		DomResultXmlStr(pCtx,bUnparsed ? pEnt->content : 0);
		return 1;
	}
	if( DomNameIs(zName,"actualEncoding") ){
		if( bDepr ){
			PH7_VmThrowError(pCtx->pVm,0,8192 /* E_DEPRECATED */,
				"Property DOMEntity::$actualEncoding is deprecated");
		}
		ph7_result_null(pCtx);
		return 1;
	}
	if( DomNameIs(zName,"encoding") ){
		if( bDepr ){
			PH7_VmThrowError(pCtx->pVm,0,8192 /* E_DEPRECATED */,
				"Property DOMEntity::$encoding is deprecated");
		}
		ph7_result_null(pCtx);
		return 1;
	}
	if( DomNameIs(zName,"version") ){
		/* php has never filled any of the three in: the handler answers NULL
		 * and does nothing else. */
		if( bDepr ){
			PH7_VmThrowError(pCtx->pVm,0,8192 /* E_DEPRECATED */,
				"Property DOMEntity::$version is deprecated");
		}
		ph7_result_null(pCtx);
		return 1;
	}
	return DomNodeProp(pCtx,zName);
}
static int DomEntityProp(ph7_context *pCtx,const char *zName)
{
	return DomEntityPropEx(pCtx,zName,1);
}
/* ...and the same reader without php's three #[\Deprecated] notices, for the
 * get_debug_info walk (which reads the handler, not the declaration). */
static int DomEntityPropQuiet(ph7_context *pCtx,const char *zName)
{
	return DomEntityPropEx(pCtx,zName,0);
}
/*
 * php declares `schemaTypeInfo` on both DOMElement and DOMAttr and has never
 * filled it in: ext/dom answers NULL from a handler that does nothing else.
 * It is a declared property all the same, so a read is NOT the undefined-property
 * warning -- which is the whole difference this row buys.
 */
static int DomSchemaTypeInfo(ph7_context *pCtx)
{
	ph7_result_null(pCtx);
	return 1;
}
/* DOMElement adds tagName, and the two attribute-backed names php exposes as
 * properties: `className` IS the class attribute and `id` IS the id one, both
 * answering "" when the attribute is absent. */
static int DomElemProp(ph7_context *pCtx,const char *zName)
{
	phl_domnode *pNd;
	int bClass = DomNameIs(zName,"className");
	if( DomNameIs(zName,"tagName") ){
		pNd = DomThisNode(pCtx);
		DomNodeName(pCtx,pNd ? (xmlNodePtr)pNd->pNode : 0);
		return 1;
	}
	if( bClass || DomNameIs(zName,"id") ){
		xmlChar *zVal;
		pNd = DomThisNode(pCtx);
		zVal = pNd ? xmlGetNoNsProp((xmlNodePtr)pNd->pNode,
			(const xmlChar *)(bClass ? "class" : "id")) : 0;
		ph7_result_string(pCtx,zVal ? (const char *)zVal : "",-1);
		if( zVal ){
			xmlFree(zVal);
		}
		return 1;
	}
	if( DomNameIs(zName,"schemaTypeInfo") ){
		return DomSchemaTypeInfo(pCtx);
	}
	/* php 8.4's element alone: the `class` attribute as an ordered set. The
	 * 2004 DOMElement never reaches here -- it declares no such name, so the
	 * read is the ordinary undefined-property warning there, as in php. */
	if( DomNameIs(zName,"classList") ){
		ph7_class_instance *pList = DomTokListOf(pCtx->pVm,PH7_ContextThis(pCtx));
		if( pList == 0 ){
			ph7_result_null(pCtx);
		}else{
			PH7_NativeResultObject(pCtx,pList);
		}
		return 1;
	}
	/*
	 * php 8.4's element alone again: the content walk `textContent` runs, under
	 * a name that says what the walk already did -- every entity reference in
	 * the subtree is read SUBSTITUTED, and its declaration's replacement text
	 * is what lands in the string. The pair differ on the WRITE, not the read:
	 * `textContent` stores its bytes literally, this one parses them.
	 */
	if( DomNameIs(zName,"innerHTML") || DomNameIs(zName,"outerHTML") ){
		return DomHtmlMixinRead(pCtx,DomNameIs(zName,"innerHTML"));
	}
	if( DomNameIs(zName,"substitutedNodeValue") ){
		pNd = DomThisNode(pCtx);
		DomTextContent(pCtx,pNd ? (xmlNodePtr)pNd->pNode : 0);
		return 1;
	}
	if( DomParentNodeProp(pCtx,zName) || DomChildNodeProp(pCtx,zName) ){
		return 1;
	}
	return DomNodeProp(pCtx,zName);
}
/* DOMDocumentFragment: the three DOMParentNode properties over DOMNode's. */
static int DomFragProp(ph7_context *pCtx,const char *zName)
{
	if( DomParentNodeProp(pCtx,zName) ){
		return 1;
	}
	return DomNodeProp(pCtx,zName);
}
/* DOMAttr adds name/value/ownerElement/specified/schemaTypeInfo. */
static int DomAttrProp(ph7_context *pCtx,const char *zName)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	/* The two trees answer `name` differently, and only here: the 2004 tree
	 * hands back libxml's node name, which for an attribute is the LOCAL name,
	 * so `p:b` reads as `b` while `nodeName` still reads as `p:b`. The modern
	 * tree answers the qualified name, so the two agree there. */
	if( DomNameIs(zName,"name") ){
		if( DomThisModern(pCtx) ){
			DomNodeName(pCtx,pNode);
		}else{
			ph7_result_string(pCtx,(pNode && pNode->name) ? (const char *)pNode->name : "",-1);
		}
		return 1;
	}
	if( DomNameIs(zName,"value") ){
		DomNodeValue(pCtx,pNode);
		return 1;
	}
	if( DomNameIs(zName,"ownerElement") ){
		DomResultNodeOf(pCtx,pNd,pNode ? pNode->parent : 0);
		return 1;
	}
	/* php's `specified` is a DOM level-1 remnant: ext/dom answers TRUE for every
	 * attribute a program can reach, including one it just created. */
	if( DomNameIs(zName,"specified") ){
		ph7_result_bool(pCtx,1);
		return 1;
	}
	if( DomNameIs(zName,"schemaTypeInfo") ){
		return DomSchemaTypeInfo(pCtx);
	}
	return DomNodeProp(pCtx,zName);
}
/* DOMCharacterData adds data/length; DOMText adds wholeText on top of those. */
static int DomCharDataProp(ph7_context *pCtx,const char *zName)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	if( DomNameIs(zName,"data") ){
		DomDataValue(pCtx,pNode);
		return 1;
	}
	if( DomNameIs(zName,"length") ){
		/* php counts UTF-8 CHARACTERS here (xmlUTF8Strlen over the node's own
		 * content), which is the same unit every offset on this class uses. */
		ph7_result_int(pCtx,DomCharLength(pNode));
		return 1;
	}
	return 0;
}
static int DomCharProp(ph7_context *pCtx,const char *zName)
{
	if( DomCharDataProp(pCtx,zName) || DomChildNodeProp(pCtx,zName) ){
		return 1;
	}
	return DomNodeProp(pCtx,zName);
}
/*
 * DOMText::wholeText is the whole RUN, not the node: php walks back to the
 * first adjacent text-or-CDATA sibling and forward to the last, concatenating
 * all of them, which is what makes it the answer to "what does this element
 * actually say" after an edit has left the text in pieces. Answering the node's
 * own data (what PHL did) is the same string only when the run is one node
 * long, and silently short otherwise.
 */
static int DomIsTextRun(xmlNodePtr pNode)
{
	return pNode != 0
		&& (pNode->type == XML_TEXT_NODE || pNode->type == XML_CDATA_SECTION_NODE);
}
static int DomTextProp(ph7_context *pCtx,const char *zName)
{
	phl_domnode *pNd;
	xmlNodePtr pNode,pCur;
	SyBlob sOut;
	if( DomNameIs(zName,"wholeText") ){
		pNd = DomThisNode(pCtx);
		pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
		if( !DomIsTextRun(pNode) ){
			DomNodeValue(pCtx,pNode);
			return 1;
		}
		while( DomIsTextRun(pNode->prev) ){
			pNode = pNode->prev;
		}
		SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
		for( pCur = pNode ; DomIsTextRun(pCur) ; pCur = pCur->next ){
			xmlChar *zPart = xmlNodeGetContent(pCur);
			if( zPart ){
				SyBlobAppend(&sOut,(const void *)zPart,(sxu32)SyStrlen((const char *)zPart));
				xmlFree(zPart);
			}
		}
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
		SyBlobRelease(&sOut);
		return 1;
	}
	return DomCharProp(pCtx,zName);
}
/*
 * php's typed-property store for the DOM's own string-shaped properties: a
 * scalar coerces, null is accepted only where the declared type is nullable
 * (and means the empty string), and an array or an object is a TypeError
 * naming the class that DECLARES the property rather than the one the write
 * went through. The value is coerced through a COPY -- ph7_value_to_string()
 * converts the object it is handed, and that object is the caller's own
 * `$v` in `$node->nodeValue = $v`.
 */
static int DomWriteText(ph7_context *pCtx,const char *zOwner,const char *zProp,
	const char *zType,ph7_value *pVal,SyBlob *pOut,int *pRc)
{
	int bNullable = zType[0] == '?';
	ph7_value sTmp;
	if( pVal && (pVal->iFlags & MEMOBJ_OBJ)
	 && PH7_ClassExtractMethod(((ph7_class_instance *)pVal->x.pOther)->pClass,
		"__toString",sizeof("__toString")-1) ){
		/* php's weak mode takes a Stringable for a string property, through
		 * its __toString() -- and one that throws leaves the property as it
		 * was, its exception being the write's answer. */
		const char *zStr = 0;
		int nStr = 0;
		sxi32 rc;
		PH7_MemObjInit(pCtx->pVm,&sTmp);
		PH7_MemObjLoad(pVal,&sTmp);
		rc = PH7_ValueToStringUV(pCtx,&sTmp,&zStr,&nStr);
		if( rc != PH7_OK ){
			PH7_MemObjRelease(&sTmp);
			*pRc = rc;
			return 0;
		}
		SyBlobInit(pOut,&pCtx->pVm->sAllocator);
		SyBlobAppend(pOut,zStr,(sxu32)nStr);
		SyBlobNullAppend(pOut);
		PH7_MemObjRelease(&sTmp);
		return 1;
	}
	if( pVal == 0
	 || (pVal->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ)) != 0
	 || ((pVal->iFlags & MEMOBJ_NULL) != 0 && !bNullable) ){
		char zBuf[128];
		const char *zGiven = "null";
		if( pVal && (pVal->iFlags & MEMOBJ_OBJ) ){
			ph7_class_instance *pObj = (ph7_class_instance *)pVal->x.pOther;
			SyBufferFormat(zBuf,sizeof(zBuf),"%z",&pObj->pClass->sDisp);
			zGiven = zBuf;
		}else if( pVal ){
			zGiven = ph7_type_name(pVal);
		}
		*pRc = DomPropThrow(pCtx,"TypeError",0,
			"Cannot assign %s to property %s::$%s of type %s",zGiven,zOwner,zProp,zType);
		return 0;
	}
	SyBlobInit(pOut,&pCtx->pVm->sAllocator);
	if( (pVal->iFlags & MEMOBJ_NULL) == 0 ){
		PH7_MemObjInit(pCtx->pVm,&sTmp);
		PH7_MemObjLoad(pVal,&sTmp);
		PH7_MemObjToString(&sTmp);
		SyBlobAppend(pOut,SyBlobData(&sTmp.sBlob),SyBlobLength(&sTmp.sBlob));
		PH7_MemObjRelease(&sTmp);
	}
	SyBlobNullAppend(pOut);
	return 1;
}
/*
 * The same screen for a `bool` property. php's weak mode takes an int, a float
 * or a string and answers its truthiness (`"0"` and `""` are false), and refuses
 * null, an array and an object -- the one difference from the `?string` block
 * above being that a bool property is NOT nullable, so `= null` is the TypeError
 * rather than the empty write. Answers 1 when the caller may go on and use
 * ph7_value_to_bool(), 0 when the refusal has been raised into *pRc.
 */
static int DomWriteBool(ph7_context *pCtx,const char *zOwner,const char *zProp,
	ph7_value *pVal,int *pRc)
{
	if( pVal == 0 || (pVal->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_NULL)) != 0 ){
		char zBuf[128];
		const char *zGiven = "null";
		if( pVal && (pVal->iFlags & MEMOBJ_OBJ) ){
			ph7_class_instance *pObj = (ph7_class_instance *)pVal->x.pOther;
			SyBufferFormat(zBuf,sizeof(zBuf),"%z",&pObj->pClass->sDisp);
			zGiven = zBuf;
		}else if( pVal && (pVal->iFlags & MEMOBJ_NULL) == 0 ){
			zGiven = ph7_type_name(pVal);
		}
		*pRc = DomPropThrow(pCtx,"TypeError",0,
			"Cannot assign %s to property %s::$%s of type bool",zGiven,zOwner,zProp);
		return 0;
	}
	return 1;
}
/* Has this node ever been handed to PHP? The identity cache is the record. */
static int DomIsWrapped(ph7_vm *pVm,ph7_class_instance *pDoc,xmlNodePtr pNode)
{
	ph7_hashmap *pCache = DomCache(&(*pVm),pDoc);
	ph7_hashmap_node *pEntry = 0;
	ph7_value sKey;
	int bHit;
	if( pCache == 0 ){
		return 0;
	}
	PH7_MemObjInitFromInt(&(*pVm),&sKey,(sxi64)(sxuptr)pNode);
	bHit = PH7_HashmapLookup(pCache,&sKey,&pEntry) == SXRET_OK && pEntry != 0;
	PH7_MemObjRelease(&sKey);
	return bHit;
}
/*
 * php FREES the subtree a content write replaces -- except the nodes a PHP
 * variable still holds a wrapper for, which it unlinks and keeps as roots of
 * their own detached fragments. That is observable: after
 * `$el->textContent = 'flat'`, a variable holding a grandchild still reads its
 * text and answers NULL for `parentNode`. Parking the subtree whole (which is
 * what this engine must do -- a wrapper's handle is a raw pointer, so nothing
 * here is ever freed before the document is) left every such parent attached,
 * so the same variable answered its old parent's name. Detach exactly the nodes
 * php would have kept: the OUTERMOST wrapped ones, php's own rule, since it
 * stops recursing at a node it is keeping.
 */
static void DomPartWrapped(ph7_vm *pVm,ph7_class_instance *pDoc,phl_xmldoc *pShell,xmlNodePtr pNode)
{
	xmlNodePtr pChild = pNode ? pNode->children : 0;
	while( pChild ){
		xmlNodePtr pNext = pChild->next;
		if( DomIsWrapped(&(*pVm),pDoc,pChild) ){
			xmlUnlinkNode(pChild);
			DomOrphanAdd(pShell,pChild);
		}else{
			DomPartWrapped(&(*pVm),pDoc,pShell,pChild);
		}
		pChild = pNext;
	}
}
/*
 * Everything a content write has to do before libxml sees it: the node's
 * children go to the document's ORPHAN set rather than being freed, because a
 * PHP variable may still hold a wrapper for one of them and the wrapper's
 * handle is a raw pointer. (php keeps such a node alive through its own
 * wrapper refcount; this engine parks it, exactly as removeChild does.)
 */
static void DomDropChildren(ph7_context *pCtx,phl_xmldoc *pShell,xmlNodePtr pNode)
{
	ph7_class_instance *pDoc = DomThisDoc(pCtx);
	xmlNodePtr pChild = pNode ? pNode->children : 0;
	while( pChild ){
		xmlNodePtr pNext = pChild->next;
		if( !DomIsWrapped(pCtx->pVm,pDoc,pChild) ){
			DomPartWrapped(pCtx->pVm,pDoc,pShell,pChild);
		}
		xmlUnlinkNode(pChild);
		DomOrphanAdd(pShell,pChild);
		pChild = pNext;
	}
}
/*
 * php's two content writes, which are NOT the same write.
 *
 * `nodeValue` is libxml's xmlNodeSetContent, and on an element or an attribute
 * that PARSES entity references: `$el->nodeValue = 'a&b'` is libxml's
 * "unterminated entity reference" and leaves the node EMPTY, while
 * `'a&amp;b'` stores the one character. `textContent` sets one raw text child
 * instead, so the same two strings store what they say. Every other node kind
 * takes its content literally either way.
 */
static void DomSetContent(ph7_context *pCtx,phl_xmldoc *pShell,xmlNodePtr pNode,
	const char *zText,int bParseEntities)
{
	int bTree = pNode->type == XML_ELEMENT_NODE || pNode->type == XML_ATTRIBUTE_NODE;
	xmlNodePtr pText;
	/* A write to the stand-in attribute php 8.4's map answers a namespace
	 * DECLARATION through goes to the DECLARATION: the stand-in is a view of
	 * the xmlNs and nothing else reads its text child. */
	xmlNsPtr pNs = DomNsAttrStandIn(pShell,pNode);
	if( pNs ){
		if( pNs->href ){
			xmlFree((xmlChar *)pNs->href);
		}
		pNs->href = xmlStrdup((const xmlChar *)zText);
	}
	DomDropChildren(pCtx,pShell,pNode);
	if( !bTree || (bParseEntities && zText[0]) ){
		/* The parsing write is the one that can FAIL -- an unterminated entity
		 * reference leaves the node empty and libxml says so. Route that through
		 * the per-VM queue like every other libxml diagnostic here, or it prints
		 * itself on stderr past error_reporting(), past `@`, and past
		 * libxml_get_errors(). */
		SyBlob sFn;
		sxu32 nMark = PH7_LibxmlCaptureBegin(pCtx->pVm);
		xmlNodeSetContent(pNode,(const xmlChar *)zText);
		/* php attributes the warning to the CALLER's scope -- a property write
		 * is not a call, so there is no accessor name to print. */
		SyBlobInit(&sFn,&pCtx->pVm->sAllocator);
		PH7_VmActiveFuncName(pCtx->pVm,&sFn);
		PH7_LibxmlCaptureEnd(pCtx->pVm,nMark,(const char *)SyBlobData(&sFn));
		SyBlobRelease(&sFn);
		return;
	}
	/* One raw text child -- and php leaves one even for the EMPTY string, which
	 * is why `$el->nodeValue = ''` serializes as <r></r> rather than <r/>.
	 * (The entity-parsing write is the exception: a string libxml refuses, like
	 * `'a&b'`, leaves the element with no children at all.) */
	pText = xmlNewDocText(pNode->doc,(const xmlChar *)zText);
	if( pText ){
		DomLinkLast(pNode,pText);
	}
}
/*
 * The same refusal, raised from a property WRITE.
 *
 * A write is not a call, so php has no accessor name to print in front of the
 * warning and attributes it to the CALLER's scope instead (`f(): Namespace
 * Error`, `Unknown: ...` at file scope) -- the shape DomSetContent already uses
 * for the libxml diagnostic a content write can produce. Nothing is answered
 * either way: a property write has no return value.
 */
static int DomThrowWrite(ph7_context *pCtx,int iCode)
{
	ph7_class_instance *pDoc = DomThisDoc(pCtx);
	SyBlob sFn;
	SyString sName;
	int rc;
	if( pDoc == 0 || DomDocFlag(pDoc,DOM_F_STRICT_ERR) ){
		return DomThrowAlways(pCtx,iCode);
	}
	SyBlobInit(&sFn,&pCtx->pVm->sAllocator);
	PH7_VmActiveFuncName(pCtx->pVm,&sFn);
	SyStringInitFromBuf(&sName,SyBlobData(&sFn),SyBlobLength(&sFn));
	rc = PH7_VmThrowError(pCtx->pVm,&sName,PH7_CTX_WARNING,DomErrText(iCode));
	SyBlobRelease(&sFn);
	return rc;
}
/*
 * The node kinds a value write REACHES.
 *
 * php's two writers do not accept the same list, and everything off it is a
 * silent NO-OP -- the write is accepted and the node is left exactly as it was.
 * PHL had one exclusion, the document, and wrote to everything else, which cost
 * three answers and one crash:
 *
 *   - an ENTITY REFERENCE's children are the entity DECLARATION's, shared by
 *     every reference to it and owned by the DTD; dropping them freed nodes the
 *     document frees again at teardown -- `$ref->nodeValue = 'x'` aborted the
 *     process on a double free;
 *   - a DOCTYPE's children are the declarations of the internal SUBSET, so
 *     `$doc->doctype->nodeValue = 'x'` silently emptied `<!DOCTYPE r [ ... ]>`
 *     of every entity, element and attribute declaration in it;
 *   - a FRAGMENT is emptied by `textContent` and left alone by `nodeValue`,
 *     which is the one kind where the two writers really do disagree.
 */
static int DomValueWritable(xmlNodePtr pNode,int bValue)
{
	if( pNode == 0 ){
		return 0;
	}
	switch( pNode->type ){
	case XML_ELEMENT_NODE:
	case XML_ATTRIBUTE_NODE:
	case XML_TEXT_NODE:
	case XML_COMMENT_NODE:
	case XML_CDATA_SECTION_NODE:
	case XML_PI_NODE:
		return 1;
	case XML_DOCUMENT_FRAG_NODE:
		return !bValue;
	default:
		return 0;
	}
}
/* DOMNode's three writable properties. */
/*
 * php 8.4's tree registers fewer WRITERS than the 2004 one: `nodeValue` writes
 * on character data and attributes only, `textContent` on those and on
 * elements and fragments, and `prefix` nowhere. A name with no writer is the
 * readonly Error, raised before the declared type is consulted -- declining it
 * here hands it to that refusal. (The 2004 tree takes all three and ignores
 * what it cannot store, which is why `$element->nodeValue = null` emptied a
 * modern element of its children.)
 */
static int DomModernNoWriter(xmlNodePtr pNode,const char *zName)
{
	int bChars;
	if( DomNameIs(zName,"prefix") ){
		return 1;
	}
	if( pNode == 0 ){
		return 0;
	}
	bChars = pNode->type == XML_TEXT_NODE || pNode->type == XML_COMMENT_NODE
		|| pNode->type == XML_CDATA_SECTION_NODE || pNode->type == XML_PI_NODE
		|| pNode->type == XML_ATTRIBUTE_NODE;
	if( DomNameIs(zName,"nodeValue") ){
		return !bChars;
	}
	if( DomNameIs(zName,"textContent") ){
		return !(bChars || pNode->type == XML_ELEMENT_NODE
			|| pNode->type == XML_DOCUMENT_FRAG_NODE);
	}
	return 0;
}
static int DomSetNodeProp(ph7_context *pCtx,const char *zName,ph7_value *pVal,int *pRc)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	int bValue = DomNameIs(zName,"nodeValue");
	SyBlob sVal;
	if( DomThisModern(pCtx) && DomModernNoWriter(pNode,zName) ){
		return DOM_SET_UNKNOWN;
	}
	if( bValue || DomNameIs(zName,"textContent") ){
		/* php's one REFUSAL among the no-ops, and it answers before the type
		 * check does: `$ref->textContent = []` is the readonly Error where
		 * `$ref->nodeValue = []` is the TypeError. Left unwritten here, the
		 * accessor macro falls through to it. */
		if( !bValue && pNode && pNode->type == XML_ENTITY_REF_NODE ){
			return DOM_SET_UNKNOWN;
		}
		if( DomWriteText(pCtx,"DOMNode",bValue ? "nodeValue" : "textContent",
			bValue ? "?string" : "string",pVal,&sVal,pRc) == 0 ){
			return DOM_SET_DONE;
		}
		if( DomValueWritable(pNode,bValue) ){
			DomSetContent(pCtx,pNd->pShell,pNode,(const char *)SyBlobData(&sVal),bValue);
		}
		SyBlobRelease(&sVal);
		return DOM_SET_DONE;
	}
	if( DomNameIs(zName,"prefix") ){
		xmlNsPtr pNs;
		xmlNodePtr pDecl;
		if( DomWriteText(pCtx,"DOMNode","prefix","string",pVal,&sVal,pRc) == 0 ){
			return DOM_SET_DONE;
		}
		/* Only a node that HAS a namespace can be re-prefixed; php ignores the
		 * write for anything else, including an element in no namespace. */
		if( DomHasNsSlot(pNode) && pNode->ns && pNode->ns->href ){
			const char *zPrefix = (const char *)SyBlobData(&sVal);
			/* An attribute's declaration goes on its ELEMENT. */
			pDecl = pNode->type == XML_ATTRIBUTE_NODE ? pNode->parent : pNode;
			if( DomNameIs(zPrefix,"xml")
			 && !DomNameIs((const char *)pNode->ns->href,
				"http://www.w3.org/XML/1998/namespace") ){
				/* php's reserved-prefix refusal: `xml` may only name ITS namespace. */
				SyBlobRelease(&sVal);
				*pRc = DomThrowWrite(pCtx,DOM_ERR_NAMESPACE);
				return DOM_SET_DONE;
			}
			/* php looks only at the declarations THIS node carries -- an
			 * ancestor's is not reused, which is why re-prefixing a child grows
			 * a second `xmlns:q` beside the one its parent already has. */
			for( pNs = pDecl ? pDecl->nsDef : 0 ; pNs ; pNs = pNs->next ){
				const char *zHave = pNs->prefix ? (const char *)pNs->prefix : "";
				if( DomNameIs(zHave,zPrefix) && pNs->href
				 && xmlStrEqual(pNs->href,pNode->ns->href) ){
					break;
				}
			}
			if( pNs == 0 ){
				/* None binds this prefix to the node's own URI: php declares one,
				 * which is how `$el->prefix = ''` grows an `xmlns="..."` on the
				 * element itself -- and how a prefix already bound HERE to another
				 * URI becomes libxml's refusal and php's Namespace Error. */
				pNs = pDecl ? xmlNewNs(pDecl,pNode->ns->href,
					zPrefix[0] ? (const xmlChar *)zPrefix : 0) : 0;
			}
			if( pNs == 0 ){
				SyBlobRelease(&sVal);
				*pRc = DomThrowWrite(pCtx,DOM_ERR_NAMESPACE);
				return DOM_SET_DONE;
			}
			xmlSetNs(pNode,pNs);
		}
		SyBlobRelease(&sVal);
		return DOM_SET_DONE;
	}
	return DOM_SET_UNKNOWN;
}
/* The two writers' shared body: `innerHTML` replaces the receiver's children,
 * `outerHTML` replaces the receiver itself. */
static int DomHtmlMixinWrite(ph7_context *pCtx,int bInner,ph7_value *pVal,int *pRc)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode,pCtxNode,pList;
	SyBlob sVal;
	int bOk;
	if( DomWriteText(pCtx,"Dom\\Element",bInner ? "innerHTML" : "outerHTML","string",
			pVal,&sVal,pRc) == 0 ){
		return DOM_SET_DONE;
	}
	if( pNd == 0 ){
		SyBlobRelease(&sVal);
		return DOM_SET_DONE;
	}
	pNode = (xmlNodePtr)pNd->pNode;
	pCtxNode = bInner ? pNode : pNode->parent;
	/* php's outer writer returns on a parentless receiver BEFORE it parses --
	 * so a malformed chunk written to one is silent -- and refuses a receiver
	 * whose parent is the DOCUMENT, which has no markup context to parse in. */
	if( !bInner ){
		if( pCtxNode == 0 ){
			SyBlobRelease(&sVal);
			return DOM_SET_DONE;
		}
		if( pCtxNode->type == XML_DOCUMENT_NODE
		 || pCtxNode->type == XML_HTML_DOCUMENT_NODE ){
			SyBlobRelease(&sVal);
			*pRc = DomThrowVoid(pCtx,DOM_ERR_INVALID_MOD);
			return DOM_SET_DONE;
		}
	}
	if( pNode->doc && pNode->doc->type == XML_HTML_DOCUMENT_NODE ){
		pList = DomParseHtmlFragment(pCtx,pNd->pShell,pCtxNode,(const char *)SyBlobData(&sVal),
			(int)SyBlobLength(&sVal),FALSE);
		bOk = 1;
	}else{
		pList = DomParseFragment(pCtx,pCtxNode,(const char *)SyBlobData(&sVal),
			(int)SyBlobLength(&sVal),&bOk);
	}
	SyBlobRelease(&sVal);
	if( !bOk ){
		return DOM_SET_DONE;      /* the Syntax refusal is raised; nothing moved */
	}
	if( pList == 0 ){
		/* The chunk held no nodes -- and an empty `innerHTML` still drops the
		 * children it replaced, where an empty `outerHTML` removes the node. */
		if( bInner ){
			xmlNodePtr pInto = DomTemplateEnsure(pNd->pShell,pNode);
			DomDropChildren(pCtx,pNd->pShell,pInto ? pInto : pNode);
		}else{
			DomDetach(pNd->pShell,pNode);
			DomOrphanAdd(pNd->pShell,pNode);
		}
		return DOM_SET_DONE;
	}
	if( bInner ){
		/* Into a template's CONTENT, minted here if it has none: the children
		 * it was built with are not what this replaces, and stay counted by
		 * every accessor afterwards. */
		xmlNodePtr pInto = DomTemplateEnsure(pNd->pShell,pNode);
		if( pInto == 0 ){
			pInto = pNode;
		}
		DomDropChildren(pCtx,pNd->pShell,pInto);
		DomFragmentInsert(pNd->pShell,pInto,0,pList);
	}else{
		DomFragmentInsert(pNd->pShell,pCtxNode,pNode,pList);
		DomDetach(pNd->pShell,pNode);
		DomOrphanAdd(pNd->pShell,pNode);
	}
	return DOM_SET_DONE;
}
/* DOMElement adds className and id, both of them ATTRIBUTES under the name. */
static int DomSetElemProp(ph7_context *pCtx,const char *zName,ph7_value *pVal,int *pRc)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	int bClass = DomNameIs(zName,"className");
	SyBlob sVal;
	if( bClass || DomNameIs(zName,"id") ){
		if( DomWriteText(pCtx,"DOMElement",bClass ? "className" : "id","string",
			pVal,&sVal,pRc) == 0 ){
			return DOM_SET_DONE;
		}
		if( pNd ){
			xmlAttrPtr pSet;
			DomSetPropGoing((xmlNodePtr)pNd->pNode,0,(const xmlChar *)(bClass ? "class" : "id"));
			pSet = xmlSetProp((xmlNodePtr)pNd->pNode,(const xmlChar *)(bClass ? "class" : "id"),
				(const xmlChar *)SyBlobData(&sVal));
			if( pSet && !bClass ){
				/* php's `id` writer makes the attribute an ID, in any document --
				 * the flag alone, which getElementById's walk reads. */
				pSet->atype = XML_ATTRIBUTE_ID;
			}
		}
		SyBlobRelease(&sVal);
		return DOM_SET_DONE;
	}
	/*
	 * ...and the write side of the element's substituted value: the children go
	 * and the bytes are PARSED, so `&amp;e;` under a declared entity leaves an
	 * entity reference in the tree and `&amp;#x31;` leaves the character it
	 * names. That is the one thing `textContent` does not do -- it stores the
	 * same bytes as one raw text child -- and it is why a string libxml refuses
	 * (`a&amp;b`) leaves the element EMPTY here and warns, where the literal
	 * write cannot fail. An undeclared entity is not a refusal: libxml drops the
	 * reference and keeps the text around it, which is php's answer too.
	 */
	if( DomNameIs(zName,"innerHTML") || DomNameIs(zName,"outerHTML") ){
		return DomHtmlMixinWrite(pCtx,DomNameIs(zName,"innerHTML"),pVal,pRc);
	}
	if( DomNameIs(zName,"substitutedNodeValue") ){
		if( DomWriteText(pCtx,"Dom\\Element","substitutedNodeValue","string",
			pVal,&sVal,pRc) == 0 ){
			return DOM_SET_DONE;
		}
		if( pNd ){
			DomSetContent(pCtx,pNd->pShell,(xmlNodePtr)pNd->pNode,
				(const char *)SyBlobData(&sVal),TRUE);
		}
		SyBlobRelease(&sVal);
		return DOM_SET_DONE;
	}
	return DomSetNodeProp(pCtx,zName,pVal,pRc);
}
/* DOMAttr::value and DOMCharacterData::data are the node's own content. The
 * attribute's parses entity references, as its `nodeValue` does -- only
 * `textContent` takes an attribute's bytes literally; character data has no
 * parsing write at all, whichever name it is written under. */
static int DomSetContentProp(ph7_context *pCtx,const char *zOwner,const char *zProp,
	const char *zName,ph7_value *pVal,int bParseEntities,int *pRc)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	SyBlob sVal;
	if( !DomNameIs(zName,zProp) ){
		return DOM_SET_UNKNOWN;
	}
	if( DomWriteText(pCtx,zOwner,zProp,"string",pVal,&sVal,pRc) == 0 ){
		return DOM_SET_DONE;
	}
	if( pNd ){
		DomSetContent(pCtx,pNd->pShell,(xmlNodePtr)pNd->pNode,
			(const char *)SyBlobData(&sVal),bParseEntities);
	}
	SyBlobRelease(&sVal);
	return DOM_SET_DONE;
}
static int DomSetAttrProp(ph7_context *pCtx,const char *zName,ph7_value *pVal,int *pRc)
{
	int rc = DomSetContentProp(pCtx,"DOMAttr","value",zName,pVal,TRUE,pRc);
	return rc != DOM_SET_UNKNOWN ? rc : DomSetNodeProp(pCtx,zName,pVal,pRc);
}
static int DomSetCharProp(ph7_context *pCtx,const char *zName,ph7_value *pVal,int *pRc)
{
	int rc = DomSetContentProp(pCtx,"DOMCharacterData","data",zName,pVal,FALSE,pRc);
	return rc != DOM_SET_UNKNOWN ? rc : DomSetNodeProp(pCtx,zName,pVal,pRc);
}
static int DomSetPiProp(ph7_context *pCtx,const char *zName,ph7_value *pVal,int *pRc)
{
	int rc = DomSetContentProp(pCtx,"DOMProcessingInstruction","data",zName,pVal,FALSE,pRc);
	return rc != DOM_SET_UNKNOWN ? rc : DomSetNodeProp(pCtx,zName,pVal,pRc);
}
/*
 * The DOCUMENT's writable state: the three declaration slots php lets a program
 * change, plus `documentURI`.
 *
 * php declares them `?string`/`bool`, so a null goes through the string three as
 * the EMPTY string (`$d->version = null` writes `<?xml version=""?>`) and is a
 * TypeError on the bool pair; an array or an object is a TypeError on all of
 * them.  The read-only four are refused HERE rather than through the reader,
 * because two of them are deprecated and php's readonly Error comes without the
 * deprecation notice a read would have raised.
 */
/*
 * The declared-type screen for `body`, the one document property php types by
 * CLASS. `?Dom\HTMLElement` takes null and an instance of that class and
 * nothing else, and the TypeError names the DECLARING class -- `Dom\Document`,
 * never the HTML document the write was made on. It is what lets the writer
 * below skip a namespace test of its own: a `<body>` minted in the SVG
 * namespace wraps as a plain `Dom\Element` and is refused here.
 */
static int DomWriteBodyType(ph7_context *pCtx,ph7_value *pVal,int *pRc)
{
	char zBuf[128];
	const char *zGiven;
	if( pVal == 0 || (pVal->iFlags & MEMOBJ_NULL) != 0 ){
		return 1;   /* null passes the TYPE; the writer refuses it as a shape */
	}
	if( (pVal->iFlags & MEMOBJ_OBJ) != 0 ){
		ph7_class_instance *pObj = (ph7_class_instance *)pVal->x.pOther;
		ph7_class *pWant = PH7_VmExtractClass(pCtx->pVm,"Dom\\HTMLElement",
			sizeof("Dom\\HTMLElement")-1,FALSE,0);
		if( pWant && PH7_VmInstanceOf(pObj->pClass,pWant) ){
			return 1;
		}
		SyBufferFormat(zBuf,sizeof(zBuf),"%z",&pObj->pClass->sDisp);
		zGiven = zBuf;
	}else{
		zGiven = ph7_type_name(pVal);
	}
	*pRc = DomPropThrow(pCtx,"TypeError",0,
		"Cannot assign %s to property Dom\\Document::$body of type ?Dom\\HTMLElement",
		zGiven);
	return 0;
}
/* The namespace a `title` minted by the writer below is born into: the root's
 * own when that is unprefixed, and otherwise a binding of the root's URI with
 * NO prefix -- php makes the element by namespace and local name, so
 * `prefix` reads null.  The declaration is minted, not spelt: php's title has
 * no xmlns attribute, and its serializer writes it under the prefix the map
 * holds for the URI (`<svg:title>` under `<svg:svg>`). */
static xmlNsPtr DomTitleNs(xmlDocPtr pDoc,xmlNodePtr pRoot,xmlNodePtr pTitle)
{
	xmlNsPtr pNs;
	if( pRoot->ns == 0 || pRoot->ns->prefix == 0 ){
		return pRoot->ns;
	}
	(void)pDoc;
	pNs = xmlNewNs(pTitle,pRoot->ns->href,0);
	DomNsMarkMinted(pNs);
	return pNs;
}
/*
 * The HTML document's two WRITABLE doors. `head` states no writer at all and
 * lands on the readonly Error, which is php's answer for it.
 *
 * Both are declared on php's abstract base, so an XML document takes the same
 * two writes -- and answers the same refusals, because each is worded off the
 * document element rather than off the class.
 */
static const char * DomEncCanonName(const char *zEnc,int nEnc);
static int DomSetModernDocProp(ph7_context *pCtx,const char *zName,ph7_value *pVal,
	xmlDocPtr pDoc,int *pRc)
{
	xmlNodePtr pRoot = pDoc ? xmlDocGetRootElement(pDoc) : 0;
	phl_domnode *pNd = DomThisNode(pCtx);
	if( DomNameIs(zName,"body") ){
		phl_domnode *pNewNd;
		xmlNodePtr pNew,pOld;
		if( DomWriteBodyType(pCtx,pVal,pRc) == 0 ){
			return DOM_SET_DONE;
		}
		pNewNd = DomObjArg(pVal);
		pNew = pNewNd ? (xmlNodePtr)pNewNd->pNode : 0;
		if( pNew == 0 || pNew->type != XML_ELEMENT_NODE
		 || !(xmlStrEqual(pNew->name,(const xmlChar *)"body")
		   || xmlStrEqual(pNew->name,(const xmlChar *)"frameset")) ){
			/* Including null, which the declared type let through: php's
			 * writer reaches the same refusal for it. */
			*pRc = DomPropThrow(pCtx,"DOMException",DOM_ERR_HIERARCHY,
				"The new body must either be a body or a frameset tag");
			return DOM_SET_DONE;
		}
		pOld = DomHtmlDocRootChild(pDoc,TRUE);
		if( pOld == pNew ){
			return DOM_SET_DONE;   /* already the body: nothing moves */
		}
		if( pOld == 0 && pRoot == 0 ){
			*pRc = DomPropThrow(pCtx,"DOMException",DOM_ERR_HIERARCHY,
				"A body can only be set if there is a document element");
			return DOM_SET_DONE;
		}
		DomAdoptIntoRecv(pCtx,pVal,pNewNd);
		DomDetach(pNewNd->pShell,pNew);
		if( pOld ){
			/* The displaced body is parked detached and alive rather than
			 * freed: php frees it only when no wrapper holds it, and a node no
			 * wrapper holds is one no program can tell the difference about. */
			xmlReplaceNode(pOld,pNew);
			DomOrphanAdd(pNewNd->pShell,pOld);
		}else{
			xmlAddChild(pRoot,pNew);
		}
		return DOM_SET_DONE;
	}
	if( DomNameIs(zName,"URL") || DomNameIs(zName,"documentURI") ){
		/* One writer under both names, typed `string` (the 2004 one is
		 * `?string`). */
		SyBlob sVal;
		if( DomWriteText(pCtx,"Dom\\Document",zName,"string",pVal,&sVal,pRc) == 0 ){
			return DOM_SET_DONE;
		}
		if( pDoc ){
			if( pDoc->URL ){
				xmlFree((xmlChar *)pDoc->URL);
			}
			pDoc->URL = xmlStrdup((const xmlChar *)SyBlobData(&sVal));
		}
		SyBlobRelease(&sVal);
		return DOM_SET_DONE;
	}
	if( DomNameIs(zName,"characterSet") || DomNameIs(zName,"charset")
	 || DomNameIs(zName,"inputEncoding") ){
		/* php asks lexbor's encoding table, the WHATWG labels: the document
		 * keeps the canonical NAME (`latin1` is windows-1252), and a label
		 * outside the table is refused before anything is written. */
		SyBlob sVal;
		const char *zCanon;
		if( DomWriteText(pCtx,"Dom\\Document",zName,"string",pVal,&sVal,pRc) == 0 ){
			return DOM_SET_DONE;
		}
		zCanon = DomEncCanonName((const char *)SyBlobData(&sVal),(int)SyBlobLength(&sVal));
		SyBlobRelease(&sVal);
		if( zCanon == 0 ){
			*pRc = DomPropThrow(pCtx,"ValueError",0,"Invalid document encoding");
			return DOM_SET_DONE;
		}
		if( pDoc ){
			if( pDoc->encoding ){
				xmlFree((xmlChar *)pDoc->encoding);
			}
			pDoc->encoding = xmlStrdup((const xmlChar *)zCanon);
		}
		return DOM_SET_DONE;
	}
	if( DomNameIs(zName,"title") ){
		xmlNodePtr pTitle = 0;
		SyBlob sVal;
		if( DomWriteText(pCtx,"Dom\\Document","title","string",pVal,&sVal,pRc) == 0 ){
			return DOM_SET_DONE;
		}
		if( pRoot == 0 || pNd == 0 ){
			/* No document element, nothing to hang a title on, and php says
			 * nothing about it. */
			SyBlobRelease(&sVal);
			return DOM_SET_DONE;
		}
		if( DomRootIsSvg(pRoot) ){
			pTitle = DomSvgTitleChild(pRoot);
			if( pTitle == 0 ){
				pTitle = xmlNewDocNode(pDoc,0,(const xmlChar *)"title",0);
				if( pTitle ){
					/* FIRST child of the root, where the HTML one goes last
					 * inside `head`. */
					xmlSetNs(pTitle,DomTitleNs(pDoc,pRoot,pTitle));
					if( pRoot->children ){
						xmlAddPrevSibling(pRoot->children,pTitle);
					}else{
						xmlAddChild(pRoot,pTitle);
					}
				}
			}
		}else if( DomNodeIsHtmlNs(pRoot) ){
			xmlNodePtr pHead = DomHtmlDocRootChild(pDoc,FALSE);
			pTitle = DomHtmlTitleElem(pDoc);
			if( pTitle == 0 && pHead ){
				pTitle = xmlNewDocNode(pDoc,0,(const xmlChar *)"title",0);
				if( pTitle ){
					xmlSetNs(pTitle,DomTitleNs(pDoc,pRoot,pTitle));
					xmlAddChild(pHead,pTitle);
				}
			}
			/* An HTML root with neither a title nor a head takes the write and
			 * drops it: there is no place the title would belong. */
		}
		if( pTitle ){
			DomSetContent(pCtx,pNd->pShell,pTitle,(const char *)SyBlobData(&sVal),FALSE);
		}
		SyBlobRelease(&sVal);
		return DOM_SET_DONE;
	}
	return DOM_SET_UNKNOWN;
}
static int DomSetDocProp(ph7_context *pCtx,const char *zName,ph7_value *pVal,int *pRc)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlDocPtr pDoc = pNd ? (xmlDocPtr)pNd->pNode : 0;
	int bVersion = DomNameIs(zName,"version") || DomNameIs(zName,"xmlVersion");
	int bUri = DomNameIs(zName,"documentURI");
	SyBlob sVal;
	if( DomNameIs(zName,"actualEncoding") || DomNameIs(zName,"config")
	 || DomNameIs(zName,"xmlEncoding") ){
		*pRc = DomRefuseWrite(pCtx,zName);
		return DOM_SET_DONE;
	}
	if( DomThisModern(pCtx) ){
		/* php 8.4's document has three names the 2004 one does not declare at
		 * all, and two of them write. */
		int rcM = DomSetModernDocProp(pCtx,zName,pVal,pDoc,pRc);
		if( rcM != DOM_SET_UNKNOWN ){
			return rcM;
		}
	}
	if( bVersion || bUri || DomNameIs(zName,"encoding") ){
		const char *zNew;
		if( DomWriteText(pCtx,"DOMDocument",zName,"?string",pVal,&sVal,pRc) == 0 ){
			return DOM_SET_DONE;
		}
		zNew = (const char *)SyBlobData(&sVal);
		if( pDoc == 0 ){
			SyBlobRelease(&sVal);
			return DOM_SET_DONE;
		}
		if( bVersion ){
			if( pDoc->version ){
				xmlFree((xmlChar *)pDoc->version);
			}
			pDoc->version = xmlStrdup((const xmlChar *)zNew);
		}else if( bUri ){
			if( pDoc->URL ){
				xmlFree((xmlChar *)pDoc->URL);
			}
			pDoc->URL = xmlStrdup((const xmlChar *)zNew);
		}else{
			/* php asks libxml for a converter and refuses the name outright when
			 * there is none -- so `$d->encoding = 'x'` (and the empty string a
			 * null coerces to) is a ValueError BEFORE anything is written,
			 * rather than a document that cannot be serialized later. */
			/* A null is refused before libxml is asked anything, as php does: the
			 * empty string it coerces to is a name a current libxml (2.15) answers
			 * WITH a converter, so asking would let the null through. */
			xmlCharEncodingHandlerPtr pEnc = ph7_value_is_null(pVal) ? 0
				: xmlFindCharEncodingHandler(zNew);
			if( pEnc == 0 ){
				SyBlobRelease(&sVal);
				*pRc = DomPropThrow(pCtx,"ValueError",0,"Invalid document encoding");
				return DOM_SET_DONE;
			}
			xmlCharEncCloseFunc(pEnc);
			if( pDoc->encoding ){
				xmlFree((xmlChar *)pDoc->encoding);
			}
			pDoc->encoding = xmlStrdup((const xmlChar *)zNew);
		}
		SyBlobRelease(&sVal);
		return DOM_SET_DONE;
	}
	{
		/* The seven directives. php declares each `bool`, so the screen is the
		 * typed-property one a real slot would have applied, and the value lands
		 * in the hidden word rather than in a property of its own. */
		sxu32 i;
		for( i = 0 ; i < SX_ARRAYSIZE(aDomDocFlag) ; ++i ){
			if( DomNameIs(zName,aDomDocFlag[i].zName) ){
				ph7_class_instance *pThis = PH7_ContextThis(pCtx);
				sxi64 iWord;
				if( DomWriteBool(pCtx,"DOMDocument",zName,pVal,pRc) == 0 ){
					return DOM_SET_DONE;
				}
				iWord = pThis ? PH7_NativeAttrInt(pThis,DOM_DFLAGS) : 0;
				if( ph7_value_to_bool(pVal) ){
					iWord |= aDomDocFlag[i].iBit;
				}else{
					iWord &= ~(sxi64)aDomDocFlag[i].iBit;
				}
				if( pThis ){
					PH7_NativeSetAttrInt(pCtx->pVm,pThis,DOM_DFLAGS,iWord);
				}
				return DOM_SET_DONE;
			}
		}
	}
	if( DomNameIs(zName,"standalone") || DomNameIs(zName,"xmlStandalone") ){
		if( DomWriteBool(pCtx,"DOMDocument",zName,pVal,pRc) == 0 ){
			return DOM_SET_DONE;
		}
		if( pDoc ){
			/* Either way it becomes a DECLARED answer: writing false is
			 * `standalone="no"` in the output, not the absent attribute. */
			pDoc->standalone = ph7_value_to_bool(pVal) ? 1 : 0;
		}
		return DOM_SET_DONE;
	}
	return DomSetNodeProp(pCtx,zName,pVal,pRc);
}
/* The two collections have nothing writable of their own; `length` is read-only. */
static int DomSetNothing(ph7_context *pCtx,const char *zName,ph7_value *pVal,int *pRc)
{
	SXUNUSED(pCtx); SXUNUSED(zName); SXUNUSED(pVal); SXUNUSED(pRc);
	return DOM_SET_UNKNOWN;
}
/* DOMProcessingInstruction adds target (its name) and data (its content) --
 * php declares it under DOMNode, not DOMCharacterData, so the character-data
 * methods are deliberately absent from it. */
static int DomPiProp(ph7_context *pCtx,const char *zName)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	if( DomNameIs(zName,"target") ){
		ph7_result_string(pCtx,(pNode && pNode->name) ? (const char *)pNode->name : "",-1);
		return 1;
	}
	if( DomNameIs(zName,"data") ){
		DomDataValue(pCtx,pNode);
		return 1;
	}
	/* php 8.4 puts the processing instruction UNDER `Dom\\CharacterData`, where
	 * the 2004 one sits directly under DOMNode -- so `$pi->length` and the two
	 * element siblings are answers in that tree and undefined properties in
	 * this one. The reader is the character data's own; nothing about a PI's
	 * content differs, only where php filed the class. */
	if( DomThisModern(pCtx)
	 && (DomCharDataProp(pCtx,zName) || DomChildNodeProp(pCtx,zName)) ){
		return 1;
	}
	return DomNodeProp(pCtx,zName);
}
/*
 * DOMNameSpaceNode's ten properties. It is not a DOMNode -- php gives it its
 * own class with no parent -- so it shares none of the readers above: what it
 * carries is the DECLARATION (an xmlNs) and the element that makes it.
 */
static int DomNsNodeProp(ph7_context *pCtx,const char *zName)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNsPtr pNs = pNd ? (xmlNsPtr)pNd->pNode : 0;
	ph7_class_instance *pOwner = pThis ? PH7_NativeAttrObj(pThis,DOM_NS_OWNER) : 0;
	phl_domnode *pOwnerNd = DomResOf(pOwner);
	const char *zPrefix = (pNs && pNs->prefix) ? (const char *)pNs->prefix : 0;
	if( pNs == 0 ){
		return 0;
	}
	if( DomNameIs(zName,"nodeName") ){
		if( zPrefix ){
			ph7_result_string_format(pCtx,"%s:%s",DOM_XMLNS_NAME,zPrefix);
		}else{
			ph7_result_string(pCtx,DOM_XMLNS_NAME,-1);
		}
		return 1;
	}
	if( DomNameIs(zName,"nodeValue") ){
		/* php builds its wrapper as a fake node whose text CHILD carries the
		 * URI, and an EMPTY href writes no child at all -- so the xmlns=""
		 * UNDECLARATION answers null here while namespaceURI below answers
		 * the empty string off the href itself. Both doors (the attribute
		 * lookups and the namespace:: axis) share this recognizer. */
		if( pNs->href && pNs->href[0] ){
			ph7_result_string(pCtx,(const char *)pNs->href,-1);
		}else{
			ph7_result_null(pCtx);
		}
		return 1;
	}
	if( DomNameIs(zName,"namespaceURI") ){
		ph7_result_string(pCtx,pNs->href ? (const char *)pNs->href : "",-1);
		return 1;
	}
	if( DomNameIs(zName,"nodeType") ){
		ph7_result_int(pCtx,XML_NAMESPACE_DECL);
		return 1;
	}
	/* php answers the EMPTY prefix for the default declaration, and `xmlns` as
	 * its local name -- the two halves of the name it is spelled with. */
	if( DomNameIs(zName,"prefix") ){
		ph7_result_string(pCtx,zPrefix ? zPrefix : "",-1);
		return 1;
	}
	if( DomNameIs(zName,"localName") ){
		ph7_result_string(pCtx,zPrefix ? zPrefix : DOM_XMLNS_NAME,-1);
		return 1;
	}
	if( DomNameIs(zName,"isConnected") ){
		ph7_result_bool(pCtx,pOwnerNd != 0
			&& DomIsConnected((xmlNodePtr)pOwnerNd->pNode));
		return 1;
	}
	if( DomNameIs(zName,"ownerDocument") ){
		DomResultWrap(pCtx,DomThisDoc(pCtx));
		return 1;
	}
	if( DomNameIs(zName,"parentNode") || DomNameIs(zName,"parentElement") ){
		DomResultWrap(pCtx,pOwner);
		return 1;
	}
	return 0;
}
/*
 * Every property DOMEntity adds is read-only, and the refusal is raised HERE
 * rather than by falling through to the reader: the reader is where the three
 * deprecated names raise their notice, and php's write never reaches it -- the
 * readonly Error comes first and says nothing about deprecation.
 */
static int DomSetEntityProp(ph7_context *pCtx,const char *zName,ph7_value *pVal,int *pRc)
{
	if( DomNameIs(zName,"publicId") || DomNameIs(zName,"systemId")
	 || DomNameIs(zName,"notationName") || DomNameIs(zName,"actualEncoding")
	 || DomNameIs(zName,"encoding") || DomNameIs(zName,"version") ){
		*pRc = DomRefuseWrite(pCtx,zName);
		return DOM_SET_DONE;
	}
	return DomSetNodeProp(pCtx,zName,pVal,pRc);
}
/*
 * DOMNotation: the two identifiers a `<!NOTATION ...>` declares.
 *
 * Both are plain strings that answer "" for the half that is absent -- a
 * SYSTEM-only notation reads "" from `publicId` -- where DOMEntity's same-named
 * pair are `?string`. The node under them is the stand-in DomNotationNode
 * built, which shares the entity's layout, so both identifiers are read from
 * the same two fields.
 */
static int DomNotationProp(ph7_context *pCtx,const char *zName)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	xmlNodePtr pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	xmlEntityPtr pNot = (pNode && pNode->type == XML_NOTATION_NODE)
		? (xmlEntityPtr)pNode : 0;
	if( DomNameIs(zName,"publicId") ){
		ph7_result_string(pCtx,(pNot && pNot->ExternalID) ? (const char *)pNot->ExternalID : "",-1);
		return 1;
	}
	if( DomNameIs(zName,"systemId") ){
		ph7_result_string(pCtx,(pNot && pNot->SystemID) ? (const char *)pNot->SystemID : "",-1);
		return 1;
	}
	return DomNodeProp(pCtx,zName);
}
static int DomSetNotationProp(ph7_context *pCtx,const char *zName,ph7_value *pVal,int *pRc)
{
	if( DomNameIs(zName,"publicId") || DomNameIs(zName,"systemId") ){
		*pRc = DomRefuseWrite(pCtx,zName);
		return DOM_SET_DONE;
	}
	return DomSetNodeProp(pCtx,zName,pVal,pRc);
}
/*
 * DOMXPath's two, out of the hidden slots that hold them: php declares both
 * VIRTUAL, so `document` is read-only because its handler has no writer (and not
 * because the slot is `readonly`, which is why php's isReadOnly() is false there)
 * and the write refusal is the reader's, exactly as it is for a node's `nodeName`.
 */
/* Which of the two XPath classes a diagnostic has to name. The 2004 class and
 * php 8.4's `Dom\XPath` share every C body here -- one evaluator, one
 * registration table -- and differ only in what they SAY and in the family of
 * the wrappers a result carries.
 *
 * The DOCUMENT answers it, not the receiver's own name: php names the declaring
 * SCOPE, so a user subclass of the 2004 class is still "DOMXPath" in its
 * messages however it is spelled -- including one declared inside a `Dom\`
 * namespace of its own, which a name test gets wrong. Each class can only ever
 * hold its own tree's document, the constructors' signatures seeing to that, so
 * the family flag IS the scope; `Dom\XPath` is final and has no subclass to
 * confuse it. Before a constructor runs there is no document and the answer is
 * the 2004 name, which is the only class reachable in that state. */
static const char * DomXPathClassName(ph7_class_instance *pThis)
{
	return DomDocFlag(pThis ? PH7_NativeAttrObj(pThis,XP_DOC) : 0,DOM_F_MODERN)
		? "Dom\\XPath" : "DOMXPath";
}
static int DomXPathProp(ph7_context *pCtx,const char *zName)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	if( DomNameIs(zName,"document") ){
		ph7_class_instance *pDoc = pThis ? PH7_NativeAttrObj(pThis,XP_DOC) : 0;
		if( DomResOf(pDoc) == 0 ){
			/* No context to read the document from (a subclass constructor
			 * that never called the parent's): php's Invalid State. */
			DomThrowAlways(pCtx,DOM_ERR_INVALID_STATE);
			return 1;
		}
		DomResultWrap(pCtx,pDoc);
		return 1;
	}
	if( DomNameIs(zName,"registerNodeNamespaces") ){
		ph7_result_bool(pCtx,pThis ? PH7_NativeAttrTruthy(pThis,XP_NSDEF) : 1);
		return 1;
	}
	return 0;
}
static int DomSetXPathProp(ph7_context *pCtx,const char *zName,ph7_value *pVal,int *pRc)
{
	if( DomNameIs(zName,"registerNodeNamespaces") ){
		ph7_class_instance *pThis = PH7_ContextThis(pCtx);
		if( DomWriteBool(pCtx,DomXPathClassName(pThis),zName,pVal,pRc) == 0 ){
			return DOM_SET_DONE;
		}
		if( pThis ){
			PH7_NativeSetAttrBool(pCtx->pVm,pThis,XP_NSDEF,ph7_value_to_bool(pVal));
		}
		return DOM_SET_DONE;
	}
	/* `document` falls through to the shared refusal, which reads the class's own
	 * recognizer and words php's `Cannot modify readonly property`. */
	return DOM_SET_UNKNOWN;
}
/*
 * DOMDocumentFragment::appendXML(string $data): bool
 * Dom\DocumentFragment::appendXml(string $data): bool
 *
 * php parses the chunk as a well-balanced FRAGMENT (no single root required,
 * bare text allowed) and appends what it produced; anything libxml refuses is
 * `false` with nothing appended.
 *
 * One body under two spellings: php's 8.4 tree renamed the trailing `XML` to
 * `Xml` and made the tentative return type real, but the parse, the refusals
 * and the empty-chunk `false` are the same. The name travels because it is
 * what libxml's captured parser errors are worded with, and a reader who
 * called the modern door must not be told about the 2004 one.
 */
static int DomFragAppendXml(ph7_context *pCtx,int nArg,ph7_value **apArg,
	const char *zWho)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	const char *zXml = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	xmlNodePtr pFrag,pList = 0;
	sxu32 nMark;
	int rc;
	if( pNd == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pFrag = (xmlNodePtr)pNd->pNode;
	if( DomNodeReadOnly(pFrag) ){
		/* A CONSTRUCTED fragment -- `new DOMDocumentFragment()` -- refuses
		 * this door the way every child-list door refuses an ownerless
		 * receiver, where its append() takes the same chunk's nodes. */
		return DomThrow(pCtx,DOM_ERR_NO_MOD);
	}
	if( zXml[0] == 0 ){
		/* php refuses an empty chunk itself rather than parsing one, and the
		 * refusal has to be OURS for the same reason: libxml does not agree
		 * with itself across versions here. 2.9 answers a nonzero code for a
		 * chunk with nothing in it, 2.13 answers 0 and an empty node list --
		 * so leaving the question to the library makes the door's answer
		 * depend on which libxml the binary was linked against, which is what
		 * it did before this screen. Neither raises a diagnostic. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	nMark = PH7_LibxmlCaptureBegin(pCtx->pVm);
	rc = xmlParseBalancedChunkMemory(pFrag->doc,0,0,0,(const xmlChar *)zXml,&pList);
	PH7_LibxmlCaptureEnd(pCtx->pVm,nMark,zWho);
	if( rc != 0 ){
		if( pList ){
			xmlFreeNodeList(pList);
		}
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	while( pList ){
		xmlNodePtr pNext = pList->next;
		pList->next = pList->prev = 0;
		DomLinkLast(pFrag,pList);
		pList = pNext;
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
DOM_METHOD(vm_builtin_DOMDocumentFragment_appendXML)
{
	return DomFragAppendXml(pCtx,nArg,apArg,"DOMDocumentFragment::appendXML");
}
DOM_METHOD(vm_builtin_Dom_DocumentFragment_appendXml)
{
	return DomFragAppendXml(pCtx,nArg,apArg,"Dom\\DocumentFragment::appendXml");
}
/* DOMDocument::getElementsByTagName / DOMElement::getElementsByTagName --
 * php declares it on those two, not on DOMNode, so both specs name it. */
DOM_METHOD(vm_builtin_Dom_getElementsByTagName)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	const char *zName = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	ph7_class_instance *pList;
	if( pThis == 0 ){
		return PH7_OK;
	}
	pList = DomNewCollection(pCtx->pVm,
		DomCollClassFor(pCtx,DomThisDoc(pCtx),"DOMNodeList","Dom\\HTMLCollection"),
		DomThisDoc(pCtx),DNL_GEBTN,pThis,zName,0,0);
	if( pList == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	PH7_NativeResultObject(pCtx,pList);
	return PH7_OK;
}
/*
 * DOMDocument::getElementsByTagNameNS / DOMElement::getElementsByTagNameNS
 * (?string $namespace, string $localName): DOMNodeList
 *
 * The namespace-aware half of the only two lookups the DOM has, and the one
 * every namespaced format is read with -- an XSLT stylesheet, a SOAP envelope, a
 * sitemap. Undefined here, so the URI could be answered for a node already found
 * and never searched FOR.
 *
 * The list is live and the receiver is never in it, exactly as the name-only
 * one; DomGebtnMatch carries php's asymmetric wildcard rules.
 */
DOM_METHOD(vm_builtin_Dom_getElementsByTagNameNS)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	const char *zUri = DomArgStrOrNull(nArg,apArg,0);
	const char *zName = nArg > 1 ? ph7_value_to_string(apArg[1],0) : "";
	ph7_class_instance *pList;
	if( pThis == 0 ){
		return PH7_OK;
	}
	pList = DomNewCollection(pCtx->pVm,
		DomCollClassFor(pCtx,DomThisDoc(pCtx),"DOMNodeList","Dom\\HTMLCollection"),
		DomThisDoc(pCtx),DNL_GEBTNNS,pThis,
		zName,zUri ? zUri : "",0);
	if( pList == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	PH7_NativeResultObject(pCtx,pList);
	return PH7_OK;
}

/*
 * Dom\Document::getElementsByClassName / Dom\Element::getElementsByClassName
 * (string $classNames): Dom\HTMLCollection
 *
 * php 8.4's tree only -- the 2004 classes declare no such name, so this body
 * never has to pick a collection family the way the two name lookups do.
 *
 * The whole query goes into the name slot as WRITTEN; splitting it here would
 * have to be redone on every question anyway, because the list is live and the
 * walk re-reads it each time DomListCount or DomListItem asks.
 */
DOM_METHOD(vm_builtin_Dom_getElementsByClassName)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	const char *zNames = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	ph7_class_instance *pList;
	if( pThis == 0 ){
		return PH7_OK;
	}
	pList = DomNewCollection(pCtx->pVm,"Dom\\HTMLCollection",
		DomThisDoc(pCtx),DNL_GEBCN,pThis,zNames,0,0);
	if( pList == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	PH7_NativeResultObject(pCtx,pList);
	return PH7_OK;
}

/* ===== the CSS selector engine =====
 *
 * php 8.4's six selector doors -- `querySelector`, `querySelectorAll`,
 * `closest` and `matches` -- are the only surface of either DOM tree that
 * takes a CSS selector rather than a name or an XPath expression, so the
 * grammar, the matcher and the refusal vocabulary all live here and nowhere
 * else.
 *
 * php runs lexbor's selector parser, whose diagnostics are a THREE-tier
 * table rather than a supported/unsupported split, and the tiers are not
 * guessable from the standard -- they were swept out of the oracle:
 *
 *   evaluated          the structural pseudo-classes, plus `:not`, `:is`,
 *                      `:where` and `:has`
 *   always true        `:enabled` and `:read-only` -- lexbor answers the
 *                      question an XML element cannot be asked, and every
 *                      element is enabled and read-only
 *   always false       `:hover`, `:active`, `:focus`, `:link`, `:any-link`,
 *                      `:checked`, `:disabled`, `:required`, `:optional`,
 *                      `:read-write`, `:placeholder-shown` -- parsed, never
 *                      matched, no refusal
 *   `Not supported`    a name lexbor KNOWS and declines to evaluate, the
 *                      pseudo-ELEMENTS among them
 *   `Unexpected token` a name it does not know at all
 *
 * so `:visited` refuses where `:hover` quietly matches nothing, and `:foo`
 * and `::before` refuse under DIFFERENT sentences. `:blank` is its own case
 * again: lexbor cites the working group's open issue and uses code 9 where
 * every other refusal here is the syntax code 12.
 *
 * Matching is byte-exact on names and on values. The case-insensitive half
 * of the standard's rule belongs to a quirks-mode HTML document, and neither
 * document this tree can build is one -- `mixed` does not find `<Mixed/>`.
 */

#define CSS_ANY    0   /* `*`, and the empty compound                       */
#define CSS_TYPE   1   /* a type selector                                   */
#define CSS_ID     2   /* `#x`                                              */
#define CSS_CLASS  3   /* `.x`                                              */
#define CSS_ATTR   4   /* `[...]`                                           */
#define CSS_PSEUDO 5   /* an evaluated pseudo-class                         */
#define CSS_TRUE   6   /* a pseudo-class that matches every element         */
#define CSS_FALSE  7   /* a pseudo-class that matches none                  */

/* the six attribute operators, `[a]` being the absent one */
#define CSS_A_HAS  0
#define CSS_A_EQ   1   /* =  */
#define CSS_A_INC  2   /* ~= */
#define CSS_A_DASH 3   /* |= */
#define CSS_A_PRE  4   /* ^= */
#define CSS_A_SUF  5   /* $= */
#define CSS_A_SUB  6   /* *= */

/* the evaluated pseudo-classes */
#define CSS_P_ROOT       0
#define CSS_P_EMPTY      1
#define CSS_P_NTH_CHILD  2
#define CSS_P_NTH_LAST   3
#define CSS_P_NTH_TYPE   4
#define CSS_P_NTH_LTYPE  5
#define CSS_P_NOT        6
#define CSS_P_IS         7
#define CSS_P_HAS        8
/* the form and link states, read off the element's name and attributes as php's
 * adapted lexbor matcher reads them (see CssFormState) */
#define CSS_P_LINK       9    /* :link and :any-link */
#define CSS_P_CHECKED    10
#define CSS_P_DISABLED   11
#define CSS_P_ENABLED    12
#define CSS_P_REQUIRED   13
#define CSS_P_OPTIONAL   14
#define CSS_P_READWRITE  15
#define CSS_P_READONLY   16
#define CSS_P_PLACEHOLD  17

/* how a compound relates to the one on its LEFT; NONE is the leftmost of a
 * complex selector, and a leading combinator there is what makes `:has(> p)`
 * a RELATIVE selector rather than a malformed one. */
#define CSS_C_NONE  0
#define CSS_C_DESC  1
#define CSS_C_CHILD 2
#define CSS_C_ADJ   3   /* + */
#define CSS_C_SIB   4   /* ~ */

/* the four refusals */
#define CSS_E_OK      0
#define CSS_E_TOKEN   1   /* Unexpected token: X                 */
#define CSS_E_EMPTYFN 2   /* Pseudo function can't be empty: f() */
#define CSS_E_NOSUP   3   /* Not supported: X                    */
#define CSS_E_BLANK   4   /* the working group's open issue      */
#define CSS_E_EOFFN   5   /* End Of File in pseudo function      */

typedef struct css_simple css_simple;
struct css_simple {
	int iKind;                /* CSS_*                                      */
	int iOp;                  /* the attribute operator, or the pseudo code */
	sxu32 iName; int nName;   /* offset into sStr: type/attribute/class/id  */
	sxu32 iVal;  int nVal;    /* offset into sStr: the attribute value      */
	int bNoCase;              /* `[a="v" i]`                                */
	int bAnyNs;               /* `*|name`                                   */
	long a,b;                 /* the `an+b` of an nth-* pseudo-class (lexbor's longs) */
	int bNoMatch;             /* an attribute written with a namespace prefix */
	int iArg,nArg;            /* the run in aList a functional pseudo takes */
	int iNext;                /* the next simple in this compound, -1 last  */
};
typedef struct css_compound css_compound;
struct css_compound {
	int iFirst;               /* its first simple, -1 for a bare `*`        */
	int iComb;                /* CSS_C_*: how it relates to iLeft           */
	int iLeft;                /* the compound on its left, -1 at the head   */
};
typedef struct css_sel css_sel;
struct css_sel {
	const char *z; int n; int i;   /* the selector text and the read point  */
	SySet aSimple;                 /* css_simple                            */
	SySet aComp;                   /* css_compound                          */
	SySet aList;                   /* int: runs of rightmost-compound ids   */
	SyBlob sStr;                   /* the unescaped name and value bytes    */
	int iTop,nTop;                 /* the top-level run in aList            */
	int iErr;                      /* CSS_E_*                               */
	SyBlob sTok;                   /* the token text the refusal names      */
};

#define CssSimpleAt(P,I) ((css_simple *)SySetBasePtrJump(&(P)->aSimple,(I)))
#define CssCompAt(P,I)   ((css_compound *)SySetBasePtrJump(&(P)->aComp,(I)))
#define CssListAt(P,I)   (((int *)SySetBasePtr(&(P)->aList))[(I)])
#define CssStr(P,OFF)    ((const char *)SyBlobData(&(P)->sStr) + (OFF))

/* The name tables the sweep produced. Order inside each is the sweep's. */
static const char * const azCssFalse[] = { "hover", "active", "focus" };
/* ...and the states php evaluates, in CSS_P_LINK.. order (two names share the
 * first). */
static const struct { const char *zName; int iOp; } aCssState[] = {
	{ "link", CSS_P_LINK }, { "any-link", CSS_P_LINK }, { "checked", CSS_P_CHECKED },
	{ "disabled", CSS_P_DISABLED }, { "enabled", CSS_P_ENABLED },
	{ "required", CSS_P_REQUIRED }, { "optional", CSS_P_OPTIONAL },
	{ "read-write", CSS_P_READWRITE }, { "read-only", CSS_P_READONLY },
	{ "placeholder-shown", CSS_P_PLACEHOLD }
};
/* ...of which these four are lexbor FUNCTIONS (`:lang(en)`); the rest are
 * bare names. */
static const char * const azCssNoSupFn[] = { "lang", "dir", "nth-col", "nth-last-col" };
static const char * const azCssNoSup[] = {
	"scope", "lang", "dir", "focus-visible", "focus-within", "visited",
	"target", "target-within", "valid", "invalid", "in-range", "out-of-range",
	"default", "indeterminate", "current", "past", "future", "fullscreen",
	"user-invalid", "local-link", "nth-col", "nth-last-col"
};
/* ...and the pseudo-ELEMENTS lexbor knows. A name it does not know is an
 * unexpected token under BOTH colon counts, so this table is the whole
 * difference `::` makes. */
static const char * const azCssNoSupElem[] = {
	"before", "after", "first-line", "first-letter", "marker", "selection",
	"backdrop", "placeholder", "target-text", "spelling-error", "grammar-error"
};

static int CssNameIn(const char * const *apName,int nName,const char *z,int n)
{
	int i;
	for( i = 0 ; i < nName ; i++ ){
		if( (int)SyStrlen(apName[i]) == n && SyMemcmp(apName[i],z,(sxu32)n) == 0 ){
			return 1;
		}
	}
	return 0;
}

/* ----- the reader ----- */

static int CssIsWs(int c)
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r';
}
static void CssSkipWs(css_sel *p)
{
	while( p->i < p->n && CssIsWs(p->z[p->i]) ){
		p->i++;
	}
}
static int CssPeek(css_sel *p)
{
	return p->i < p->n ? (unsigned char)p->z[p->i] : -1;
}
static int CssIsNameChar(int c)
{
	/* a NUL is a name byte: the standard replaces it with U+FFFD rather than
	 * ending the token, so `p\0q` is one identifier that matches nothing --
	 * not the refusal a C string terminator would suggest */
	return c == '_' || c == '-' || c == 0 || c >= 0x80
		|| (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}
static int CssIsEscapeAt(css_sel *p,int iPos);
static int CssIsNameStart(css_sel *p,int iPos)
{
	int c = iPos < p->n ? (unsigned char)p->z[iPos] : -1;
	if( c == '\\' ){
		return CssIsEscapeAt(p,iPos);
	}
	if( c == '-' ){
		int d = iPos + 1 < p->n ? (unsigned char)p->z[iPos+1] : -1;
		return d == '-' || d == '_' || (d == '\\' && CssIsEscapeAt(p,iPos + 1)) || d >= 0x80
			|| (d >= 'a' && d <= 'z') || (d >= 'A' && d <= 'Z');
	}
	return c == '_' || c >= 0x80 || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}
/*
 * CSS's "consume an escaped code point", with p->i on the backslash: one to six
 * hex digits and the single whitespace after them (a code point of zero, a
 * surrogate or one past U+10FFFF reading as U+FFFD), or else the code point
 * behind the backslash taken as itself -- and a backslash at the end of the
 * input is U+FFFD too. Appended as UTF-8.
 */
static void CssAppendEscape(css_sel *p,SyBlob *pOut)
{
	sxu32 cp = 0;
	int nHex = 0;
	unsigned char zU[4];
	int nU = 0;
	p->i++;
	if( p->i >= p->n ){
		cp = 0xFFFD;
	}else{
		while( nHex < 6 && p->i < p->n && SyisHex(p->z[p->i]) ){
			int h = (unsigned char)p->z[p->i];
			cp = cp * 16 + (sxu32)(h <= '9' ? h - '0' : (h | 0x20) - 'a' + 10);
			nHex++;
			p->i++;
		}
		if( nHex > 0 ){
			if( p->i + 1 < p->n && p->z[p->i] == '\r' && p->z[p->i+1] == '\n' ){
				p->i += 2;
			}else if( p->i < p->n && CssIsWs((unsigned char)p->z[p->i]) ){
				p->i++;
			}
			if( cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF) ){
				cp = 0xFFFD;
			}
		}else{
			/* the byte behind the backslash, with the rest of its UTF-8 */
			int c = (unsigned char)p->z[p->i];
			int nLen = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
			if( p->i + nLen > p->n ){
				nLen = p->n - p->i;
			}
			SyBlobAppend(pOut,&p->z[p->i],(sxu32)nLen);
			p->i += nLen;
			return;
		}
	}
	if( cp < 0x80 ){ zU[nU++] = (unsigned char)cp; }
	else if( cp < 0x800 ){ zU[nU++] = (unsigned char)(0xC0|(cp>>6)); zU[nU++] = (unsigned char)(0x80|(cp&0x3F)); }
	else if( cp < 0x10000 ){ zU[nU++] = (unsigned char)(0xE0|(cp>>12)); zU[nU++] = (unsigned char)(0x80|((cp>>6)&0x3F)); zU[nU++] = (unsigned char)(0x80|(cp&0x3F)); }
	else{ zU[nU++] = (unsigned char)(0xF0|(cp>>18)); zU[nU++] = (unsigned char)(0x80|((cp>>12)&0x3F)); zU[nU++] = (unsigned char)(0x80|((cp>>6)&0x3F)); zU[nU++] = (unsigned char)(0x80|(cp&0x3F)); }
	SyBlobAppend(pOut,zU,(sxu32)nU);
}
/* A backslash that starts an escape: not one in front of a newline. */
static int CssIsEscapeAt(css_sel *p,int iPos)
{
	return iPos < p->n && p->z[iPos] == '\\'
		&& !(iPos + 1 < p->n && (p->z[iPos+1] == '\n' || p->z[iPos+1] == '\r' || p->z[iPos+1] == '\f'));
}
/* The identifier's code points from p->i on, escapes decoded, into pOut. */
static void CssDecodeIdent(css_sel *p,SyBlob *pOut)
{
	while( p->i < p->n ){
		if( p->z[p->i] == '\\' ){
			if( !CssIsEscapeAt(p,p->i) ){
				break;
			}
			CssAppendEscape(p,pOut);
			continue;
		}
		if( !CssIsNameChar((unsigned char)p->z[p->i]) ){
			break;
		}
		SyBlobAppend(pOut,&p->z[p->i],1);
		p->i++;
	}
}
/* Does a CSS numeric token start at iPos (a digit, `.digit`, or a sign before
 * either)? */
static int CssIsNumStart(css_sel *p,int iPos)
{
	int c = iPos < p->n ? (unsigned char)p->z[iPos] : -1;
	if( c == '+' || c == '-' ){
		iPos++;
		c = iPos < p->n ? (unsigned char)p->z[iPos] : -1;
	}
	if( c >= '0' && c <= '9' ){
		return 1;
	}
	return c == '.' && iPos + 1 < p->n && p->z[iPos+1] >= '0' && p->z[iPos+1] <= '9';
}
/* A CSS numeric token at p->i -- a number, a percentage or a dimension -- as
 * the refusal names it: the number written back (lexbor_num.c), then a `%`
 * or the unit, its escapes decoded. */
static void CssFailNumber(css_sel *p)
{
	/* lexbor's consume-a-number, with its quirks: the digits go into a
	 * 128-byte buffer and any past it are DROPPED (the exponent is not told,
	 * so a long run of leading zeros swallows the number), the fraction's
	 * length is the exponent, and the exponent's own digits stop counting near
	 * INT_MAX. lexbor's strtod and dtoa then turn it into the text the refusal
	 * names (lexbor_num.c), a leading `-` negating it and a `+` not shown. */
	unsigned char aDig[128];
	char zOut[128];
	int nDig = 0,iExp = 0,bNeg = 0;
	double v;
	if( p->z[p->i] == '+' || p->z[p->i] == '-' ){
		bNeg = p->z[p->i] == '-';
		p->i++;
	}
	while( p->i < p->n && p->z[p->i] >= '0' && p->z[p->i] <= '9' ){
		if( nDig < (int)sizeof(aDig) ){
			aDig[nDig++] = (unsigned char)p->z[p->i];
		}
		p->i++;
	}
	if( p->i + 1 < p->n && p->z[p->i] == '.' && p->z[p->i+1] >= '0' && p->z[p->i+1] <= '9' ){
		int nWhole = nDig;
		p->i++;
		while( p->i < p->n && p->z[p->i] >= '0' && p->z[p->i] <= '9' ){
			if( nDig < (int)sizeof(aDig) ){
				aDig[nDig++] = (unsigned char)p->z[p->i];
			}
			p->i++;
		}
		iExp = -(nDig - nWhole);
	}
	if( p->i < p->n && (p->z[p->i] == 'e' || p->z[p->i] == 'E') ){
		int j = p->i + 1,bENeg = 0,iEDig = 0;
		if( j < p->n && (p->z[j] == '+' || p->z[j] == '-') ){
			bENeg = p->z[j] == '-';
			j++;
		}
		if( j < p->n && p->z[j] >= '0' && p->z[j] <= '9' ){
			p->i = j;
			while( p->i < p->n && p->z[p->i] >= '0' && p->z[p->i] <= '9' ){
				if( iEDig < 0x7fffffff / 10 ){
					iEDig = (p->z[p->i] - '0') + iEDig * 10;
				}
				p->i++;
			}
			iExp = bENeg ? -(iEDig - iExp) : iEDig + iExp;
		}
	}
	v = PH7_LexborStrtod(aDig,(size_t)nDig,iExp);
	if( bNeg ){
		v = -v;
	}
	SyBlobAppend(&p->sTok,zOut,(sxu32)PH7_LexborDtoa(v,zOut,sizeof(zOut) - 1));
	if( p->i < p->n && p->z[p->i] == '%' ){
		SyBlobAppend(&p->sTok,"%",1);
		p->i++;
		return;
	}
	if( CssIsNameStart(p,p->i) ){
		CssDecodeIdent(p,&p->sTok);
	}
}
/*
 * The refusal names the token it stopped on, so it is read the way the CSS
 * tokenizer would: an identifier whole, an at-keyword with its `@`, a number
 * as lexbor writes it back (CssFailNumber), anything else as the single byte
 * -- and nothing at all as `END-OF-FILE`, which is the sentence php prints for
 * every truncated selector.
 */
static int CssFailToken(css_sel *p)
{
	int iStart = p->i;
	SyBlobReset(&p->sTok);
	p->iErr = CSS_E_TOKEN;
	if( p->i < p->n && p->z[p->i] == '(' && p->i > 0 && CssIsNameChar((unsigned char)p->z[p->i-1]) ){
		/* The parser already took the name a `(` follows (`.c(`, `p(`,
		 * `[x(`): lexbor's tokenizer read the two as ONE function token, and
		 * names that... */
		int iName = p->i;
		while( iName > 0 && CssIsNameChar((unsigned char)p->z[iName-1]) ){
			iName--;
		}
		/* ...unless a `#` or `@` opened it: that name was a hash or an
		 * at-keyword token, and the `(` is a token of its own */
		if( iName == 0 || (p->z[iName-1] != '#' && p->z[iName-1] != '@') ){
			SyBlobAppend(&p->sTok,&p->z[iName],(sxu32)(p->i - iName));
			SyBlobAppend(&p->sTok,"(",1);
			p->i++;
			return 0;
		}
	}
	if( p->i >= p->n ){
		SyBlobAppend(&p->sTok,"END-OF-FILE",sizeof("END-OF-FILE")-1);
		return 0;
	}
	if( CssIsNumStart(p,p->i) ){
		CssFailNumber(p);
		return 0;
	}
	if( p->z[p->i] == '@' ){
		p->i++;
	}
	if( CssIsNameStart(p,p->i) ){
		/* an identifier is named decoded, as the tokenizer read it -- and one
		 * the `(` follows is lexbor's FUNCTION token, named with it */
		SyBlobAppend(&p->sTok,&p->z[iStart],(sxu32)(p->i - iStart));
		CssDecodeIdent(p,&p->sTok);
		if( p->i < p->n && p->z[p->i] == '(' ){
			SyBlobAppend(&p->sTok,"(",1);
			p->i++;
		}
		return 0;
	}
	if( p->i == iStart ){
		p->i++;
	}
	SyBlobAppend(&p->sTok,&p->z[iStart],(sxu32)(p->i - iStart));
	return 0;
}
static int CssFailNamed(css_sel *p,int iErr,const char *z,int n)
{
	SyBlobReset(&p->sTok);
	SyBlobAppend(&p->sTok,z,(sxu32)n);
	p->iErr = iErr;
	return 0;
}
/*
 * An identifier into the string blob, answering its offset and length, its
 * escapes decoded (CssAppendEscape): `.\\31 23` is the class `123`.
 */
static int CssReadName(css_sel *p,sxu32 *piOff,int *pnLen)
{
	sxu32 iOff = SyBlobLength(&p->sStr);
	*piOff = iOff;
	*pnLen = 0;
	if( !CssIsNameStart(p,p->i) ){
		return CssFailToken(p);
	}
	CssDecodeIdent(p,&p->sStr);
	*piOff = iOff;
	*pnLen = (int)(SyBlobLength(&p->sStr) - iOff);
	return 1;
}
/* An identifier or a quoted string -- an attribute's value is either. */
static int CssReadValue(css_sel *p,sxu32 *piOff,int *pnLen)
{
	int q = CssPeek(p);
	sxu32 iOff;
	if( q != '"' && q != '\'' ){
		return CssReadName(p,piOff,pnLen);
	}
	iOff = SyBlobLength(&p->sStr);
	p->i++;
	while( p->i < p->n && (unsigned char)p->z[p->i] != q ){
		if( p->z[p->i] == '\\' ){
			if( p->i + 1 >= p->n ){
				p->i++;   /* a string's last backslash is dropped */
				continue;
			}
			if( p->z[p->i+1] == '\n' || p->z[p->i+1] == '\f' ){
				p->i += 2;   /* an escaped newline continues the string */
				continue;
			}
			if( p->z[p->i+1] == '\r' ){
				p->i += (p->i + 2 < p->n && p->z[p->i+2] == '\n') ? 3 : 2;
				continue;
			}
			CssAppendEscape(p,&p->sStr);
			continue;
		}
		SyBlobAppend(&p->sStr,&p->z[p->i],1);
		p->i++;
	}
	if( p->i >= p->n ){
		return CssFailToken(p);
	}
	p->i++;
	*piOff = iOff;
	*pnLen = (int)(SyBlobLength(&p->sStr) - iOff);
	return 1;
}

/* ----- the parser ----- */

static int CssParseList(css_sel *p,int *piRun,int *pnRun,int bRelative);
static int CssParseComplex(css_sel *p,int bRelative);

/* Does a fraction or an exponent follow at iPos -- the digits read so far
 * were the start of a FLOAT number token? */
static int CssNthFloatAt(css_sel *p,int iPos)
{
	int j;
	if( iPos + 1 < p->n && p->z[iPos] == '.' && p->z[iPos+1] >= '0' && p->z[iPos+1] <= '9' ){
		return 1;
	}
	if( iPos >= p->n || (p->z[iPos] != 'e' && p->z[iPos] != 'E') ){
		return 0;
	}
	j = iPos + 1;
	if( j < p->n && (p->z[j] == '+' || p->z[j] == '-') ){
		j++;
	}
	return j < p->n && p->z[j] >= '0' && p->z[j] <= '9';
}
/* `an+b`, `odd`, `even`, and the bare integer -- with whitespace allowed on
 * either side of the sign, which is why the sign is read as its own step.
 * lexbor reads it as TOKENS, and a float number (or a dimension on one,
 * `1.5n`) is not an integer: the refusal names that whole token, a sign
 * written against it included, where reading digits stopped at the point. */
/* An integer's digits as lexbor's An+B takes them: a number token (its
 * strtod, at most 128 digits kept) clamped into a long by
 * lexbor_conv_double_to_long. iFrom..iTo are the digits, sign excluded. */
static long CssNthNumber(css_sel *p,int iFrom,int iTo,int iSign)
{
	unsigned char aDig[128];
	int n = 0;
	double v;
	while( iFrom < iTo ){
		if( n < (int)sizeof(aDig) ){
			aDig[n++] = (unsigned char)p->z[iFrom];
		}
		iFrom++;
	}
	v = PH7_LexborStrtod(aDig,(size_t)n,0) * iSign;
	if( v > (double)LONG_MAX ){
		return LONG_MAX;
	}
	if( v < (double)LONG_MIN ){
		return -LONG_MAX;
	}
	return (long)v;
}
static int CssReadNth(css_sel *p,long *pa,long *pb);
/*
 * An+B written with an escape (`\\6e +1`, `2\\6e`): its identifier -- the
 * whole token, or the unit after the digits -- is decoded and the An+B read
 * over the plain spelling, then the read point carried back. An identifier
 * that decodes to a digit first (`\\32 n`) is no number: it is that
 * identifier, refused by its decoded name. Answers -1 when there is no
 * escape to decode.
 */
static int CssReadNthEscaped(css_sel *p,long *pa,long *pb)
{
	int j = p->i,iId,iIdEnd,bEsc = 0,bWhole,rc,nPre;
	SyBlob sDec,sBuf;
	css_sel q;
	if( CssIsNameStart(p,j) ){
		iId = j;
	}else{
		if( j < p->n && (p->z[j] == '+' || p->z[j] == '-') ){
			j++;
		}
		while( j < p->n && p->z[j] >= '0' && p->z[j] <= '9' ){
			j++;
		}
		if( !CssIsNameStart(p,j) ){
			return -1;
		}
		iId = j;
	}
	for( iIdEnd = iId ; iIdEnd < p->n ; iIdEnd++ ){
		if( p->z[iIdEnd] == '\\' ){
			bEsc = 1;
			break;
		}
		if( !CssIsNameChar((unsigned char)p->z[iIdEnd]) && iIdEnd > iId ){
			break;
		}
		if( iIdEnd == iId && p->z[iIdEnd] == '-' ){
			continue;
		}
	}
	if( !bEsc ){
		return -1;
	}
	bWhole = iId == p->i;
	SyBlobInit(&sDec,p->aList.pAllocator);
	{
		int iSave = p->i;
		p->i = iId;
		CssDecodeIdent(p,&sDec);
		iIdEnd = p->i;
		p->i = iSave;
	}
	{
		const char *zD = (const char *)SyBlobData(&sDec);
		int nD = (int)SyBlobLength(&sDec);
		int bDigit = nD > 0 && ((zD[0] >= '0' && zD[0] <= '9')
			|| (zD[0] == '-' && nD > 1 && zD[1] >= '0' && zD[1] <= '9'));
		if( bWhole && bDigit ){
			SyBlobReset(&p->sTok);
			SyBlobAppend(&p->sTok,zD,(sxu32)nD);
			p->iErr = CSS_E_TOKEN;
			p->i = iIdEnd;
			SyBlobRelease(&sDec);
			return 0;
		}
	}
	SyBlobInit(&sBuf,p->aList.pAllocator);
	nPre = iId - p->i;
	SyBlobAppend(&sBuf,&p->z[p->i],(sxu32)nPre);
	SyBlobAppend(&sBuf,SyBlobData(&sDec),SyBlobLength(&sDec));
	SyBlobAppend(&sBuf,&p->z[iIdEnd],(sxu32)(p->n - iIdEnd));
	q = *p;
	q.z = (const char *)SyBlobData(&sBuf);
	q.n = (int)SyBlobLength(&sBuf);
	q.i = 0;
	rc = CssReadNth(&q,pa,pb);
	/* the blobs the read appended to are the parser's own */
	p->sTok = q.sTok;
	p->sStr = q.sStr;
	p->iErr = q.iErr;
	{
		int nIn = nPre + (int)SyBlobLength(&sDec);
		int iBase = p->i;
		p->i = q.i <= nPre ? iBase + q.i : q.i <= nIn ? iIdEnd : iIdEnd + (q.i - nIn);
	}
	SyBlobRelease(&sBuf);
	SyBlobRelease(&sDec);
	return rc;
}
static int CssReadNth(css_sel *p,long *pa,long *pb)
{
	int iSign = 1, bNum = 0, bN = 0, iTok, iDig;
	long iNum = 0;
	CssSkipWs(p);
	{
		int rcEsc = CssReadNthEscaped(p,pa,pb);
		if( rcEsc >= 0 ){
			return rcEsc;
		}
	}
	if( p->i + 3 <= p->n && SyStrnicmp(&p->z[p->i],"odd",3) == 0
		&& !CssIsNameChar(p->i+3 < p->n ? (unsigned char)p->z[p->i+3] : 0) ){
		p->i += 3;
		*pa = 2; *pb = 1;
		return 1;
	}
	if( p->i + 4 <= p->n && SyStrnicmp(&p->z[p->i],"even",4) == 0
		&& !CssIsNameChar(p->i+4 < p->n ? (unsigned char)p->z[p->i+4] : 0) ){
		p->i += 4;
		*pa = 2; *pb = 0;
		return 1;
	}
	iTok = p->i;
	if( CssPeek(p) == '+' || CssPeek(p) == '-' ){
		iSign = CssPeek(p) == '-' ? -1 : 1;
		p->i++;
	}
	iDig = p->i;
	while( p->i < p->n && p->z[p->i] >= '0' && p->z[p->i] <= '9' ){
		bNum = 1;
		p->i++;
	}
	if( bNum ){
		iNum = CssNthNumber(p,iDig,p->i,iSign);
	}
	if( (bNum && CssNthFloatAt(p,p->i)) || (!bNum && CssIsNumStart(p,iTok)) ){
		p->i = iTok;
		return CssFailToken(p);
	}
	if( !bNum && iSign < 0 && !(p->i < p->n && (p->z[p->i] == 'n' || p->z[p->i] == 'N')) ){
		/* a `-` that starts neither a number nor an identifier is a delim
		 * token of its own, and An+B names it */
		p->i = iTok + 1;
		return CssFailNamed(p,CSS_E_TOKEN,"-",1);
	}
	if( p->i < p->n && (p->z[p->i] == 'n' || p->z[p->i] == 'N') ){
		/* the identifier (or a number's unit) must be `n`, `n-` or `n-`
		 * and digits (that last read below); `nx`, `nn`, `2nx` are that
		 * whole token, refused -- an identifier's leading `-` its own */
		int jEnd = p->i + 1;
		while( jEnd < p->n && CssIsNameChar((unsigned char)p->z[jEnd]) ){
			jEnd++;
		}
		if( jEnd > p->i + 1 && p->z[p->i+1] != '-' ){
			if( bNum ){
				p->i = iTok;
				return CssFailToken(p);
			}
			{
				int iId = (iSign < 0 && p->i == iTok + 1) ? iTok : p->i;
				int rcF = CssFailNamed(p,CSS_E_TOKEN,&p->z[iId],jEnd - iId);
				p->i = jEnd;
				return rcF;
			}
		}
	}
	if( p->i < p->n && (p->z[p->i] == 'n' || p->z[p->i] == 'N') ){
		bN = 1;
		p->i++;
	}
	if( !bN ){
		if( !bNum ){
			return CssFailToken(p);
		}
		*pa = 0; *pb = iNum;
		return 1;
	}
	*pa = bNum ? iNum : iSign;
	*pb = 0;
	if( p->i + 1 < p->n && p->z[p->i] == '-' && CssIsNameChar((unsigned char)p->z[p->i+1]) ){
		/* `n-1` is ONE token to the CSS tokenizer -- an identifier (or the
		 * unit of `2n-1`) running over every name character -- and An+B takes
		 * it only when what follows the `-` is all digits. Anything else
		 * (`n-1x`, `2n-1e3`, `n-1-`) is that whole token, refused. */
		/* lexbor_conv_data_to_long: digits until the value would pass
		 * LONG_MAX, and digits left over are a refusal too. */
		int iRun = p->i + 1,bDigits = 1,bStop = 0;
		unsigned long uB = 0;
		while( iRun < p->n && CssIsNameChar((unsigned char)p->z[iRun]) ){
			if( p->z[iRun] < '0' || p->z[iRun] > '9' ){
				bDigits = 0;
			}else if( !bStop ){
				unsigned long uN = (unsigned long)(p->z[iRun] - '0') + uB * 10;
				if( uN > (unsigned long)LONG_MAX ){
					bStop = 1;
				}else{
					uB = uN;
				}
			}
			iRun++;
		}
		if( !bDigits || bStop ){
			SyBlobReset(&p->sTok);
			p->iErr = CSS_E_TOKEN;
			SyBlobAppend(&p->sTok,&p->z[iTok],(sxu32)(iRun - iTok));
			p->i = iRun;
			return 0;
		}
		p->i = iRun;
		*pb = -(long)uB;
		return 1;
	}
	CssSkipWs(p);
	if( CssPeek(p) == '+' || CssPeek(p) == '-' ){
		int iBs = CssPeek(p) == '-' ? -1 : 1, bB = 0, iBDig;
		int iSignAt = p->i,iBTok;
		p->i++;
		CssSkipWs(p);
		/* a sign written against the digits is the number token's own */
		iBTok = p->i == iSignAt + 1 ? iSignAt : p->i;
		iBDig = p->i;
		while( p->i < p->n && p->z[p->i] >= '0' && p->z[p->i] <= '9' ){
			bB = 1;
			p->i++;
		}
		if( (bB && CssNthFloatAt(p,p->i)) || (!bB && CssIsNumStart(p,iBTok)) ){
			p->i = iBTok;
			return CssFailToken(p);
		}
		if( !bB ){
			return CssFailToken(p);
		}
		*pb = CssNthNumber(p,iBDig,p->i,iBs);
	}
	return 1;
}
/*
 * What lexbor does with the rest of an nth-* function once its An+B has been
 * read: nothing. The function's tokens are skipped up to its own `)` --
 * brackets, parentheses, braces and strings nested inside balanced, an escape
 * taking the byte behind it -- and an input that ends first is no refusal.
 */
static void CssSkipToClose(css_sel *p)
{
	char aStack[64];
	int nDepth = 0;
	while( p->i < p->n ){
		int c = (unsigned char)p->z[p->i];
		if( c == '\\' ){
			p->i += 2;
			continue;
		}
		if( c == '"' || c == '\'' ){
			p->i++;
			while( p->i < p->n && (unsigned char)p->z[p->i] != c ){
				if( p->z[p->i] == '\\' ){
					p->i++;
				}
				p->i++;
			}
			p->i++;
			continue;
		}
		if( c == '(' || c == '[' || c == '{' ){
			if( nDepth < (int)sizeof(aStack) ){
				aStack[nDepth] = (char)(c == '(' ? ')' : c == '[' ? ']' : '}');
			}
			nDepth++;
		}else if( nDepth > 0 && nDepth <= (int)sizeof(aStack) && c == aStack[nDepth-1] ){
			nDepth--;
		}else if( nDepth > (int)sizeof(aStack) && (c == ')' || c == ']' || c == '}') ){
			nDepth--;
		}else if( nDepth == 0 && c == ')' ){
			p->i++;
			return;
		}
		p->i++;
	}
	if( p->i > p->n ){
		p->i = p->n;
	}
}
/* The `of S` of :nth-child() and :nth-last-child(), read as lexbor reads it:
 * the identifier `of` (any case) right after the An+B, then a selector list
 * up to the function's `)` -- or to the end of the input, which closes it.
 * Its edges are lexbor's: `of)` is the end-of-file sentence, `of )` and a
 * trailing comma the empty-function one, `of` at the end of the input an
 * unexpected END-OF-FILE. */
static int CssReadNthOf(css_sel *p,css_simple *pOut,const char *zName,int nLen)
{
	/* p->i is already past the `of` */
	if( p->i < p->n && p->z[p->i] == ')' ){
		SyBlobReset(&p->sTok);
		p->iErr = CSS_E_EOFFN;
		return 0;
	}
	CssSkipWs(p);
	if( CssPeek(p) == ')' ){
		goto empty;
	}
	{
		/* a list ending in a comma before the `)` is the empty function too */
		int iSave = p->i;
		if( !CssParseList(p,&pOut->iArg,&pOut->nArg,0) ){
			/* the refusal named the `)` and stepped past it */
			int j = p->i - 1;
			if( p->iErr == CSS_E_TOKEN && SyBlobLength(&p->sTok) == 1
			 && *(const char *)SyBlobData(&p->sTok) == ')' && j >= iSave && p->z[j] == ')' ){
				int k = j - 1;
				while( k >= iSave && (p->z[k] == ' ' || p->z[k] == '\t' || p->z[k] == '\n'
				 || p->z[k] == '\r' || p->z[k] == '\f') ){
					k--;
				}
				if( k >= iSave && p->z[k] == ',' ){
					goto empty;
				}
			}
			return 0;
		}
	}
	CssSkipWs(p);
	if( p->i >= p->n ){
		return 1;
	}
	if( CssPeek(p) != ')' ){
		return CssFailToken(p);
	}
	p->i++;
	return 1;
empty:
	SyBlobReset(&p->sTok);
	SyBlobAppend(&p->sTok,zName,(sxu32)nLen);
	SyBlobAppend(&p->sTok,"()",2);
	p->iErr = CSS_E_EMPTYFN;
	return 0;
}
/*
 * Skip a selector-list item lexbor refused, up to the comma that ends it or
 * the function's `)` -- left unconsumed -- with brackets and strings inside
 * it balanced, as the tokenizer would read them.
 */
static void CssSkipItem(css_sel *p)
{
	char aStack[64];
	int nDepth = 0;
	while( p->i < p->n ){
		int c = (unsigned char)p->z[p->i];
		if( c == '\\' ){
			p->i += 2;
			continue;
		}
		if( c == '"' || c == '\'' ){
			p->i++;
			while( p->i < p->n && (unsigned char)p->z[p->i] != c ){
				if( p->z[p->i] == '\\' ){
					p->i++;
				}
				p->i++;
			}
			p->i++;
			continue;
		}
		if( nDepth == 0 && (c == ',' || c == ')') ){
			return;
		}
		if( c == '(' || c == '[' || c == '{' ){
			if( nDepth < (int)sizeof(aStack) ){
				aStack[nDepth] = (char)(c == '(' ? ')' : c == '[' ? ']' : '}');
			}
			nDepth++;
		}else if( nDepth > 0 && (nDepth > (int)sizeof(aStack) ? (c == ')' || c == ']' || c == '}')
		                                                      : c == aStack[nDepth-1]) ){
			nDepth--;
		}
		p->i++;
	}
	if( p->i > p->n ){
		p->i = p->n;
	}
}
/*
 * The forgiving selector list of :is(), :where() and :has(), as lexbor reads
 * it: an item it cannot read -- a bad token, an unsupported pseudo, an empty
 * one between commas -- is dropped and the rest kept, and only a list with no
 * item left is a refusal, the FIRST item's. The :blank refusal is not one an
 * item can be forgiven: it ends the whole selector. The function's `)` may be
 * missing at the end of the input.
 */
static int CssParseForgiving(css_sel *p,int *piRun,int *pnRun,int bRelative)
{
	SySet sLocal;
	SyBlob sFirst;
	int iFirstErr = CSS_E_OK,rc = 1;
	SySetInit(&sLocal,p->aList.pAllocator,sizeof(int));
	SyBlobInit(&sFirst,p->aList.pAllocator);
	for(;;){
		int iComp,bBad = 0,iItem;
		CssSkipWs(p);
		iItem = p->i;
		if( p->i >= p->n || CssPeek(p) == ',' || CssPeek(p) == ')' ){
			/* an empty item: lexbor names the token it found instead */
			if( iFirstErr == CSS_E_OK ){
				iFirstErr = CSS_E_TOKEN;
				if( p->i >= p->n ){
					SyBlobAppend(&sFirst,"END-OF-FILE",sizeof("END-OF-FILE")-1);
				}else{
					SyBlobAppend(&sFirst,&p->z[p->i],1);
				}
			}
		}else{
			iComp = CssParseComplex(p,bRelative);
			if( iComp >= 0 ){
				CssSkipWs(p);
				if( p->i < p->n && CssPeek(p) != ',' && CssPeek(p) != ')' ){
					CssFailToken(p);
					bBad = 1;
				}else{
					SySetPut(&sLocal,(const void *)&iComp);
				}
			}else{
				bBad = 1;
			}
			if( bBad ){
				if( p->iErr == CSS_E_BLANK ){
					rc = 0;
					break;
				}
				if( iFirstErr == CSS_E_OK ){
					iFirstErr = p->iErr;
					SyBlobAppend(&sFirst,SyBlobData(&p->sTok),SyBlobLength(&p->sTok));
				}
				p->iErr = CSS_E_OK;
				/* the item is skipped whole, from its start: the refusal
				 * may have stopped inside a bracket or a function of it */
				p->i = iItem;
				CssSkipItem(p);
			}
		}
		if( p->i < p->n && CssPeek(p) == ',' ){
			p->i++;
			continue;
		}
		break;
	}
	if( rc && SySetUsed(&sLocal) == 0 ){
		p->iErr = iFirstErr;
		SyBlobReset(&p->sTok);
		SyBlobAppend(&p->sTok,SyBlobData(&sFirst),SyBlobLength(&sFirst));
		rc = 0;
	}
	if( rc ){
		sxu32 k;
		*piRun = (int)SySetUsed(&p->aList);
		*pnRun = (int)SySetUsed(&sLocal);
		for( k = 0 ; k < SySetUsed(&sLocal) ; k++ ){
			SySetPut(&p->aList,(const void *)&((int *)SySetBasePtr(&sLocal))[k]);
		}
		if( p->i < p->n ){
			p->i++;   /* the `)` */
		}
	}
	SyBlobRelease(&sFirst);
	SySetRelease(&sLocal);
	return rc;
}
/*
 * A pseudo-class or pseudo-element, already past its colons. bElem says how
 * many there were, which decides only which "not supported" table the name
 * is looked up in -- a name in neither is an unexpected token either way.
 */
static int CssParsePseudo(css_sel *p,css_simple *pOut,int bElem)
{
	sxu32 iOff;
	int nLen,bFn,iRaw = p->i;   /* the raw start: escapes make the decoded name shorter */
	const char *zName,*zLow;
	char aLow[32];
	if( !CssReadName(p,&iOff,&nLen) ){
		return 0;
	}
	zName = CssStr(p,iOff);
	/* pseudo names are ASCII case-insensitive (lexbor folds them); a refusal
	 * still names them as written */
	{
		int k;
		for( k = 0 ; k < nLen && k < (int)sizeof(aLow) ; k++ ){
			int c = (unsigned char)zName[k];
			aLow[k] = (char)(c >= 'A' && c <= 'Z' ? c | 0x20 : c);
		}
		zLow = nLen <= (int)sizeof(aLow) ? aLow : zName;
	}
	bFn = CssPeek(p) == '(';
	if( bElem ){
		if( !bFn && CssNameIn(azCssNoSupElem,SX_ARRAYSIZE(azCssNoSupElem),zLow,nLen) ){
			return CssFailNamed(p,CSS_E_NOSUP,zName,nLen);
		}
		p->i = iRaw;
		return CssFailToken(p);
	}
	/* lexbor knows each of these in ONE spelling, bare or as a function: the
	 * other spelling is a token it does not expect, named as written
	 * (CssFailToken names a function token with its `(`) */
	if( nLen == 5 && SyMemcmp(zLow,"blank",5) == 0 && !bFn ){
		return CssFailNamed(p,CSS_E_BLANK,zName,nLen);
	}
	if( CssNameIn(azCssNoSup,SX_ARRAYSIZE(azCssNoSup),zLow,nLen) ){
		if( bFn == CssNameIn(azCssNoSupFn,SX_ARRAYSIZE(azCssNoSupFn),zLow,nLen) ){
			return CssFailNamed(p,CSS_E_NOSUP,zName,nLen);
		}
		p->i = iRaw;
		return CssFailToken(p);
	}
	if( !bFn && CssNameIn(azCssNoSupElem,SX_ARRAYSIZE(azCssNoSupElem),zLow,nLen) ){
		/* a pseudo-element written with one colon is the legacy spelling, and
		 * lexbor knows only the four the standard kept there. */
		if( nLen == 6 || nLen == 5 ){
			return CssFailNamed(p,CSS_E_NOSUP,zName,nLen);
		}
		p->i = iRaw;
		return CssFailToken(p);
	}
	if( !bFn ){
		sxu32 k;
		if( CssNameIn(azCssFalse,SX_ARRAYSIZE(azCssFalse),zLow,nLen) ){
			pOut->iKind = CSS_FALSE;
			return 1;
		}
		for( k = 0 ; k < SX_ARRAYSIZE(aCssState) ; k++ ){
			if( (int)SyStrlen(aCssState[k].zName) == nLen
			 && SyMemcmp(aCssState[k].zName,zLow,(sxu32)nLen) == 0 ){
				pOut->iKind = CSS_PSEUDO;
				pOut->iOp = aCssState[k].iOp;
				return 1;
			}
		}
		pOut->iKind = CSS_PSEUDO;
		if( nLen == 4 && SyMemcmp(zLow,"root",4) == 0 ){
			pOut->iOp = CSS_P_ROOT;
		}else if( nLen == 5 && SyMemcmp(zLow,"empty",5) == 0 ){
			pOut->iOp = CSS_P_EMPTY;
		}else if( nLen == 11 && SyMemcmp(zLow,"first-child",11) == 0 ){
			pOut->iOp = CSS_P_NTH_CHILD; pOut->a = 0; pOut->b = 1;
		}else if( nLen == 10 && SyMemcmp(zLow,"last-child",10) == 0 ){
			pOut->iOp = CSS_P_NTH_LAST; pOut->a = 0; pOut->b = 1;
		}else if( nLen == 10 && SyMemcmp(zLow,"only-child",10) == 0 ){
			/* the standard's own definition: first AND last */
			pOut->iOp = CSS_P_NTH_CHILD; pOut->a = 0; pOut->b = 1; pOut->bNoCase = 1;
		}else if( nLen == 13 && SyMemcmp(zLow,"first-of-type",13) == 0 ){
			pOut->iOp = CSS_P_NTH_TYPE; pOut->a = 0; pOut->b = 1;
		}else if( nLen == 12 && SyMemcmp(zLow,"last-of-type",12) == 0 ){
			pOut->iOp = CSS_P_NTH_LTYPE; pOut->a = 0; pOut->b = 1;
		}else if( nLen == 12 && SyMemcmp(zLow,"only-of-type",12) == 0 ){
			pOut->iOp = CSS_P_NTH_TYPE; pOut->a = 0; pOut->b = 1; pOut->bNoCase = 1;
		}else{
			p->i = iRaw;
			return CssFailToken(p);
		}
		return 1;
	}
	/* ...a functional one. */
	pOut->iKind = CSS_PSEUDO;
	if( nLen == 15 && SyMemcmp(zLow,"lexbor-contains",15) == 0 ){
		/* lexbor's own function: one string or identifier, then an optional
		 * `i` flag. php's adapted matcher has no case for it, so it parses
		 * and never matches. An empty argument is lexbor's END token. */
		sxu32 iOff;
		int nVal,q;
		p->i++;                   /* past the `(` */
		CssSkipWs(p);
		q = CssPeek(p);
		if( q == ')' ){
			return CssFailNamed(p,CSS_E_TOKEN,"END",3);
		}
		if( q != '"' && q != '\'' && !CssIsNameStart(p,p->i) ){
			return CssFailToken(p);
		}
		if( !CssReadValue(p,&iOff,&nVal) ){
			return 0;
		}
		CssSkipWs(p);
		if( CssIsNameStart(p,p->i) ){
			int iFlag = p->i;
			sxu32 iFOff;
			int nFlag;
			if( !CssReadName(p,&iFOff,&nFlag) ){
				return 0;
			}
			if( nFlag != 1 || (CssStr(p,iFOff)[0] | 0x20) != 'i' ){
				p->i = iFlag;
				return CssFailToken(p);
			}
			CssSkipWs(p);
		}
		if( CssPeek(p) != ')' ){
			return CssFailToken(p);
		}
		p->i++;
		pOut->iKind = CSS_FALSE;
		return 1;
	}
	if( nLen == 9 && SyMemcmp(zLow,"nth-child",9) == 0 ){
		pOut->iOp = CSS_P_NTH_CHILD;
	}else if( nLen == 14 && SyMemcmp(zLow,"nth-last-child",14) == 0 ){
		pOut->iOp = CSS_P_NTH_LAST;
	}else if( nLen == 11 && SyMemcmp(zLow,"nth-of-type",11) == 0 ){
		pOut->iOp = CSS_P_NTH_TYPE;
	}else if( nLen == 16 && SyMemcmp(zLow,"nth-last-of-type",16) == 0 ){
		pOut->iOp = CSS_P_NTH_LTYPE;
	}else if( nLen == 3 && SyMemcmp(zLow,"not",3) == 0 ){
		pOut->iOp = CSS_P_NOT;
	}else if( nLen == 2 && SyMemcmp(zLow,"is",2) == 0 ){
		pOut->iOp = CSS_P_IS;
	}else if( nLen == 5 && SyMemcmp(zLow,"where",5) == 0 ){
		pOut->iOp = CSS_P_IS;
	}else if( nLen == 3 && SyMemcmp(zLow,"has",3) == 0 ){
		pOut->iOp = CSS_P_HAS;
	}else{
		p->i = iRaw;
		return CssFailToken(p);
	}
	p->i++;                       /* past the `(` */
	CssSkipWs(p);
	if( pOut->iOp <= CSS_P_NTH_LTYPE && p->i >= p->n ){
		SyBlobReset(&p->sTok);
		p->iErr = CSS_E_EOFFN;
		return 0;
	}
	if( CssPeek(p) == ')' ){
		/* php names the function WITH its parentheses in this one sentence */
		SyBlobReset(&p->sTok);
		SyBlobAppend(&p->sTok,zName,(sxu32)nLen);
		SyBlobAppend(&p->sTok,"()",2);
		p->iErr = CSS_E_EMPTYFN;
		return 0;
	}
	if( pOut->iOp <= CSS_P_NTH_LTYPE ){
		if( !CssReadNth(p,&pOut->a,&pOut->b) ){
			/* An+B that runs into the end of the input is lexbor's
			 * end-of-file sentence, not an unexpected token */
			if( p->iErr == CSS_E_TOKEN && p->i >= p->n
			 && SyBlobLength(&p->sTok) == sizeof("END-OF-FILE")-1
			 && SyMemcmp(SyBlobData(&p->sTok),"END-OF-FILE",sizeof("END-OF-FILE")-1) == 0 ){
				SyBlobReset(&p->sTok);
				p->iErr = CSS_E_EOFFN;
			}else if( p->iErr == CSS_E_TOKEN && SyBlobLength(&p->sTok) == 1
			 && *(const char *)SyBlobData(&p->sTok) == ')' ){
				/* ...and one that runs into the function's `)` is lexbor's
				 * empty function */
				SyBlobReset(&p->sTok);
				SyBlobAppend(&p->sTok,zName,(sxu32)nLen);
				SyBlobAppend(&p->sTok,"()",2);
				p->iErr = CSS_E_EMPTYFN;
			}
			return 0;
		}
		CssSkipWs(p);
		if( (pOut->iOp == CSS_P_NTH_CHILD || pOut->iOp == CSS_P_NTH_LAST)
		 && CssIsNameStart(p,p->i) ){
			/* the identifier `of`, any case, escapes decoded -- and not the
			 * function token `of(` */
			SyBlob sId;
			int iSave = p->i,bOf;
			SyBlobInit(&sId,p->aList.pAllocator);
			CssDecodeIdent(p,&sId);
			bOf = SyBlobLength(&sId) == 2
				&& (((const char *)SyBlobData(&sId))[0] | 0x20) == 'o'
				&& (((const char *)SyBlobData(&sId))[1] | 0x20) == 'f'
				&& !(p->i < p->n && p->z[p->i] == '(');
			SyBlobRelease(&sId);
			if( bOf ){
				return CssReadNthOf(p,pOut,zName,nLen);
			}
			p->i = iSave;
		}
		CssSkipToClose(p);
		return 1;
	}else if( pOut->iOp != CSS_P_NOT ){
		return CssParseForgiving(p,&pOut->iArg,&pOut->nArg,pOut->iOp == CSS_P_HAS);
	}else{
		/* :not() forgives nothing, but its `)` may be missing at the end of
		 * the input, and a list ending in a comma is the empty function */
		int iSave = p->i;
		if( !CssParseList(p,&pOut->iArg,&pOut->nArg,0) ){
			int j = p->i - 1;
			if( p->iErr == CSS_E_TOKEN && SyBlobLength(&p->sTok) == 1
			 && *(const char *)SyBlobData(&p->sTok) == ')' && j >= iSave && p->z[j] == ')' ){
				int k = j - 1;
				while( k >= iSave && (p->z[k] == ' ' || p->z[k] == '\t' || p->z[k] == '\n'
				 || p->z[k] == '\r' || p->z[k] == '\f') ){
					k--;
				}
				if( k >= iSave && p->z[k] == ',' ){
					SyBlobReset(&p->sTok);
					SyBlobAppend(&p->sTok,zName,(sxu32)nLen);
					SyBlobAppend(&p->sTok,"()",2);
					p->iErr = CSS_E_EMPTYFN;
				}
			}
			return 0;
		}
	}
	CssSkipWs(p);
	if( p->i >= p->n ){
		return 1;
	}
	if( CssPeek(p) != ')' ){
		return CssFailToken(p);
	}
	p->i++;
	return 1;
}
/*
 * One compound selector -- everything between two combinators. Answers the
 * index of the compound it built, or -1 on a refusal; the caller has already
 * settled the combinator, so an empty compound here is a syntax error and
 * not a universal selector.
 */
static int CssParseCompound(css_sel *p,int iComb,int iLeft)
{
	css_compound sComp;
	int iPrev = -1, nSeen = 0;
	sComp.iFirst = -1;
	sComp.iComb = iComb;
	sComp.iLeft = iLeft;
	for(;;){
		css_simple sS;
		int c = CssPeek(p), iThis;
		SyZero(&sS,sizeof(sS));
		sS.iArg = -1;
		sS.iNext = -1;
		if( c == '*' || c == '|' || CssIsNameStart(p,p->i) ){
			/*
			 * A type selector, with lexbor's reading of a namespace prefix: no
			 * `@namespace` can bind one, and lexbor then ignores it -- `ns|c`,
			 * `|c` and `*|c` are the type `c` in any namespace, `ns|*` and
			 * `*|*` any element. What follows the `|` must be a name or `*`,
			 * or that token is the refusal. A `|name` may also come later in
			 * the compound (`.x|c`, `a|c|d`): one more type the element must
			 * have.
			 */
			int bPrefix = 0;
			if( nSeen > 0 && c != '|' ){
				/* `**` and `p.*`: the type half of a compound is its head, so a
				 * second one is not a selector at all */
				CssFailToken(p);
				return -1;
			}
			if( c == '|' ){
				bPrefix = 1;
				p->i++;
			}else if( c == '*' ){
				p->i++;
				if( CssPeek(p) == '|' && !(p->i + 1 < p->n && p->z[p->i+1] == '=') ){
					bPrefix = 1;
					p->i++;
				}else{
					sS.iKind = CSS_ANY;
				}
			}else{
				if( !CssReadName(p,&sS.iName,&sS.nName) ){
					return -1;
				}
				sS.iKind = CSS_TYPE;
				if( CssPeek(p) == '|' && !(p->i + 1 < p->n && p->z[p->i+1] == '=') ){
					bPrefix = 1;
					p->i++;
				}
			}
			if( bPrefix ){
				if( CssPeek(p) == '*' ){
					p->i++;
					sS.iKind = CSS_ANY;
				}else if( CssIsNameStart(p,p->i) ){
					if( !CssReadName(p,&sS.iName,&sS.nName) ){
						return -1;
					}
					sS.iKind = CSS_TYPE;
				}else{
					CssFailToken(p);
					return -1;
				}
			}
		}else if( c == '#' ){
			p->i++;
			if( !CssIsNameStart(p,p->i)
			 && !(p->i < p->n && (CssIsNameChar((unsigned char)p->z[p->i]) || p->z[p->i] == '\\')) ){
				p->i--;
				CssFailToken(p);
				return -1;
			}
			{
				/* a HASH token is `#` and name characters, a digit or a `-`
				 * first included (`#1x`): lexbor takes it as the id it names */
				sxu32 iOff = SyBlobLength(&p->sStr);
				CssDecodeIdent(p,&p->sStr);
				sS.iName = iOff;
				sS.nName = (int)(SyBlobLength(&p->sStr) - iOff);
			}
			sS.iKind = CSS_ID;
		}else if( c == '.' ){
			p->i++;
			if( p->i < p->n && p->z[p->i] >= '0' && p->z[p->i] <= '9' ){
				/* `.1x` is ONE token to the CSS tokenizer, a dimension, and the
				 * refusal names it whole (`0.1x`) */
				p->i--;
				CssFailToken(p);
				return -1;
			}
			if( CssIsNumStart(p,p->i) ){
				/* `.-1`: the `.` stands alone, and the number after it is the
				 * token that was not a class name */
				CssFailToken(p);
				return -1;
			}
			if( !CssIsNameStart(p,p->i) ){
				/*
				 * A `.` with no identifier behind it is where lexbor stops
				 * naming the byte it is looking at. Swept over thirteen
				 * malformed selectors, it names only the two tokens that
				 * DELIMIT a complex selector -- a `,` and a `*` -- and reports
				 * END-OF-FILE for everything else, `#`, `[`, `>`, a space and a
				 * second `.` alike. It is reading the recovery, not the fault.
				 */
				if( CssPeek(p) != ',' && CssPeek(p) != '*' ){
					p->i = p->n;
				}
				CssFailToken(p);
				return -1;
			}
			if( !CssReadName(p,&sS.iName,&sS.nName) ){
				return -1;
			}
			sS.iKind = CSS_CLASS;
		}else if( c == '[' ){
			p->i++;
			CssSkipWs(p);
			/* A namespace prefix lexbor reads and then never matches: `[ns|k]`
			 * and `[|k]` select nothing, and `[*|k]` is refused at its `*`.
			 * The `|` belongs to the name only when it touches it -- `[a |k]`
			 * is the start of a `|=` operator. */
			if( CssPeek(p) == '|' && !(p->i + 1 < p->n && p->z[p->i+1] == '=') ){
				p->i++;
				sS.bNoMatch = 1;
				if( !CssIsNameStart(p,p->i) ){
					CssFailToken(p);
					return -1;
				}
			}
			if( !CssReadName(p,&sS.iName,&sS.nName) ){
				return -1;
			}
			if( !sS.bNoMatch && CssPeek(p) == '|' && !(p->i + 1 < p->n && p->z[p->i+1] == '=') ){
				p->i++;
				sS.bNoMatch = 1;
				if( !CssIsNameStart(p,p->i) ){
					CssFailToken(p);
					return -1;
				}
				if( !CssReadName(p,&sS.iName,&sS.nName) ){
					return -1;
				}
			}
			CssSkipWs(p);
			sS.iKind = CSS_ATTR;
			sS.iOp = CSS_A_HAS;
			c = CssPeek(p);
			if( c == ']' ){
				p->i++;
			}else{
				if( c == '~' ){
					sS.iOp = CSS_A_INC;
				}else if( c == '|' ){
					sS.iOp = CSS_A_DASH;
				}else if( c == '^' ){
					sS.iOp = CSS_A_PRE;
				}else if( c == '$' ){
					sS.iOp = CSS_A_SUF;
				}else if( c == '*' ){
					sS.iOp = CSS_A_SUB;
				}else if( c == '=' ){
					sS.iOp = CSS_A_EQ;
				}else{
					CssFailToken(p);
					return -1;
				}
				if( sS.iOp != CSS_A_EQ ){
					p->i++;
					if( CssPeek(p) != '=' ){
						CssFailToken(p);
						return -1;
					}
				}
				p->i++;
				CssSkipWs(p);
				if( !CssReadValue(p,&sS.iVal,&sS.nVal) ){
					return -1;
				}
				CssSkipWs(p);
				c = CssPeek(p);
				if( c == 'i' || c == 'I' || c == 's' || c == 'S' ){
					sS.bNoCase = (c == 'i' || c == 'I');
					p->i++;
					CssSkipWs(p);
				}
				if( CssPeek(p) != ']' ){
					CssFailToken(p);
					return -1;
				}
				p->i++;
			}
		}else if( c == ':' ){
			int bElem = 0;
			p->i++;
			if( CssPeek(p) == ':' ){
				p->i++;
				bElem = 1;
			}
			{
				/* No name after the colon: lexbor reads the recovery, as after a
				 * `.` -- a `.`, `#`, `[`, `|`, a space or a combinator is END-OF-FILE,
				 * a quoted string is named whole, anything else as itself */
				int cn = CssPeek(p);
				if( cn == '.' && !CssIsNumStart(p,p->i) ){
					p->i = p->n;
					CssFailToken(p);
					return -1;
				}
				if( cn == '#' || cn == '[' || cn == '>' || cn == '+' || cn == '~' || cn == '|'
				 || (cn >= 0 && CssIsWs(cn)) ){
					if( !(cn == '+' && CssIsNumStart(p,p->i)) ){
						p->i = p->n;
						CssFailToken(p);
						return -1;
					}
				}
				if( cn == '"' || cn == '\'' ){
					int j = p->i + 1;
					while( j < p->n && p->z[j] != cn ){
						j += (p->z[j] == '\\' && j + 1 < p->n) ? 2 : 1;
					}
					CssFailNamed(p,CSS_E_TOKEN,&p->z[p->i],(j < p->n ? j + 1 : j) - p->i);
					return -1;
				}
			}
			if( !CssParsePseudo(p,&sS,bElem) ){
				return -1;
			}
		}else{
			break;
		}
		iThis = (int)SySetUsed(&p->aSimple);
		if( SySetPut(&p->aSimple,(const void *)&sS) != SXRET_OK ){
			return -1;
		}
		if( iPrev < 0 ){
			sComp.iFirst = iThis;
		}else{
			CssSimpleAt(p,iPrev)->iNext = iThis;
		}
		iPrev = iThis;
		nSeen++;
	}
	if( nSeen == 0 ){
		CssFailToken(p);
		return -1;
	}
	{
		int iComp = (int)SySetUsed(&p->aComp);
		if( SySetPut(&p->aComp,(const void *)&sComp) != SXRET_OK ){
			return -1;
		}
		return iComp;
	}
}
/* One complex selector: compounds left to right, answering the RIGHTMOST,
 * from which the matcher walks back. */
static int CssParseComplex(css_sel *p,int bRelative)
{
	int iComb = CSS_C_NONE, iLeft = -1, iComp;
	CssSkipWs(p);
	if( bRelative ){
		int c = CssPeek(p);
		if( c == '>' || c == '+' || c == '~' ){
			iComb = c == '>' ? CSS_C_CHILD : (c == '+' ? CSS_C_ADJ : CSS_C_SIB);
			p->i++;
			CssSkipWs(p);
		}else{
			iComb = CSS_C_DESC;
		}
	}
	for(;;){
		int bWs;
		iComp = CssParseCompound(p,iComb,iLeft);
		if( iComp < 0 ){
			return -1;
		}
		iLeft = iComp;
		bWs = p->i < p->n && CssIsWs(p->z[p->i]);
		CssSkipWs(p);
		{
			int c = CssPeek(p);
			if( c == '>' || c == '+' || c == '~' ){
				iComb = c == '>' ? CSS_C_CHILD : (c == '+' ? CSS_C_ADJ : CSS_C_SIB);
				p->i++;
				CssSkipWs(p);
				continue;
			}
			if( bWs && c != -1 && c != ',' && c != ')' ){
				iComb = CSS_C_DESC;
				continue;
			}
		}
		break;
	}
	return iComp;
}
/*
 * A comma-separated selector list. The run is copied into aList in one go,
 * because a nested `:not()` parsed on the way appends its OWN run first and
 * a run has to stay contiguous.
 */
static int CssParseList(css_sel *p,int *piRun,int *pnRun,int bRelative)
{
	SySet sLocal;
	int rc = 1;
	SySetInit(&sLocal,p->aList.pAllocator,sizeof(int));
	for(;;){
		int iComp = CssParseComplex(p,bRelative);
		if( iComp < 0 ){
			rc = 0;
			break;
		}
		SySetPut(&sLocal,(const void *)&iComp);
		CssSkipWs(p);
		if( CssPeek(p) != ',' ){
			break;
		}
		p->i++;
		CssSkipWs(p);
	}
	if( rc ){
		sxu32 k;
		*piRun = (int)SySetUsed(&p->aList);
		*pnRun = (int)SySetUsed(&sLocal);
		for( k = 0 ; k < SySetUsed(&sLocal) ; k++ ){
			SySetPut(&p->aList,(const void *)&((int *)SySetBasePtr(&sLocal))[k]);
		}
	}
	SySetRelease(&sLocal);
	return rc;
}
static void CssRelease(css_sel *p)
{
	SySetRelease(&p->aSimple);
	SySetRelease(&p->aComp);
	SySetRelease(&p->aList);
	SyBlobRelease(&p->sStr);
	SyBlobRelease(&p->sTok);
}
static int CssParse(css_sel *p,SyMemBackend *pAlloc,const char *z,int n)
{
	SyZero(p,sizeof(*p));
	p->z = z;
	p->n = n;
	SySetInit(&p->aSimple,pAlloc,sizeof(css_simple));
	SySetInit(&p->aComp,pAlloc,sizeof(css_compound));
	SySetInit(&p->aList,pAlloc,sizeof(int));
	SyBlobInit(&p->sStr,pAlloc);
	SyBlobInit(&p->sTok,pAlloc);
	if( !CssParseList(p,&p->iTop,&p->nTop,0) ){
		return 0;
	}
	CssSkipWs(p);
	if( p->i < p->n ){
		return CssFailToken(p);
	}
	return 1;
}

/* ----- the matcher ----- */

static int CssMatchComplex(css_sel *p,int iComp,xmlNodePtr pEl,xmlNodePtr pAnchor);

static int CssMatchList(css_sel *p,int iRun,int nRun,xmlNodePtr pEl,xmlNodePtr pAnchor)
{
	int k;
	for( k = 0 ; k < nRun ; k++ ){
		if( CssMatchComplex(p,CssListAt(p,iRun+k),pEl,pAnchor) ){
			return 1;
		}
	}
	return 0;
}
static xmlNodePtr CssPrevElem(xmlNodePtr pEl)
{
	xmlNodePtr pCur = pEl ? pEl->prev : 0;
	while( pCur && pCur->type != XML_ELEMENT_NODE ){
		pCur = pCur->prev;
	}
	return pCur;
}
static xmlNodePtr CssNextElem(xmlNodePtr pEl)
{
	xmlNodePtr pCur = pEl ? pEl->next : 0;
	while( pCur && pCur->type != XML_ELEMENT_NODE ){
		pCur = pCur->next;
	}
	return pCur;
}
/* Same element TYPE, which for an of-type question is the local name and the
 * namespace together -- two `p` in different namespaces are two types. */
static int CssSameType(xmlNodePtr pA,xmlNodePtr pB)
{
	const xmlChar *zA = pA->ns ? pA->ns->href : 0;
	const xmlChar *zB = pB->ns ? pB->ns->href : 0;
	if( !xmlStrEqual(pA->name,pB->name) ){
		return 0;
	}
	return (zA == 0 && zB == 0) || (zA && zB && xmlStrEqual(zA,zB));
}
/* ...and the same count among the siblings an `of S` list matches. */
static int CssMatchList(css_sel *p,int iRun,int nRun,xmlNodePtr pEl,xmlNodePtr pAnchor);
static int CssIndexOfList(css_sel *p,css_simple *pS,xmlNodePtr pEl,int bFromEnd,xmlNodePtr pAnchor)
{
	xmlNodePtr pCur;
	int iIdx = 1;
	if( pEl->parent == 0 ){
		return 0;
	}
	pCur = bFromEnd ? CssNextElem(pEl) : CssPrevElem(pEl);
	while( pCur ){
		if( CssMatchList(p,pS->iArg,pS->nArg,pCur,pAnchor) ){
			iIdx++;
		}
		pCur = bFromEnd ? CssNextElem(pCur) : CssPrevElem(pCur);
	}
	return iIdx;
}
/* The 1-based index among the siblings the question counts, from whichever
 * end it counts from. Answers 0 when there is no parent to count within. */
static int CssIndexOf(xmlNodePtr pEl,int bFromEnd,int bOfType)
{
	xmlNodePtr pCur;
	int iIdx = 1;
	if( pEl->parent == 0 ){
		return 0;
	}
	pCur = bFromEnd ? CssNextElem(pEl) : CssPrevElem(pEl);
	while( pCur ){
		if( !bOfType || CssSameType(pCur,pEl) ){
			iIdx++;
		}
		pCur = bFromEnd ? CssNextElem(pCur) : CssPrevElem(pCur);
	}
	return iIdx;
}
/* `an+b` holds for an index when some n >= 0 lands on it -- asked the way
 * lexbor asks it (lxb_selectors_anb_calc), in doubles, which is what keeps a
 * clamped LONG_MAX coefficient from overflowing anything. */
static int CssNthHolds(long a,long b,int iIdx)
{
	double num;
	if( iIdx <= 0 ){
		return 0;
	}
	if( a == 0 ){
		return b >= 0 && b == (long)iIdx;
	}
	num = ((double)iIdx - (double)b) / (double)a;
	return num >= 0.0 && (num - trunc(num)) == 0.0;
}
/* An element's attribute by the selector's name. A plain name is the
 * no-prefix attribute (`x:id` is not `[id]`); `*|name` takes any. */
/* lexbor lowercases a type or attribute name before it compares one against
 * an HTML element of an HTML document; everywhere else the name is exact. */
static int CssFoldsNames(xmlNodePtr pEl)
{
	return pEl->doc != 0 && pEl->doc->type == XML_HTML_DOCUMENT_NODE && DomNodeIsHtmlNs(pEl);
}
static int CssNameEq(const xmlChar *zHave,const char *zWant,int nWant,int bFold)
{
	int k;
	if( !bFold ){
		return DomLenEq(zHave,zWant,nWant);
	}
	if( zHave == 0 ){
		return 0;
	}
	for( k = 0 ; k < nWant ; k++ ){
		int c = (unsigned char)zWant[k];
		if( c >= 'A' && c <= 'Z' ){
			c |= 0x20;
		}
		if( zHave[k] != (xmlChar)c ){
			return 0;
		}
	}
	return zHave[nWant] == 0;
}
/*
 * The form and link states, as php's adapted lexbor matcher reads them. The
 * attribute lookup is its own: an HTML element of an HTML document takes the
 * first attribute whose name matches ASCII case-insensitively, anything else
 * libxml's xmlHasProp() -- which answers a DTD ATTLIST default too, so a
 * declared default counts as present -- and a hit in a namespace is no hit at
 * all. Values are read with entity references resolved. Element names compare
 * exactly (php's HTML names are lowercase).
 */
static int CssFormAttr(xmlNodePtr pEl,const char *zName,xmlChar **pzVal)
{
	xmlAttrPtr pAttr = 0;
	if( pzVal ){
		*pzVal = 0;
	}
	if( DomNodeIsHtmlNs(pEl) && pEl->doc && pEl->doc->type == XML_HTML_DOCUMENT_NODE ){
		for( pAttr = pEl->properties ; pAttr ; pAttr = pAttr->next ){
			if( pAttr->name && SyStrnicmp((const char *)pAttr->name,zName,
				(sxu32)SyStrlen(zName)) == 0 && pAttr->name[SyStrlen(zName)] == 0 ){
				break;
			}
		}
	}else{
		pAttr = xmlHasProp(pEl,(const xmlChar *)zName);
	}
	if( pAttr == 0 ){
		return 0;
	}
	if( pAttr->type == XML_ATTRIBUTE_DECL ){
		if( pzVal ){
			const xmlChar *zDef = ((xmlAttributePtr)pAttr)->defaultValue;
			*pzVal = xmlStrdup(zDef ? zDef : (const xmlChar *)"");
		}
		return 1;
	}
	if( pAttr->ns != 0 ){
		return 0;
	}
	if( pzVal ){
		*pzVal = xmlNodeListGetString(pEl->doc,pAttr->children,1);
		if( *pzVal == 0 ){
			*pzVal = xmlStrdup((const xmlChar *)"");
		}
	}
	return 1;
}
static int CssHtmlName(xmlNodePtr pEl,const char *zName)
{
	return DomNodeIsHtmlNs(pEl) && xmlStrEqual(pEl->name,(const xmlChar *)zName);
}
static int CssDisabled(xmlNodePtr pEl)
{
	if( !DomNodeIsHtmlNs(pEl) ){
		return 0;
	}
	if( CssFormAttr(pEl,"disabled",0)
	 && (CssHtmlName(pEl,"button") || CssHtmlName(pEl,"input") || CssHtmlName(pEl,"select")
	  || CssHtmlName(pEl,"textarea") || CssHtmlName(pEl,"optgroup") || CssHtmlName(pEl,"fieldset")) ){
		return 1;
	}
	if( CssHtmlName(pEl,"fieldset") ){
		/* A fieldset inside a disabled one is disabled too -- unless it sits in
		 * that ancestor's FIRST legend. */
		xmlNodePtr pUp;
		for( pUp = pEl->parent ; pUp && pUp->type == XML_ELEMENT_NODE ; pUp = pUp->parent ){
			if( CssHtmlName(pUp,"fieldset") && CssFormAttr(pUp,"disabled",0) ){
				xmlNodePtr pKid,pIn;
				for( pKid = pUp->children ; pKid ; pKid = pKid->next ){
					if( pKid->type == XML_ELEMENT_NODE && CssHtmlName(pKid,"legend") ){
						for( pIn = pEl ; pIn ; pIn = pIn->parent ){
							if( pIn == pKid ){
								return 0;
							}
						}
						return 1;
					}
				}
			}
		}
	}
	return 0;
}
static int CssReadWrite(xmlNodePtr pEl)
{
	xmlChar *zVal;
	int bRw;
	if( !DomNodeIsHtmlNs(pEl) ){
		return 0;
	}
	if( CssHtmlName(pEl,"input") || CssHtmlName(pEl,"textarea") ){
		return !CssFormAttr(pEl,"readonly",0) && !CssFormAttr(pEl,"disabled",0);
	}
	if( !CssFormAttr(pEl,"contenteditable",&zVal) ){
		return 0;
	}
	bRw = !xmlStrEqual(zVal,(const xmlChar *)"false");
	xmlFree(zVal);
	return bRw;
}
static int CssFormState(xmlNodePtr pEl,int iOp)
{
	switch( iOp ){
		case CSS_P_LINK:
			return (CssHtmlName(pEl,"a") || CssHtmlName(pEl,"area")) && CssFormAttr(pEl,"href",0);
		case CSS_P_CHECKED:
			if( CssHtmlName(pEl,"input") ){
				xmlChar *zType;
				int bOk = 0;
				if( !CssFormAttr(pEl,"type",&zType) ){
					return 0;
				}
				if( xmlStrcasecmp(zType,(const xmlChar *)"checkbox") == 0
				 || xmlStrcasecmp(zType,(const xmlChar *)"radio") == 0 ){
					bOk = CssFormAttr(pEl,"checked",0);
				}
				xmlFree(zType);
				return bOk;
			}
			return CssHtmlName(pEl,"option") && CssFormAttr(pEl,"selected",0);
		case CSS_P_DISABLED:
			return CssDisabled(pEl);
		case CSS_P_ENABLED:
			return !CssDisabled(pEl);
		case CSS_P_REQUIRED:
		case CSS_P_OPTIONAL:
			if( CssHtmlName(pEl,"input") || CssHtmlName(pEl,"select") || CssHtmlName(pEl,"textarea") ){
				int bReq = CssFormAttr(pEl,"required",0);
				return iOp == CSS_P_REQUIRED ? bReq : !bReq;
			}
			return 0;
		case CSS_P_READWRITE:
			return CssReadWrite(pEl);
		case CSS_P_READONLY:
			return !CssReadWrite(pEl);
		case CSS_P_PLACEHOLD:
			return (CssHtmlName(pEl,"input") || CssHtmlName(pEl,"textarea"))
				&& CssFormAttr(pEl,"placeholder",0);
		default:
			break;
	}
	return 0;
}
static xmlChar * CssAttrValue(xmlNodePtr pEl,const char *zName,int nName,int bAnyNs)
{
	xmlAttrPtr pAttr;
	int bFold = CssFoldsNames(pEl);
	for( pAttr = pEl->properties ; pAttr ; pAttr = pAttr->next ){
		if( !bAnyNs && pAttr->ns != 0 ){
			continue;
		}
		if( CssNameEq(pAttr->name,zName,nName,bFold) ){
			return xmlNodeListGetString(pEl->doc,pAttr->children,1);
		}
	}
	return 0;
}
static int CssByteEq(const char *zA,int nA,const char *zB,int nB,int bNoCase)
{
	if( nA != nB ){
		return 0;
	}
	return bNoCase ? SyStrnicmp(zA,zB,(sxu32)nA) == 0
		: SyMemcmp(zA,zB,(sxu32)nA) == 0;
}
static int CssAttrHolds(int iOp,const char *zHave,int nHave,const char *zWant,int nWant,int bNoCase)
{
	switch( iOp ){
		case CSS_A_HAS:
			return 1;
		case CSS_A_EQ:
			return CssByteEq(zHave,nHave,zWant,nWant,bNoCase);
		case CSS_A_INC: {
			/* the empty token matches nothing, as the whitespace set does */
			int iOff = 0, nTok;
			const char *zTok;
			if( nWant == 0 ){
				return 0;
			}
			while( DomTokNext(zHave,nHave,&iOff,&zTok,&nTok) ){
				if( CssByteEq(zTok,nTok,zWant,nWant,bNoCase) ){
					return 1;
				}
			}
			return 0;
		}
		case CSS_A_DASH:
			if( nWant == 0 ){
				return 0;
			}
			if( CssByteEq(zHave,nHave,zWant,nWant,bNoCase) ){
				return 1;
			}
			return nHave > nWant && zHave[nWant] == '-'
				&& CssByteEq(zHave,nWant,zWant,nWant,bNoCase);
		case CSS_A_PRE:
			return nWant > 0 && nHave >= nWant
				&& CssByteEq(zHave,nWant,zWant,nWant,bNoCase);
		case CSS_A_SUF:
			return nWant > 0 && nHave >= nWant
				&& CssByteEq(zHave+nHave-nWant,nWant,zWant,nWant,bNoCase);
		case CSS_A_SUB: {
			int i;
			if( nWant == 0 ){
				return 0;
			}
			for( i = 0 ; i + nWant <= nHave ; i++ ){
				if( CssByteEq(zHave+i,nWant,zWant,nWant,bNoCase) ){
					return 1;
				}
			}
			return 0;
		}
		default:
			return 0;
	}
}
/* `:empty` is the standard's: no child element and no non-empty text. A
 * comment or a PI leaves an element empty; a single space does not. */
static int CssIsEmpty(xmlNodePtr pEl)
{
	xmlNodePtr pCur;
	for( pCur = pEl->children ; pCur ; pCur = pCur->next ){
		if( pCur->type == XML_ELEMENT_NODE ){
			return 0;
		}
		if( (pCur->type == XML_TEXT_NODE || pCur->type == XML_CDATA_SECTION_NODE)
			&& pCur->content && pCur->content[0] ){
			return 0;
		}
	}
	return 1;
}
static int CssMatchHas(css_sel *p,css_simple *pS,xmlNodePtr pEl)
{
	int k;
	for( k = 0 ; k < pS->nArg ; k++ ){
		int iComp = CssListAt(p,pS->iArg + k);
		int iLead = CssCompAt(p,iComp)->iComb;
		xmlNodePtr pCur;
		/* the LEADING combinator is the leftmost compound's, so it is read off
		 * the head of the chain rather than off the one we start matching at */
		{
			int iHead = iComp;
			while( CssCompAt(p,iHead)->iLeft >= 0 ){
				iHead = CssCompAt(p,iHead)->iLeft;
			}
			iLead = CssCompAt(p,iHead)->iComb;
		}
		if( iLead == CSS_C_ADJ || iLead == CSS_C_SIB ){
			for( pCur = CssNextElem(pEl) ; pCur ; pCur = CssNextElem(pCur) ){
				if( CssMatchComplex(p,iComp,pCur,pEl) ){
					return 1;
				}
			}
			continue;
		}
		for( pCur = DomWalkNext(pEl,pEl) ; pCur ; pCur = DomWalkNext(pCur,pEl) ){
			if( pCur->type == XML_ELEMENT_NODE && CssMatchComplex(p,iComp,pCur,pEl) ){
				return 1;
			}
		}
	}
	return 0;
}
static int CssMatchSimple(css_sel *p,int iSimple,xmlNodePtr pEl,xmlNodePtr pAnchor)
{
	css_simple *pS = CssSimpleAt(p,iSimple);
	switch( pS->iKind ){
		case CSS_ANY:
			return 1;
		case CSS_TRUE:
			return 1;
		case CSS_FALSE:
			return 0;
		case CSS_TYPE:
			return CssNameEq(pEl->name,CssStr(p,pS->iName),pS->nName,CssFoldsNames(pEl));
		case CSS_ID: {
			xmlChar *zVal = CssAttrValue(pEl,"id",2,0);
			int bOk = zVal && CssByteEq((const char *)zVal,(int)SyStrlen((const char *)zVal),
				CssStr(p,pS->iName),pS->nName,0);
			if( zVal ){
				xmlFree(zVal);
			}
			return bOk;
		}
		case CSS_CLASS: {
			xmlChar *zVal = xmlGetNoNsProp(pEl,(const xmlChar *)"class");
			int bOk = zVal && DomTokHas((const char *)zVal,(int)SyStrlen((const char *)zVal),
				CssStr(p,pS->iName),pS->nName);
			if( zVal ){
				xmlFree(zVal);
			}
			return bOk;
		}
		case CSS_ATTR: {
			xmlChar *zVal;
			int bOk;
			if( pS->bNoMatch ){
				return 0;
			}
			zVal = CssAttrValue(pEl,CssStr(p,pS->iName),pS->nName,pS->bAnyNs);
			if( zVal == 0 ){
				return 0;
			}
			bOk = CssAttrHolds(pS->iOp,(const char *)zVal,(int)SyStrlen((const char *)zVal),
				pS->nVal ? CssStr(p,pS->iVal) : "",pS->nVal,pS->bNoCase);
			xmlFree(zVal);
			return bOk;
		}
		default:
			break;
	}
	if( pS->iOp >= CSS_P_LINK && pS->iOp <= CSS_P_PLACEHOLD ){
		return CssFormState(pEl,pS->iOp);
	}
	switch( pS->iOp ){
		case CSS_P_ROOT:
			/* php's own test: a parent that is a document of either kind (a
			 * Dom\\HTMLDocument's node is the HTML document type) or a
			 * document FRAGMENT */
			return pEl->parent != 0 && (pEl->parent->type == XML_DOCUMENT_NODE
				|| pEl->parent->type == XML_HTML_DOCUMENT_NODE
				|| pEl->parent->type == XML_DOCUMENT_FRAG_NODE);
		case CSS_P_EMPTY:
			return CssIsEmpty(pEl);
		case CSS_P_NTH_CHILD:
		case CSS_P_NTH_LAST:
		case CSS_P_NTH_TYPE:
		case CSS_P_NTH_LTYPE: {
			int bEnd = pS->iOp == CSS_P_NTH_LAST || pS->iOp == CSS_P_NTH_LTYPE;
			int bType = pS->iOp == CSS_P_NTH_TYPE || pS->iOp == CSS_P_NTH_LTYPE;
			if( pS->iArg >= 0 ){
				/* `of S`: the element is one of S, counted among S */
				return CssMatchList(p,pS->iArg,pS->nArg,pEl,pAnchor)
					&& CssNthHolds(pS->a,pS->b,CssIndexOfList(p,pS,pEl,bEnd,pAnchor));
			}
			if( !CssNthHolds(pS->a,pS->b,CssIndexOf(pEl,bEnd,bType)) ){
				return 0;
			}
			/* bNoCase carries the `only-` half here: the same question asked
			 * again from the other end */
			if( pS->bNoCase && !CssNthHolds(pS->a,pS->b,CssIndexOf(pEl,!bEnd,bType)) ){
				return 0;
			}
			return 1;
		}
		case CSS_P_NOT:
			return !CssMatchList(p,pS->iArg,pS->nArg,pEl,pAnchor);
		case CSS_P_IS:
			return CssMatchList(p,pS->iArg,pS->nArg,pEl,pAnchor);
		case CSS_P_HAS:
			return CssMatchHas(p,pS,pEl);
		default:
			return 0;
	}
}
static int CssMatchCompound(css_sel *p,int iComp,xmlNodePtr pEl,xmlNodePtr pAnchor)
{
	int iS = CssCompAt(p,iComp)->iFirst;
	while( iS >= 0 ){
		if( !CssMatchSimple(p,iS,pEl,pAnchor) ){
			return 0;
		}
		iS = CssSimpleAt(p,iS)->iNext;
	}
	return 1;
}
/*
 * Right to left, which is what makes a selector cost the length of ONE
 * ancestor chain rather than the size of the subtree. A leading combinator
 * at the head is the relative form `:has()` takes, and it is settled against
 * the anchor rather than by walking further left.
 */
static int CssMatchComplex(css_sel *p,int iComp,xmlNodePtr pEl,xmlNodePtr pAnchor)
{
	css_compound *pC;
	int iLeft,iComb;
	if( pEl == 0 || pEl->type != XML_ELEMENT_NODE ){
		return 0;
	}
	if( !CssMatchCompound(p,iComp,pEl,pAnchor) ){
		return 0;
	}
	pC = CssCompAt(p,iComp);
	iLeft = pC->iLeft;
	iComb = pC->iComb;
	if( iLeft < 0 ){
		xmlNodePtr pCur;
		switch( iComb ){
			case CSS_C_NONE:
				return 1;
			case CSS_C_CHILD:
				return pEl->parent == pAnchor;
			case CSS_C_ADJ:
				return CssPrevElem(pEl) == pAnchor;
			case CSS_C_SIB:
				for( pCur = CssPrevElem(pEl) ; pCur ; pCur = CssPrevElem(pCur) ){
					if( pCur == pAnchor ){
						return 1;
					}
				}
				return 0;
			default:
				for( pCur = pEl->parent ; pCur ; pCur = pCur->parent ){
					if( pCur == pAnchor ){
						return 1;
					}
				}
				return 0;
		}
	}
	switch( iComb ){
		case CSS_C_CHILD:
			return CssMatchComplex(p,iLeft,pEl->parent,pAnchor);
		case CSS_C_ADJ:
			return CssMatchComplex(p,iLeft,CssPrevElem(pEl),pAnchor);
		case CSS_C_SIB: {
			xmlNodePtr pCur;
			for( pCur = CssPrevElem(pEl) ; pCur ; pCur = CssPrevElem(pCur) ){
				if( CssMatchComplex(p,iLeft,pCur,pAnchor) ){
					return 1;
				}
			}
			return 0;
		}
		default: {
			xmlNodePtr pCur;
			for( pCur = pEl->parent ; pCur ; pCur = pCur->parent ){
				if( CssMatchComplex(p,iLeft,pCur,pAnchor) ){
					return 1;
				}
			}
			return 0;
		}
	}
}
static int CssMatchTop(css_sel *p,xmlNodePtr pEl)
{
	return CssMatchList(p,p->iTop,p->nTop,pEl,0);
}

/* ----- the four doors -----
 *
 * php states them on five classes and the count differs per class: the two
 * finders on every ParentNode, `closest` and `matches` on the element alone.
 * All five share one body each, because what a door does with the context
 * node does not depend on which class declared it -- the candidate set is
 * always the context node's strict DESCENDANTS, and the MATCH still reads the
 * whole tree above them. That asymmetry is the one thing a selector engine
 * gets wrong by default and the oracle is explicit about it:
 * `$div->querySelectorAll('section p')` answers the paragraphs under $div
 * even though the `section` it needs is $div's own ancestor, outside the
 * scope entirely. `:root` then answers nothing from a scope that excludes
 * the document element, for the same reason and with no special case.
 */
static int DomSelRefuse(ph7_context *pCtx,css_sel *pSel)
{
	SyBlob sMsg;
	int rc;
	const char *zTok = (const char *)SyBlobData(&pSel->sTok);
	int nTok = (int)SyBlobLength(&pSel->sTok);
	if( pSel->iErr == CSS_E_BLANK ){
		/* lexbor's one bespoke sentence, and the one refusal here that is not
		 * the syntax code */
		rc = DomThrowSentence(pCtx,DOM_ERR_NOT_SUPPORTED,
			":blank selector is not implemented because CSSWG has not yet decided "
			"its semantics (https://github.com/w3c/csswg-drafts/issues/1967)");
		return rc;
	}
	SyBlobInit(&sMsg,&pCtx->pVm->sAllocator);
	SyBlobAppend(&sMsg,"Invalid selector (Selectors. ",sizeof("Invalid selector (Selectors. ")-1);
	if( pSel->iErr == CSS_E_NOSUP ){
		SyBlobAppend(&sMsg,"Not supported: ",sizeof("Not supported: ")-1);
	}else if( pSel->iErr == CSS_E_EMPTYFN ){
		SyBlobAppend(&sMsg,"Pseudo function can't be empty: ",
			sizeof("Pseudo function can't be empty: ")-1);
	}else if( pSel->iErr == CSS_E_EOFFN ){
		/* a sentence with no token in it at all */
		SyBlobAppend(&sMsg,"End Of File in pseudo function)",
			sizeof("End Of File in pseudo function)")-1);
		SyBlobNullAppend(&sMsg);
		rc = DomThrowSentence(pCtx,DOM_ERR_SYNTAX,(const char *)SyBlobData(&sMsg));
		SyBlobRelease(&sMsg);
		return rc;
	}else{
		SyBlobAppend(&sMsg,"Unexpected token: ",sizeof("Unexpected token: ")-1);
	}
	SyBlobAppend(&sMsg,zTok,(sxu32)nTok);
	SyBlobAppend(&sMsg,")",1);
	SyBlobNullAppend(&sMsg);
	rc = DomThrowSentence(pCtx,DOM_ERR_SYNTAX,(const char *)SyBlobData(&sMsg));
	SyBlobRelease(&sMsg);
	return rc;
}
/* The context node, its selector argument parsed, or a refusal. Answers 0
 * once something has been thrown or there is no node to ask. */
static int DomSelPrepare(ph7_context *pCtx,int nArg,ph7_value **apArg,
	css_sel *pSel,phl_domnode **ppNd,int *pRc)
{
	phl_domnode *pNd = DomThisNode(pCtx);
	const char *zSel;
	int nSel = 0;
	*pRc = PH7_OK;
	if( pNd == 0 || pNd->pNode == 0 ){
		return 0;
	}
	zSel = nArg > 0 ? ph7_value_to_string(apArg[0],&nSel) : "";
	if( !CssParse(pSel,&pCtx->pVm->sAllocator,zSel,nSel) ){
		*pRc = DomSelRefuse(pCtx,pSel);
		CssRelease(pSel);
		return 0;
	}
	*ppNd = pNd;
	return 1;
}
/* querySelector(string $selectors): ?Dom\Element -- the first descendant in
 * document order, and null rather than a refusal when nothing matches. */
DOM_METHOD(vm_builtin_Dom_querySelector)
{
	css_sel sSel;
	phl_domnode *pNd = 0;
	xmlNodePtr pCur,pRoot;
	int rc;
	if( !DomSelPrepare(pCtx,nArg,apArg,&sSel,&pNd,&rc) ){
		return rc;
	}
	pRoot = pNd->pNode;
	for( pCur = DomWalkNext(pRoot,pRoot) ; pCur ; pCur = DomWalkNext(pCur,pRoot) ){
		if( pCur->type == XML_ELEMENT_NODE && CssMatchTop(&sSel,pCur) ){
			CssRelease(&sSel);
			return DomResultNodeOf(pCtx,pNd,pCur);
		}
	}
	CssRelease(&sSel);
	ph7_result_null(pCtx);
	return PH7_OK;
}
/* querySelectorAll(string $selectors): Dom\NodeList -- a SNAPSHOT, not a
 * live view: php's list keeps its count across a later append. */
DOM_METHOD(vm_builtin_Dom_querySelectorAll)
{
	css_sel sSel;
	phl_domnode *pNd = 0;
	xmlNodePtr pCur,pRoot;
	ph7_class_instance *pList;
	ph7_value *pSnap;
	int rc;
	if( !DomSelPrepare(pCtx,nArg,apArg,&sSel,&pNd,&rc) ){
		return rc;
	}
	pSnap = ph7_context_new_array(pCtx);
	if( pSnap == 0 ){
		CssRelease(&sSel);
		return PH7_ContextMemoryError(pCtx);
	}
	pRoot = pNd->pNode;
	for( pCur = DomWalkNext(pRoot,pRoot) ; pCur ; pCur = DomWalkNext(pCur,pRoot) ){
		ph7_value *pRes;
		if( pCur->type != XML_ELEMENT_NODE || !CssMatchTop(&sSel,pCur) ){
			continue;
		}
		{
			/* held as objects, as the XPath snapshot's are */
			ph7_class_instance *pNodeObj = DomWrap(pCtx->pVm,DomThisDoc(pCtx),pNd->pShell,pCur);
			pRes = ph7_context_new_scalar(pCtx);
			if( pNodeObj == 0 || pRes == 0 ){
				if( pNodeObj ){
					PH7_ClassInstanceUnref(pNodeObj);
				}
				break;
			}
			pRes->x.pOther = pNodeObj;   /* (carries DomWrap's reference) */
			pRes->iFlags = MEMOBJ_OBJ;
			ph7_array_add_elem(pSnap,0,pRes);
		}
	}
	CssRelease(&sSel);
	pList = DomNewCollection(pCtx->pVm,"Dom\\NodeList",DomThisDoc(pCtx),
		DNL_SNAP,0,0,0,pSnap);
	if( pList == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	PH7_NativeResultObject(pCtx,pList);
	return PH7_OK;
}
/* matches(string $selectors): bool -- the element ITSELF, with the tree above
 * it still in play, so `div p` is true of a paragraph under a div. */
DOM_METHOD(vm_builtin_Dom_matches)
{
	css_sel sSel;
	phl_domnode *pNd = 0;
	int rc,bOk;
	if( !DomSelPrepare(pCtx,nArg,apArg,&sSel,&pNd,&rc) ){
		return rc;
	}
	bOk = CssMatchTop(&sSel,pNd->pNode);
	CssRelease(&sSel);
	ph7_result_bool(pCtx,bOk);
	return PH7_OK;
}
/* closest(string $selectors): ?Dom\Element -- the element itself first, then
 * its ancestors, stopping at the first that matches. */
DOM_METHOD(vm_builtin_Dom_closest)
{
	css_sel sSel;
	phl_domnode *pNd = 0;
	xmlNodePtr pCur;
	int rc;
	if( !DomSelPrepare(pCtx,nArg,apArg,&sSel,&pNd,&rc) ){
		return rc;
	}
	for( pCur = pNd->pNode ; pCur ; pCur = pCur->parent ){
		if( pCur->type == XML_ELEMENT_NODE && CssMatchTop(&sSel,pCur) ){
			CssRelease(&sSel);
			return DomResultNodeOf(pCtx,pNd,pCur);
		}
	}
	CssRelease(&sSel);
	ph7_result_null(pCtx);
	return PH7_OK;
}

/*
 * php's get_debug_info for the DOM (ph7_class::xPresent), and the ONLY table any
 * presentation surface of a node class shows.
 *
 * Every property php declares on these classes is VIRTUAL -- a read_property
 * handler over libxml's own state -- so php's get_properties answers a node's REAL
 * table and nothing else: `(array)`, `get_object_vars()`, `foreach`,
 * `json_encode()`, `var_export()`, `serialize()` and `get_mangled_object_vars()`
 * see an EMPTY document, and only a SUBCLASS's own properties ever appear there.
 * That half needs no hook at all (the slot walk already answers it), which is why
 * the non-debug call declines and lets the engine fall back to it.
 *
 * The DEBUG half is php's dom_get_debug_info_helper: the object's real properties
 * first (a subclass's own, under php's mangled keys), then the class's
 * property-handler table walked own-entries-first with the parent chain behind it.
 * Two rules come out of that helper and are reproduced here. An OBJECT value is
 * never recursed into -- php substitutes the literal `(object value omitted)`, so
 * `print_r($doc)` does not print the whole tree through `documentElement`. And a
 * handler that FAILS contributes no row at all, which in ext/dom is exactly one
 * case: `ownerDocument` is missing from a node libxml never gave a document (one
 * built with `new`, and the stand-in a NOTATION is read through).
 *
 * The values are read through the class's own recognizer rather than through
 * __get: php's walk is the C handler, so it runs no userland code and raises none
 * of the deprecations a php-level read of `actualEncoding`/`config` would.
 */
#define DOM_NODE_DEBUG \
	"nodeName", "nodeValue", "nodeType", "parentNode", "parentElement", "childNodes", \
	"firstChild", "lastChild", "previousSibling", "nextSibling", "attributes", \
	"isConnected", "ownerDocument", "namespaceURI", "prefix", "localName", \
	"baseURI", "textContent"
#define DOM_MNODE_DEBUG \
	"nodeType", "nodeName", "baseURI", "isConnected", "ownerDocument", \
	"parentNode", "parentElement", "childNodes", "firstChild", "lastChild", \
	"previousSibling", "nextSibling", "nodeValue", "textContent"
#define DOM_MPARENT_DEBUG \
	"children", "firstElementChild", "lastElementChild", "childElementCount"
#define DOM_MCHILD_DEBUG \
	"previousElementSibling", "nextElementSibling"
#define DOM_CHARDATA_DEBUG \
	"data", "length", "previousElementSibling", "nextElementSibling"
static const char * const azDomNodeDebug[] = { DOM_NODE_DEBUG };
static const char * const azDomMNodeDebug[] = { DOM_MNODE_DEBUG };
static const char * const azDomMDocDebug[] = {
	"implementation", "URL", "documentURI", "characterSet", "charset", "inputEncoding",
	"doctype", "documentElement", DOM_MPARENT_DEBUG, "body", "head", "title",
	DOM_MNODE_DEBUG
};
static const char * const azDomMXmlDocDebug[] = {
	"xmlEncoding", "xmlStandalone", "xmlVersion", "formatOutput",
	"implementation", "URL", "documentURI", "characterSet", "charset", "inputEncoding",
	"doctype", "documentElement", DOM_MPARENT_DEBUG, "body", "head", "title",
	DOM_MNODE_DEBUG
};
static const char * const azDomMElemDebug[] = {
	"namespaceURI", "prefix", "localName", "tagName", "id", "className",
	"classList", "attributes", DOM_MPARENT_DEBUG, DOM_MCHILD_DEBUG,
	"innerHTML", "outerHTML", "substitutedNodeValue", DOM_MNODE_DEBUG
};
/* php dumps the list as its two virtual names, length before value. */
static const char * const azDomTokDebug[] = { "length", "value" };
static const char * const azDomMAttrDebug[] = {
	"namespaceURI", "prefix", "localName", "name", "value", "ownerElement",
	"specified", DOM_MNODE_DEBUG
};
static const char * const azDomMCharDebug[] = {
	"data", "length", DOM_MCHILD_DEBUG, DOM_MNODE_DEBUG
};
static const char * const azDomMTextDebug[] = {
	"wholeText", "data", "length", DOM_MCHILD_DEBUG, DOM_MNODE_DEBUG
};
static const char * const azDomMPiDebug[] = {
	"target", "data", "length", DOM_MCHILD_DEBUG, DOM_MNODE_DEBUG
};
static const char * const azDomMFragDebug[] = { DOM_MPARENT_DEBUG, DOM_MNODE_DEBUG };
static const char * const azDomMDocTypeDebug[] = {
	"name", "entities", "notations", "publicId", "systemId", "internalSubset",
	DOM_MNODE_DEBUG
};
static const char * const azDomMEntityDebug[] = {
	"publicId", "systemId", "notationName", DOM_MNODE_DEBUG
};
static const char * const azDomMNotationDebug[] = {
	"publicId", "systemId", DOM_MNODE_DEBUG
};
static const char * const azDomDocDebug[] = {
	"doctype", "implementation", "documentElement", "actualEncoding", "encoding",
	"xmlEncoding", "standalone", "xmlStandalone", "version", "xmlVersion",
	"strictErrorChecking", "documentURI", "config", "formatOutput", "validateOnParse",
	"resolveExternals", "preserveWhiteSpace", "recover", "substituteEntities",
	"firstElementChild", "lastElementChild", "childElementCount", DOM_NODE_DEBUG
};
static const char * const azDomElemDebug[] = {
	"tagName", "className", "id", "schemaTypeInfo", "firstElementChild",
	"lastElementChild", "childElementCount", "previousElementSibling",
	"nextElementSibling", DOM_NODE_DEBUG
};
static const char * const azDomAttrDebug[] = {
	"name", "specified", "value", "ownerElement", "schemaTypeInfo", DOM_NODE_DEBUG
};
static const char * const azDomCharDebug[] = { DOM_CHARDATA_DEBUG, DOM_NODE_DEBUG };
static const char * const azDomTextDebug[] = {
	"wholeText", DOM_CHARDATA_DEBUG, DOM_NODE_DEBUG
};
static const char * const azDomPiDebug[] = { "target", "data", DOM_NODE_DEBUG };
static const char * const azDomFragDebug[] = {
	"firstElementChild", "lastElementChild", "childElementCount", DOM_NODE_DEBUG
};
static const char * const azDomDocTypeDebug[] = {
	"name", "entities", "notations", "publicId", "systemId", "internalSubset",
	DOM_NODE_DEBUG
};
static const char * const azDomEntityDebug[] = {
	"publicId", "systemId", "notationName", "actualEncoding", "encoding", "version",
	DOM_NODE_DEBUG
};
static const char * const azDomNotationDebug[] = { "publicId", "systemId", DOM_NODE_DEBUG };
static const char * const azDomListDebug[] = { "length" };
static const char * const azDomNsNodeDebug[] = {
	"nodeName", "nodeValue", "nodeType", "prefix", "localName", "namespaceURI",
	"isConnected", "ownerDocument", "parentNode", "parentElement"
};
static const char * const azDomXPathDebug[] = { "document", "registerNodeNamespaces" };
/*
 * The DECLARATIONS behind those names. php declares every one of them on the class
 * -- Reflection lists them, `property_exists()` answers true, `isVirtual()` is true
 * and `hasDefaultValue()` false -- and keeps no slot for any: PH7_MOD_VIRTUAL is
 * that pair of facts. Each row states php's own declared type, and the rows are in
 * php's own declaration order, which is the order Reflection reports and (own class
 * first) the order the debug table above walks.
 */
#define DOM_VPROP(NAME,TYPE) \
	{ NAME, PH7_MOD_PUBLIC|PH7_MOD_VIRTUAL, { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, TYPE }
/* ...and the three php declares as REAL slots it fills on the first read. */
#define DOM_LPROP(NAME,TYPE) \
	{ NAME, PH7_MOD_PUBLIC|PH7_MOD_LAZYSLOT, { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, TYPE }
#define DOM_NODE_VPROPS \
	DOM_VPROP("nodeName","string"), \
	DOM_VPROP("nodeValue","?string"), \
	DOM_VPROP("nodeType","int"), \
	DOM_VPROP("parentNode","?DOMNode"), \
	DOM_VPROP("parentElement","?DOMElement"), \
	DOM_VPROP("childNodes","DOMNodeList"), \
	DOM_VPROP("firstChild","?DOMNode"), \
	DOM_VPROP("lastChild","?DOMNode"), \
	DOM_VPROP("previousSibling","?DOMNode"), \
	DOM_VPROP("nextSibling","?DOMNode"), \
	DOM_VPROP("attributes","?DOMNamedNodeMap"), \
	DOM_VPROP("isConnected","bool"), \
	DOM_VPROP("ownerDocument","?DOMDocument"), \
	DOM_VPROP("namespaceURI","?string"), \
	DOM_VPROP("prefix","string"), \
	DOM_VPROP("localName","?string"), \
	DOM_VPROP("baseURI","?string"), \
	DOM_VPROP("textContent","string")
/* php's DOMParentNode trio, declared on each of the three classes that carry it. */
#define DOM_PARENT_VPROPS \
	DOM_VPROP("firstElementChild","?DOMElement"), \
	DOM_VPROP("lastElementChild","?DOMElement"), \
	DOM_VPROP("childElementCount","int")
/* ...and its DOMChildNode pair. */
#define DOM_CHILD_VPROPS \
	DOM_VPROP("previousElementSibling","?DOMElement"), \
	DOM_VPROP("nextElementSibling","?DOMElement")
/*
 * php 8.4's tree states its OWN names, and they are not a rename of the 2004
 * ones: `Dom\Node` has fourteen where DOMNode has eighteen (the four it drops --
 * `attributes`, `prefix`, `localName`, `namespaceURI` -- moved DOWN onto the two
 * classes that can answer them), every type names a `Dom\` class, and the order
 * is php's own declaration order, which Reflection and the debug walk both show.
 */
#define DOM_MNODE_VPROPS \
	DOM_VPROP("nodeType","int"), \
	DOM_VPROP("nodeName","string"), \
	DOM_VPROP("baseURI","string"), \
	DOM_VPROP("isConnected","bool"), \
	DOM_VPROP("ownerDocument","?Dom\\Document"), \
	DOM_VPROP("parentNode","?Dom\\Node"), \
	DOM_VPROP("parentElement","?Dom\\Element"), \
	DOM_VPROP("childNodes","Dom\\NodeList"), \
	DOM_VPROP("firstChild","?Dom\\Node"), \
	DOM_VPROP("lastChild","?Dom\\Node"), \
	DOM_VPROP("previousSibling","?Dom\\Node"), \
	DOM_VPROP("nextSibling","?Dom\\Node"), \
	DOM_VPROP("nodeValue","?string"), \
	DOM_VPROP("textContent","?string")
/*
 * The namespaced ParentNode group, on the three classes that carry it, in php's
 * order: `children` first, and the whole group BEFORE the class's own names --
 * `Dom\Element` states it after `tagName` and before `id`, and both documents
 * state it before `implementation`, which Reflection and the debug walk show.
 *
 * php's `children` is a real declared slot rather than a virtual one, and a lazy
 * one: it is uninitialized until first read, which is why `get_object_vars()`
 * answers it only afterwards. It is declared virtual here for the same reason
 * `classList` is -- the pair are the only two of these that are not virtual
 * there, and every other face of both (the read, the type, the two refusals,
 * the debug walk) is the same either way.
 *
 * The parked collection's address rides with the group, since exactly the three
 * classes that declare `children` need somewhere to remember it.
 */
#define DOM_MPARENT_VPROPS \
	DOM_LPROP("children","Dom\\HTMLCollection"), \
	DOM_VPROP("firstElementChild","?Dom\\Element"), \
	DOM_VPROP("lastElementChild","?Dom\\Element"), \
	DOM_VPROP("childElementCount","int"), \
	{ DOM_CLIST, PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, \
	  { 0, 0, PH7_NATIVE_VAL_INT, 0, 0, 0.0 }, 0 }
/* ...and its ChildNode pair. */
#define DOM_MCHILD_VPROPS \
	DOM_VPROP("previousElementSibling","?Dom\\Element"), \
	DOM_VPROP("nextElementSibling","?Dom\\Element")
/* php declares the WHATWG mixins' methods on every class that carries them,
 * not on the two interfaces -- `Dom\ChildNode` and `Dom\ParentNode` state
 * them abstract and each implementing class restates them with a body. The
 * bodies are the 2004 ones: `before()` on a `Dom\Element` and on a
 * DOMElement do the same thing to the same libxml tree, and the only thing
 * the family changes is the type an argument must be under, which the screen
 * reads off the receiver. Both are variadic `Dom\Node|string`, so the
 * DECLARED type is what refuses here -- the 2004 pair are untyped `...$nodes`
 * screened inside the body, and php's namespaced pair are not. */
#define DOM_MCHILD_METHODS \
	{ "remove",      PH7_MOD_PUBLIC, "", "void", vm_builtin_Dom_removeSelf }, \
	{ "before",      PH7_MOD_PUBLIC, "Dom\\Node|string ...$nodes", "void", \
	  vm_builtin_Dom_before }, \
	{ "after",       PH7_MOD_PUBLIC, "Dom\\Node|string ...$nodes", "void", \
	  vm_builtin_Dom_after }, \
	{ "replaceWith", PH7_MOD_PUBLIC, "Dom\\Node|string ...$nodes", "void", \
	  vm_builtin_Dom_replaceWith }
#define DOM_MPARENT_METHODS \
	{ "append",          PH7_MOD_PUBLIC, "Dom\\Node|string ...$nodes", "void", \
	  vm_builtin_Dom_append }, \
	{ "prepend",         PH7_MOD_PUBLIC, "Dom\\Node|string ...$nodes", "void", \
	  vm_builtin_Dom_prepend }, \
	{ "replaceChildren", PH7_MOD_PUBLIC, "Dom\\Node|string ...$nodes", "void", \
	  vm_builtin_Dom_replaceChildren }
/*
 * ...and the two finders behind them. php states them on `Dom\ParentNode`
 * beside the trio, so every class that carries one carries the other -- but
 * NOT in one block: the abstract document slips `importLegacyNode` between
 * them, so the macro is the pair alone and each class places it.
 */
#define DOM_MSELECT_METHODS \
	{ "querySelector",    PH7_MOD_PUBLIC, "string $selectors", "?Dom\\Element", \
	  vm_builtin_Dom_querySelector }, \
	{ "querySelectorAll", PH7_MOD_PUBLIC, "string $selectors", "Dom\\NodeList", \
	  vm_builtin_Dom_querySelectorAll }

/*
 * One row per class that HAS a property-handler table -- php's own
 * `dom_xxx_prop_handlers`, which is what its read_property / has_property /
 * write_property consult before anything else about the object.
 *
 * xRead is the READ handler and xWrite the write one; xDebug is xRead with php's
 * two #[\Deprecated] notices held back, because get_debug_info reads the C
 * function behind the declaration and not the declaration. bNode says the
 * receiver's $__res is an xmlNode, which is what the `ownerDocument` rule may be
 * asked about -- a namespace declaration carries an xmlNs instead and has no such
 * field to read.
 */
typedef struct DomPropSpec DomPropSpec;
struct DomPropSpec {
	const char *zClass;
	int (*xRead)(ph7_context *,const char *);
	int (*xWrite)(ph7_context *,const char *,ph7_value *,int *);
	int (*xDebug)(ph7_context *,const char *);
	const char * const *azName;
	sxu32 nName;
	int bNode;
};
/*
 * Dom\TokenList's two: the count of the unique set, and the attribute's RAW
 * bytes -- `value` is not the serialization, it is what is written there, so
 * a list over `class=" x  y x z "` reads back all ten characters while its
 * length is 3.
 */
static int DomTokProp(ph7_context *pCtx,const char *zName)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	if( DomNameIs(zName,"length") ){
		ph7_result_int(pCtx,DomTokCount(pCtx->pVm,pThis));
		return 1;
	}
	if( DomNameIs(zName,"value") ){
		SyBlob sRaw;
		DomTokValue(pCtx->pVm,DomTokNode(pThis),&sRaw);
		ph7_result_string(pCtx,(const char *)SyBlobData(&sRaw),(int)SyBlobLength(&sRaw));
		SyBlobRelease(&sRaw);
		return 1;
	}
	return 0;
}
/* Only `value` writes, and it writes BYTES: no ordered-set parse, no
 * uniqueness, and it CREATES the attribute where a mutator would not --
 * `$list->value = ''` leaves `class=""` behind. `length` states no writer
 * and lands on the readonly Error, which is php's answer for it. */
static int DomSetTokProp(ph7_context *pCtx,const char *zName,ph7_value *pVal,int *pRc)
{
	xmlNodePtr pNode = DomTokNode(PH7_ContextThis(pCtx));
	SyBlob sVal;
	if( !DomNameIs(zName,"value") ){
		return DOM_SET_UNKNOWN;
	}
	if( DomWriteText(pCtx,"Dom\\TokenList","value","string",pVal,&sVal,pRc) == 0 ){
		return DOM_SET_DONE;
	}
	if( pNode ){
		DomSetPropGoing(pNode,0,(const xmlChar *)"class");
		xmlSetProp(pNode,(const xmlChar *)"class",(const xmlChar *)SyBlobData(&sVal));
	}
	SyBlobRelease(&sVal);
	return DOM_SET_DONE;
}
static const DomPropSpec aDomProp[] = {
	{ "DOMDocument", DomDocProp, DomSetDocProp, DomDocPropQuiet,
	  azDomDocDebug, SX_ARRAYSIZE(azDomDocDebug), 1 },
	{ "DOMElement", DomElemProp, DomSetElemProp, DomElemProp,
	  azDomElemDebug, SX_ARRAYSIZE(azDomElemDebug), 1 },
	{ "DOMAttr", DomAttrProp, DomSetAttrProp, DomAttrProp,
	  azDomAttrDebug, SX_ARRAYSIZE(azDomAttrDebug), 1 },
	{ "DOMText", DomTextProp, DomSetCharProp, DomTextProp,
	  azDomTextDebug, SX_ARRAYSIZE(azDomTextDebug), 1 },
	{ "DOMCharacterData", DomCharProp, DomSetCharProp, DomCharProp,
	  azDomCharDebug, SX_ARRAYSIZE(azDomCharDebug), 1 },
	{ "DOMProcessingInstruction", DomPiProp, DomSetPiProp, DomPiProp,
	  azDomPiDebug, SX_ARRAYSIZE(azDomPiDebug), 1 },
	/* The fragment writes what DOMNode writes; only its READ set is wider. */
	{ "DOMDocumentFragment", DomFragProp, DomSetNodeProp, DomFragProp,
	  azDomFragDebug, SX_ARRAYSIZE(azDomFragDebug), 1 },
	/* The DTD half's OWN properties are all read-only, so its writer states none
	 * of them and each lands on the hook's readonly Error. DOMNode's three still
	 * write here -- `nodeValue` and `textContent` are accepted and ignored on a
	 * doctype, which is not the same answer as refusing them. */
	{ "DOMDocumentType", DomDocTypeProp, DomSetNodeProp, DomDocTypeProp,
	  azDomDocTypeDebug, SX_ARRAYSIZE(azDomDocTypeDebug), 1 },
	{ "DOMEntity", DomEntityProp, DomSetEntityProp, DomEntityPropQuiet,
	  azDomEntityDebug, SX_ARRAYSIZE(azDomEntityDebug), 1 },
	{ "DOMNotation", DomNotationProp, DomSetNotationProp, DomNotationProp,
	  azDomNotationDebug, SX_ARRAYSIZE(azDomNotationDebug), 1 },
	{ "DOMNodeList", DomListProp, DomSetNothing, DomListProp,
	  azDomListDebug, SX_ARRAYSIZE(azDomListDebug), 0 },
	/* php's 8.4 collection declares the same single virtual `length`, over the
	 * same count, so it names DOMNodeList's reader rather than a copy of it. */
	{ "Dom\\HTMLCollection", DomListProp, DomSetNothing, DomListProp,
	  azDomListDebug, SX_ARRAYSIZE(azDomListDebug), 0 },
	/* The token list is not a live view of NODES, so it shares none of the
	 * collection's slots and states its own two readers. */
	{ "Dom\\TokenList", DomTokProp, DomSetTokProp, DomTokProp,
	  azDomTokDebug, SX_ARRAYSIZE(azDomTokDebug), 0 },
	/* Its three siblings: the same single virtual `length`, over the list walk
	 * for the node list and the attribute/declaration walk for the two maps. */
	{ "Dom\\NodeList", DomListProp, DomSetNothing, DomListProp,
	  azDomListDebug, SX_ARRAYSIZE(azDomListDebug), 0 },
	{ "Dom\\NamedNodeMap", DomMapProp, DomSetNothing, DomMapProp,
	  azDomListDebug, SX_ARRAYSIZE(azDomListDebug), 0 },
	{ "Dom\\DtdNamedNodeMap", DomMapProp, DomSetNothing, DomMapProp,
	  azDomListDebug, SX_ARRAYSIZE(azDomListDebug), 0 },
	{ "DOMNamedNodeMap", DomMapProp, DomSetNothing, DomMapProp,
	  azDomListDebug, SX_ARRAYSIZE(azDomListDebug), 0 },
	{ "DOMNameSpaceNode", DomNsNodeProp, DomSetNothing, DomNsNodeProp,
	  azDomNsNodeDebug, SX_ARRAYSIZE(azDomNsNodeDebug), 0 },
	{ "DOMXPath", DomXPathProp, DomSetXPathProp, DomXPathProp,
	  azDomXPathDebug, SX_ARRAYSIZE(azDomXPathDebug), 0 },
	/* php 8.4's XPath presents the same two names over the same two readers --
	 * the class is not a DOMXPath and never meets it, so it names its own row. */
	{ "Dom\\XPath", DomXPathProp, DomSetXPathProp, DomXPathProp,
	  azDomXPathDebug, SX_ARRAYSIZE(azDomXPathDebug), 0 },
	/* DOMComment, DOMCdataSection and DOMEntityReference name no row of their own:
	 * they declare no property php's table does not already carry, so the base-chain
	 * walk below reaches their parent's -- which is php's answer for them too. */
	/* php 8.4's tree over the same nodes: the readers are the 2004 ones -- the
	 * question "what is this node's first child" has one answer -- under the new
	 * tree's own NAME LISTS, which are not the old ones. The wrap the readers
	 * make is family-aware on its own (DOM_F_MODERN), so a `Dom\\Element`'s
	 * `firstChild` is a `Dom\\Text` and never a DOMText.
	 *
	 * `Dom\\HTMLDocument`, `Dom\\HTMLElement`, `Dom\\CDATASection`,
	 * `Dom\\Comment` and `Dom\\EntityReference` name no row: they declare
	 * nothing their parent does not, so the base-chain walk reaches it -- php's
	 * own answer for them too. */
	{ "Dom\\XMLDocument", DomDocProp, DomSetDocProp, DomDocPropQuiet,
	  azDomMXmlDocDebug, SX_ARRAYSIZE(azDomMXmlDocDebug), 1 },
	{ "Dom\\Document", DomDocProp, DomSetDocProp, DomDocPropQuiet,
	  azDomMDocDebug, SX_ARRAYSIZE(azDomMDocDebug), 1 },
	{ "Dom\\Element", DomElemProp, DomSetElemProp, DomElemProp,
	  azDomMElemDebug, SX_ARRAYSIZE(azDomMElemDebug), 1 },
	{ "Dom\\Attr", DomAttrProp, DomSetAttrProp, DomAttrProp,
	  azDomMAttrDebug, SX_ARRAYSIZE(azDomMAttrDebug), 1 },
	{ "Dom\\Text", DomTextProp, DomSetCharProp, DomTextProp,
	  azDomMTextDebug, SX_ARRAYSIZE(azDomMTextDebug), 1 },
	/* The namespaced PI is a CharacterData, so its `data` and `length` are the
	 * character reader's; only `target` is its own. */
	{ "Dom\\ProcessingInstruction", DomPiProp, DomSetPiProp, DomPiProp,
	  azDomMPiDebug, SX_ARRAYSIZE(azDomMPiDebug), 1 },
	{ "Dom\\CharacterData", DomCharProp, DomSetCharProp, DomCharProp,
	  azDomMCharDebug, SX_ARRAYSIZE(azDomMCharDebug), 1 },
	{ "Dom\\DocumentFragment", DomFragProp, DomSetNodeProp, DomFragProp,
	  azDomMFragDebug, SX_ARRAYSIZE(azDomMFragDebug), 1 },
	{ "Dom\\DocumentType", DomDocTypeProp, DomSetNodeProp, DomDocTypeProp,
	  azDomMDocTypeDebug, SX_ARRAYSIZE(azDomMDocTypeDebug), 1 },
	{ "Dom\\Entity", DomEntityProp, DomSetEntityProp, DomEntityPropQuiet,
	  azDomMEntityDebug, SX_ARRAYSIZE(azDomMEntityDebug), 1 },
	{ "Dom\\Notation", DomNotationProp, DomSetNotationProp, DomNotationProp,
	  azDomMNotationDebug, SX_ARRAYSIZE(azDomMNotationDebug), 1 },
	{ "Dom\\Node", DomNodeProp, DomSetNodeProp, DomNodeProp,
	  azDomMNodeDebug, SX_ARRAYSIZE(azDomMNodeDebug), 1 },
	{ "DOMNode", DomNodeProp, DomSetNodeProp, DomNodeProp,
	  azDomNodeDebug, SX_ARRAYSIZE(azDomNodeDebug), 1 }
};
/* The nearest ancestor with a handler table -- php's own lookup, which is why a
 * userland subclass of DOMElement shows DOMElement's twenty-seven. */
static const DomPropSpec * DomPropSpecOf(ph7_class *pClass)
{
	for( ; pClass ; pClass = pClass->pBase ){
		sxu32 nName = SyStringLength(&pClass->sName);
		sxu32 i;
		for( i = 0 ; i < SX_ARRAYSIZE(aDomProp) ; ++i ){
			if( SyStrlen(aDomProp[i].zClass) == nName
			 && SyStrncmp(SyStringData(&pClass->sName),aDomProp[i].zClass,nName) == 0 ){
				return &aDomProp[i];
			}
		}
	}
	return 0;
}
/*
 * php's read_property / has_property / write_property for every DOM class, as
 * ph7_class::xProp.
 *
 * ext/dom has no `__get`/`__set`/`__isset` anywhere: each class carries a table
 * of property handlers and php's object handlers consult it FIRST, so a name the
 * table holds is answered by the handler and only a name it does NOT hold falls
 * through to the standard path -- which is where a subclass's own magic accessor
 * finally gets a say. Routing the surface through the magic trio had the order
 * exactly backwards: a subclass that wrote `__get` without delegating replaced
 * the whole DOM surface for its instances, and every DOM class carried three
 * methods php does not.
 *
 * The recognizers below ARE the table: one per class, answering 1 for a name it
 * knows. A name none of them knows leaves bAnswered at 0, and the member opcode
 * takes the ordinary path from there -- php's own fall-through, undefined-property
 * warning and all.
 *
 * UNSET is not answered here. php's unset_property for a virtual property has
 * nothing to remove and refuses with `Cannot unset C::$p`, which the opcode
 * already words off the declaration itself; declining leaves that answer, and
 * leaves a name the class does NOT declare on the __unset path php sends it to.
 *
 * Neither is WRITE, the member opcode's question -- it is asked before the value
 * exists, and a handler that really STORES needs it. The opcode recognizes the
 * name as this table's (PH7_ClassNativePropOwns) and routes the write to STORE
 * below, at the point php's write_property gets its zval.
 */
static void DomPropHook(ph7_vm *pVm,ph7_class_instance *pThis,PH7_NativePropCtx *pCtx)
{
	const DomPropSpec *pSpec = pThis ? DomPropSpecOf(pThis->pClass) : 0;
	sxu32 nName = SyStringLength(pCtx->pName);
	ph7_context sCtx;
	ph7_value sVal;
	char zName[128];
	int bKnown;
	if( pSpec == 0
	 || pCtx->iMode == PH7_NATIVE_PROP_UNSET || pCtx->iMode == PH7_NATIVE_PROP_WRITE ){
		return;
	}
	if( nName >= sizeof(zName) ){
		/* Longer than any name ext/dom declares: the ordinary path owns it. */
		return;
	}
	SyMemcpy(SyStringData(pCtx->pName),zName,nName);
	zName[nName] = 0;
	if( pCtx->iMode == PH7_NATIVE_PROP_OWNS ){
		/* php's table membership, which for ext/dom is the DECLARATION: every one
		 * of its ninety names is declared virtual on the class, and nothing else
		 * is the handler's. Answered without running a recognizer -- a write shape
		 * asks this before the value exists, and the deprecated names would raise
		 * their notice on a read the program has not made. */
		ph7_class_attr *pDecl = PH7_ClassExtractAttribute(pThis->pClass,zName,nName);
		if( pDecl && (pDecl->iFlags & (PH7_CLASS_ATTR_NATIVE_NOSLOT
		                              |PH7_CLASS_ATTR_NATIVE_LAZYSLOT)) != 0 ){
			pCtx->bAnswered = 1;
		}
		return;
	}
	/* The recognizers answer by WRITING a result, so the scratch context carries
	 * one slot of its own -- and the refusal channel, which is what stops a
	 * readonly Error or a DOMException from running the enclosing catch in the
	 * middle of this access. */
	PH7_MemObjInit(pVm,&sVal);
	VmInitCallContext(&sCtx,pVm,0,&sVal,0);
	sCtx.pThis = pThis;
	sCtx.pCalledClass = pThis->pClass;
	sCtx.pPropCtx = pCtx;
	if( pCtx->iMode == PH7_NATIVE_PROP_STORE ){
		/* php's write_property, with the value. A name the WRITER does not state
		 * is read-only when the class declares it at all -- and the refusal is
		 * php's own, raised where the store would have landed -- and nothing this
		 * class knows otherwise, which puts the write back on the ordinary path. */
		int rcW = PH7_OK;
		if( pSpec->xWrite(&sCtx,zName,pCtx->pResult,&rcW) == DOM_SET_DONE ){
			pCtx->bAnswered = 1;
			if( pCtx->zThrowClass == 0 && DomNodeLess(&sCtx,zName) ){
				/* A writable name on an object with no node behind it: php's
				 * handler reaches its DOM_GET_OBJ and answers Invalid State --
				 * AFTER the declared type has had its say, which is why a
				 * TypeError already recorded stands. */
				DomPropRefuse(&sCtx,"DOMException",DOM_ERR_INVALID_STATE,
					DomErrText(DOM_ERR_INVALID_STATE));
			}
		}else if( pSpec->xRead(&sCtx,zName) ){
			pCtx->bAnswered = 1;
			DomRefuseWrite(&sCtx,zName);
		}
		VmReleaseCallContext(&sCtx);
		PH7_MemObjRelease(&sVal);
		return;
	}
	if( DomNodeLess(&sCtx,zName) ){
		/* A name the class DECLARES, on an object libxml gave no node -- every
		 * handler would fetch a null pointer, and php answers Invalid State on a
		 * read and on an isset() alike. */
		DomPropRefuse(&sCtx,"DOMException",DOM_ERR_INVALID_STATE,
			DomErrText(DOM_ERR_INVALID_STATE));
		VmReleaseCallContext(&sCtx);
		PH7_MemObjRelease(&sVal);
		return;
	}
	bKnown = pSpec->xRead(&sCtx,zName) != 0;
	if( bKnown && pCtx->zThrowClass == 0 ){
		/* php's three lazily-filled REAL slots (`children`, `classList`,
		 * `implementation`): the handler answers the first access and FILLS the
		 * declared slot, which is why `get_object_vars()` shows the name only
		 * afterwards -- and why every access after this one is the slot's, not
		 * this hook's. isset() fills it too: php's has_property reads the value
		 * through the same reader, and the slot it caches into is the same one. */
		ph7_class_attr *pLazy = PH7_ClassExtractAttribute(pThis->pClass,zName,nName);
		if( pLazy && (pLazy->iFlags & PH7_CLASS_ATTR_NATIVE_LAZYSLOT) != 0 ){
			PH7_NativeSetProp(pVm,pThis,zName,nName,&sVal);
		}
		pCtx->bAnswered = 1;
		if( pCtx->iMode == PH7_NATIVE_PROP_READ ){
			PH7_MemObjStore(&sVal,pCtx->pResult);
		}else{
			/* php's has_property fetches the value and judges it: by NULL-ness for
			 * isset() (`isset($n->nextSibling)` is false on a last child while
			 * `isset($n->nodeName)` is true) and by TRUTH for the two check_empty
			 * questions -- ext/dom's handler makes no distinction between them. */
			int bSet = pCtx->iMode == PH7_NATIVE_PROP_ISSET
				? (sVal.iFlags & MEMOBJ_NULL) == 0
				: ph7_value_to_bool(&sVal);
			PH7_MemObjRelease(pCtx->pResult);
			ph7_value_bool(pCtx->pResult,bSet);
		}
	}
	VmReleaseCallContext(&sCtx);
	PH7_MemObjRelease(&sVal);
}
/* php's `dom_node_owner_document_read` answers FAILURE -- and the debug walk then
 * writes no row -- for a node libxml gave no document: one built with `new`, and
 * the entity-shaped stand-in a NOTATION declaration is read through. A DOCUMENT
 * itself answers null and keeps its row. */
static int DomDebugSkip(ph7_class_instance *pThis,const char *zName,int bNode)
{
	phl_domnode *pNd;
	xmlNodePtr pNode;
	if( !bNode || !DomNameIs(zName,"ownerDocument") ){
		return 0;
	}
	pNd = DomResOf(pThis);
	pNode = pNd ? (xmlNodePtr)pNd->pNode : 0;
	if( pNode == 0
	 || pNode->type == XML_DOCUMENT_NODE || pNode->type == XML_HTML_DOCUMENT_NODE ){
		return 0;
	}
	return pNode->doc == 0;
}
static sxi32 DomPresent(ph7_vm *pVm,ph7_class_instance *pThis,ph7_value *pOut,int bDebug)
{
	const DomPropSpec *pSpec;
	ph7_context sCtx;
	PH7_NativePropCtx sRefuse;
	ph7_value sVal,sKey;
	sxu32 i;
	if( !bDebug ){
		/* php's get_properties for a DOM object is the object's own table -- which
		 * for anything but a subclass is empty -- so the engine's slot walk IS the
		 * answer and this hook has nothing to add. */
		return SXERR_NOTFOUND;
	}
	pSpec = pThis ? DomPropSpecOf(pThis->pClass) : 0;
	if( pSpec == 0 || (pOut->iFlags & MEMOBJ_HASHMAP) == 0 ){
		return SXERR_NOTFOUND;
	}
	if( pSpec->bNode && PH7_NativeAttr(pThis,DOM_RES) != 0 ){
		phl_domnode *pNd = DomResOf(pThis);
		if( pNd == 0 || pNd->pNode == 0 ){
			/* An object with no node behind it (one built with `new`): every handler
			 * would refuse, so the walk contributes nothing and the object shows its
			 * real table alone. php's dump THROWS out of the debug handler here
			 * instead, after printing the header. */
			return SXERR_NOTFOUND;
		}
	}
	/* A subclass's own properties come FIRST and under php's mangled keys, which
	 * is what prints `[p:MyDoc:private]` beside the fabricated rows. */
	PH7_ClassInstanceToHashmapRaw(pThis,(ph7_hashmap *)pOut->x.pOther);
	PH7_MemObjInit(pVm,&sVal);
	/* One scratch call context for the whole walk: the recognizers answer by
	 * WRITING a result, and rule 54 says a second call on the same context would
	 * append to the first answer -- so the slot is blanked between rows. */
	VmInitCallContext(&sCtx,pVm,0,&sVal,0);
	sCtx.pThis = pThis;
	sCtx.pCalledClass = pThis->pClass;
	/* A handler that REFUSES here (php's handler failing) writes no row: the
	 * refusal is recorded on this channel rather than thrown into the dump --
	 * `document` of a DOMXPath subclass whose constructor never ran. php also
	 * raises that refusal once the dump has printed; this walk does not. */
	SyZero(&sRefuse,sizeof(sRefuse));
	sCtx.pPropCtx = &sRefuse;
	for( i = 0 ; i < pSpec->nName ; ++i ){
		const char *zName = pSpec->azName[i];
		if( DomDebugSkip(pThis,zName,pSpec->bNode) ){
			continue;
		}
		PH7_MemObjRelease(&sVal);
		PH7_MemObjInit(pVm,&sVal);
		sRefuse.zThrowClass = 0;
		sRefuse.bAnswered = 0;
		if( pSpec->xDebug(&sCtx,zName) == 0 || sRefuse.zThrowClass ){
			continue;
		}
		{
			/* php's debug walk reads a LAZY slot through the same handler an
			 * ordinary access does, so dumping an element FILLS its `children`
			 * and `classList` -- which is why get_object_vars() answers them
			 * after a var_dump() nobody else followed, and why a second dump
			 * prints them first, out of the object's own table. */
			sxu32 nLazy = (sxu32)SyStrlen(zName);
			ph7_class_attr *pLazy = PH7_ClassExtractAttribute(pThis->pClass,zName,nLazy);
			if( pLazy && (pLazy->iFlags & PH7_CLASS_ATTR_NATIVE_LAZYSLOT) != 0 ){
				PH7_NativeSetProp(pVm,pThis,zName,nLazy,&sVal);
			}
		}
		if( sVal.iFlags & MEMOBJ_OBJ ){
			/* php prints the literal rather than the object: a document would
			 * otherwise dump its whole tree through `documentElement`. */
			ph7_value sOmit;
			PH7_MemObjInitFromString(pVm,&sOmit,0);
			PH7_MemObjStringAppend(&sOmit,"(object value omitted)",
				sizeof("(object value omitted)")-1);
			PH7_MemObjInitFromString(pVm,&sKey,0);
			PH7_MemObjStringAppend(&sKey,zName,(sxu32)SyStrlen(zName));
			ph7_array_add_elem(pOut,&sKey,&sOmit);
			PH7_MemObjRelease(&sKey);
			PH7_MemObjRelease(&sOmit);
			continue;
		}
		PH7_MemObjInitFromString(pVm,&sKey,0);
		PH7_MemObjStringAppend(&sKey,zName,(sxu32)SyStrlen(zName));
		ph7_array_add_elem(pOut,&sKey,&sVal);
		PH7_MemObjRelease(&sKey);
	}
	VmReleaseCallContext(&sCtx);
	PH7_MemObjRelease(&sVal);
	return SXRET_OK;
}
/*
 * Install the DOM library: every class declared from C, no embedded chunk and
 * no globally visible thunk left.  Called from PH7_VmInit inside the
 * bCompilingBuiltin window, after PH7_VmInstallLibxml (the capture plumbing must
 * exist) and after the Reflection install (DOMException needs Exception).
 */

/* ===== php 8.4's namespaced tree ===== */

/*
 * The three static producers on `Dom\XMLDocument` are the ONLY door into that
 * tree: `Dom\Document` is abstract, `Dom\Node::__construct()` is final private,
 * and every node below is made by a document that already exists. So this is
 * also the only place DOM_F_MODERN is ever set, and setting it there is what
 * makes every wrapper the tree hands out afterwards a `Dom\` one.
 *
 * OWNED: the caller answers with DomResultOwned and the reference goes back.
 */
static ph7_class_instance * DomNewModernDoc(ph7_context *pCtx,xmlDocPtr pDoc)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class *pClass = PH7_VmExtractClass(pVm,"Dom\\XMLDocument",
		sizeof("Dom\\XMLDocument")-1,FALSE,0);
	ph7_class_instance *pThis = pClass ? PH7_NewClassInstance(pVm,pClass) : 0;
	phl_xmldoc *pShell = pThis ? PH7_LibxmlNewDoc(pVm,pDoc) : 0;
	phl_domnode *pRes = pShell ? DomNewRes(pVm,pShell,pDoc) : 0;
	if( pRes == 0 ){
		if( pShell == 0 ){
			xmlFreeDoc(pDoc);
		}
		if( pThis ){
			PH7_ClassInstanceUnref(pThis);
		}
		return 0;
	}
	PH7_NativeSetAttrInt(pVm,pThis,DOM_DFLAGS,DOM_F_DEFAULT|DOM_F_MODERN);
	DomSetRes(pVm,pThis,pRes);
	PH7_NativeSetAttrObj(pVm,pThis,DOM_DOC,pThis);
	return pThis;
}
/*
 * Dom\XMLDocument::createEmpty(string $version = '1.0', string $encoding = 'UTF-8')
 *
 * Unlike `new DOMDocument`, whose encoding defaults to NOTHING and whose URI is
 * null, php gives this one a real encoding and the URI `about:blank` -- the
 * WHATWG spelling for a document that came from nowhere, which is what its
 * `$URL` and `$documentURI` both read.
 */
DOM_METHOD(vm_builtin_DomXMLDocument_createEmpty)
{
	const char *zVersion = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "1.0";
	const char *zEncoding = nArg > 1 ? ph7_value_to_string(apArg[1],0) : "UTF-8";
	ph7_class_instance *pThis;
	xmlDocPtr pDoc = xmlNewDoc((const xmlChar *)zVersion);
	if( pDoc == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	if( zEncoding[0] ){
		pDoc->encoding = xmlStrdup((const xmlChar *)zEncoding);
	}
	pDoc->URL = xmlStrdup((const xmlChar *)"about:blank");
	pThis = DomNewModernDoc(pCtx,pDoc);
	if( pThis == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	return DomResultOwned(pCtx,pThis);
}

/*
 * ===== The HTML5 writers of php 8.4's namespaced tree =====
 *
 * `Dom\HTMLDocument` serializes through rules that are NOT libxml's HTML
 * dumper: php writes its own walk over the WHATWG fragment-serialization
 * algorithm, and every table below was swept out of it rather than assumed.
 * The four that a differential decides:
 *
 *   the TAG NAME    is the element's LOCAL name when it is in the HTML, SVG or
 *                   MathML namespace -- a prefix on an HTML-namespace element
 *                   is dropped, so `createElementNS(XHTML,'p:div')` writes
 *                   `<div>` -- and its QUALIFIED name anywhere else, where
 *                   `createElementNS('urn:x','p:thing')` stays `<p:thing>`.
 *   a VOID element  opens and never closes, and its children are not written at
 *                   all; the test is the HTML namespace plus one of eighteen
 *                   names, so a `<p:br>` in another namespace closes normally.
 *   RAW children    are written unescaped under seven HTML-namespace parents
 *                   (script, style, xmp, iframe, noembed, noframes, plaintext)
 *                   -- and NOT under `noscript`, `title` or `textarea`, which
 *                   the 2004 dumper also treats as raw. An SVG `<script>` is
 *                   escaped, because the test is namespaced.
 *   NO DECLARATION  is minted for anything: an attribute prints its qualified
 *                   name and the element's `xmlns` never appears, which is what
 *                   makes this writer's output smaller than the XML one's over
 *                   the same tree.
 *
 * Three names are re-spelled from the namespace rather than from the prefix the
 * program wrote, exactly as the WHATWG table states them: an attribute in the
 * XML namespace prints `xml:<local>`, one in the XMLNS namespace `xmlns:<local>`
 * and one in the XLink namespace `xlink:<local>`, whatever prefix it was created
 * under -- `setAttributeNS(XML_NS,'foo:lang','en')` writes `xml:lang="en"`.
 *
 * Escaping is two tables, not one: TEXT turns `&`, `<`, `>` and U+00A0 into
 * `&amp;`, `&lt;`, `&gt;` and `&nbsp;` and leaves both quotes alone, while an
 * ATTRIBUTE VALUE turns only `&`, `"` and U+00A0 and leaves `<`, `>` and `'`.
 * Neither escapes a carriage return, where the XML writer spells one `&#13;`.
 *
 * A comment, a processing instruction and a doctype are raw: `<!--<data>-->`,
 * `<?target data>` (one space, and no `?` before the `>`) and `<!DOCTYPE name>`
 * with the public and system identifiers DROPPED -- a parsed
 * `<!DOCTYPE html PUBLIC "..." "...">` writes `<!DOCTYPE html>` here and keeps
 * both ids under `saveXml`. An ATTRIBUTE node handed in on its own writes
 * nothing at all.
 *
 * `template` writes its CONTENT rather than its children, and a template built
 * by hand has none -- so `saveHtml()` on one that a program appended to writes
 * `<template></template>`, dropping what was appended. That is php's answer and
 * not a gap here.
 */
#define DOM_MATHML_NS "http://www.w3.org/1998/Math/MathML"
#define DOM_XML_NS    "http://www.w3.org/XML/1998/namespace"
#define DOM_XMLNS_NS  "http://www.w3.org/2000/xmlns/"
#define DOM_XLINK_NS  "http://www.w3.org/1999/xlink"
/* The eighteen HTML elements that open and never close. php's list is the
 * WHATWG one plus the four legacy names (basefont, bgsound, frame, keygen) its
 * serializer still carries. */
static const char *azDomHtmlVoid[] = {
	"area","base","basefont","bgsound","br","col","embed","frame","hr","img",
	"input","keygen","link","meta","param","source","track","wbr"
};
/* The seven HTML elements whose character children are written unescaped. */
static const char *azDomHtmlRaw[] = {
	"iframe","noembed","noframes","plaintext","script","style","xmp"
};
static int DomHtmlNameIn(const char **apList,int nList,const xmlChar *zName)
{
	int i;
	if( zName == 0 ){
		return 0;
	}
	for( i = 0 ; i < nList ; ++i ){
		if( xmlStrEqual(zName,(const xmlChar *)apList[i]) ){
			return 1;
		}
	}
	return 0;
}
/* Is this element's namespace one whose elements print their LOCAL name? */
static int DomHtmlBareName(xmlNodePtr pNode)
{
	const xmlChar *zHref = (pNode && pNode->ns) ? pNode->ns->href : 0;
	return zHref == 0
		|| xmlStrEqual(zHref,(const xmlChar *)DOM_XHTML_NS)
		|| xmlStrEqual(zHref,(const xmlChar *)DOM_SVG_NS)
		|| xmlStrEqual(zHref,(const xmlChar *)DOM_MATHML_NS);
}
/* The two escapes. `bAttr` picks the table: a value escapes the quote and not
 * the angle brackets, text the other way about. U+00A0 is `&nbsp;` in both and
 * is the only non-ASCII byte either one touches. */
static void DomHtmlEscape(SyBlob *pOut,const xmlChar *zIn,int bAttr)
{
	const unsigned char *z = (const unsigned char *)zIn;
	sxu32 n,i,iRun = 0;
	if( z == 0 ){
		return;
	}
	n = (sxu32)SyStrlen((const char *)z);
	for( i = 0 ; i < n ; ++i ){
		const char *zRep = 0;
		sxu32 nSkip = 1;
		if( z[i] == '&' ){
			zRep = "&amp;";
		}else if( z[i] == 0xC2 && i + 1 < n && z[i+1] == 0xA0 ){
			zRep = "&nbsp;";                 /* the one multi-byte row */
			nSkip = 2;
		}else if( bAttr ){
			if( z[i] == '"' ){
				zRep = "&quot;";
			}
		}else if( z[i] == '<' ){
			zRep = "&lt;";
		}else if( z[i] == '>' ){
			zRep = "&gt;";
		}
		if( zRep == 0 ){
			continue;
		}
		if( i > iRun ){
			SyBlobAppend(pOut,(const void *)&z[iRun],i - iRun);
		}
		SyBlobAppend(pOut,(const void *)zRep,SyStrlen(zRep));
		i += nSkip - 1;
		iRun = i + 1;
	}
	if( n > iRun ){
		SyBlobAppend(pOut,(const void *)&z[iRun],n - iRun);
	}
}
static void DomHtmlPut(SyBlob *pOut,const char *zStr)
{
	SyBlobAppend(pOut,(const void *)zStr,SyStrlen(zStr));
}
static void DomHtmlPutX(SyBlob *pOut,const xmlChar *zStr)
{
	if( zStr ){
		SyBlobAppend(pOut,(const void *)zStr,SyStrlen((const char *)zStr));
	}
}
/* The name an attribute prints under: the namespace decides for the three the
 * WHATWG table names, the authored prefix for everything else. */
static void DomHtmlAttrName(SyBlob *pOut,xmlAttrPtr pAttr)
{
	const xmlChar *zHref = pAttr->ns ? pAttr->ns->href : 0;
	const char *zFixed = 0;
	if( zHref ){
		if( xmlStrEqual(zHref,(const xmlChar *)DOM_XML_NS) ){
			zFixed = "xml:";
		}else if( xmlStrEqual(zHref,(const xmlChar *)DOM_XMLNS_NS) ){
			zFixed = xmlStrEqual(pAttr->name,(const xmlChar *)"xmlns") ? "" : "xmlns:";
		}else if( xmlStrEqual(zHref,(const xmlChar *)DOM_XLINK_NS) ){
			zFixed = "xlink:";
		}
	}
	if( zFixed ){
		DomHtmlPut(pOut,zFixed);
	}else if( pAttr->ns && pAttr->ns->prefix ){
		DomHtmlPutX(pOut,pAttr->ns->prefix);
		DomHtmlPut(pOut,":");
	}
	DomHtmlPutX(pOut,pAttr->name);
}
static void DomHtmlDumpDecls(SyBlob *pOut,xmlNodePtr pElem,xmlAttrPtr pAfter)
{
	xmlNsPtr pNs;
	for( pNs = DomNsAnchoredNext(pElem,pAfter,0) ; pNs ; pNs = DomNsAnchoredNext(pElem,pAfter,pNs) ){
		if( pNs->href == 0 ){
			continue;
		}
		DomHtmlPut(pOut," xmlns");
		if( pNs->prefix ){
			DomHtmlPut(pOut,":");
			DomHtmlPutX(pOut,pNs->prefix);
		}
		DomHtmlPut(pOut,"=\"");
		DomHtmlEscape(pOut,pNs->href,1);
		DomHtmlPut(pOut,"\"");
	}
}
static void DomHtmlDumpNode(SyBlob *pOut,xmlNodePtr pNode);
static void DomHtmlDumpKids(SyBlob *pOut,xmlNodePtr pNode)
{
	xmlNodePtr pKid;
	for( pKid = pNode->children ; pKid ; pKid = pKid->next ){
		DomHtmlDumpNode(pOut,pKid);
	}
}
static void DomHtmlDumpNode(SyBlob *pOut,xmlNodePtr pNode)
{
	if( pNode == 0 ){
		return;
	}
	switch(pNode->type){
	case XML_ELEMENT_NODE: {
		int bHtml = DomNodeIsHtmlNs(pNode) || pNode->ns == 0;
		xmlAttrPtr pAttr;
		DomHtmlPut(pOut,"<");
		if( !DomHtmlBareName(pNode) && pNode->ns->prefix ){
			DomHtmlPutX(pOut,pNode->ns->prefix);
			DomHtmlPut(pOut,":");
		}
		DomHtmlPutX(pOut,pNode->name);
		/* the declarations the document SPELLS are attributes to php's
		 * serializer (a parsed foreign `xmlns`, one written through the xmlns
		 * door), each where the attribute map has it -- the map's head, then
		 * the ones following each attribute; the ones minted to bind a name
		 * are not written */
		DomHtmlDumpDecls(pOut,pNode,0);
		for( pAttr = pNode->properties ; pAttr ; pAttr = pAttr->next ){
			xmlNodePtr pVal;
			DomHtmlPut(pOut," ");
			DomHtmlAttrName(pOut,pAttr);
			DomHtmlPut(pOut,"=\"");
			/* The value child by child, as php's serializer walks it: text
			 * escaped, and an entity reference written back BY NAME -- a value
			 * an XML document parsed keeps `&foo;` as a reference node, and
			 * expanding it against this document (libxml's list-to-string)
			 * lost it wherever the declaration did not travel along. */
			for( pVal = pAttr->children ; pVal ; pVal = pVal->next ){
				if( pVal->type == XML_TEXT_NODE ){
					if( pVal->content ){
						DomHtmlEscape(pOut,pVal->content,1);
					}
				}else if( pVal->type == XML_ENTITY_REF_NODE ){
					DomHtmlPut(pOut,"&");
					DomHtmlEscape(pOut,pVal->name,1);
					DomHtmlPut(pOut,";");
				}
			}
			DomHtmlPut(pOut,"\"");
			DomHtmlDumpDecls(pOut,pNode,pAttr);
		}
		DomHtmlPut(pOut,">");
		if( bHtml && DomHtmlNameIn(azDomHtmlVoid,SX_ARRAYSIZE(azDomHtmlVoid),pNode->name) ){
			/* Opened and done: a void element's children are not written, and
			 * neither is a closing tag. */
			return;
		}
		/* A template writes its CONTENT -- the fragment, never the children --
		 * and a template that has no fragment writes nothing at all. */
		if( DomIsTemplate(pNode) ){
			xmlNodePtr pFrag = DomTemplateContent(pNode);
			if( pFrag ){
				DomHtmlDumpKids(pOut,pFrag);
			}
		}else{
			DomHtmlDumpKids(pOut,pNode);
		}
		DomHtmlPut(pOut,"</");
		if( !DomHtmlBareName(pNode) && pNode->ns->prefix ){
			DomHtmlPutX(pOut,pNode->ns->prefix);
			DomHtmlPut(pOut,":");
		}
		DomHtmlPutX(pOut,pNode->name);
		DomHtmlPut(pOut,">");
		break;
	}
	case XML_TEXT_NODE:
	case XML_CDATA_SECTION_NODE: {
		xmlNodePtr pUp = pNode->parent;
		int bRaw = pUp && pUp->type == XML_ELEMENT_NODE
			&& (DomNodeIsHtmlNs(pUp) || pUp->ns == 0)
			&& DomHtmlNameIn(azDomHtmlRaw,SX_ARRAYSIZE(azDomHtmlRaw),pUp->name);
		if( bRaw ){
			DomHtmlPutX(pOut,pNode->content);
		}else{
			DomHtmlEscape(pOut,pNode->content,0);
		}
		break;
	}
	case XML_COMMENT_NODE:
		DomHtmlPut(pOut,"<!--");
		DomHtmlPutX(pOut,pNode->content);
		DomHtmlPut(pOut,"-->");
		break;
	case XML_PI_NODE:
		DomHtmlPut(pOut,"<?");
		DomHtmlPutX(pOut,pNode->name);
		DomHtmlPut(pOut," ");
		DomHtmlPutX(pOut,pNode->content);
		DomHtmlPut(pOut,">");
		break;
	case XML_ENTITY_REF_NODE:
		/* By name, as php's serializer keeps it for XML's sake: its children
		 * are the declaration, which need not have come along. */
		DomHtmlPut(pOut,"&");
		DomHtmlPutX(pOut,pNode->name);
		DomHtmlPut(pOut,";");
		break;
	case XML_DTD_NODE:
		DomHtmlPut(pOut,"<!DOCTYPE ");
		DomHtmlPutX(pOut,pNode->name);
		DomHtmlPut(pOut,">");
		break;
	case XML_DOCUMENT_NODE:
	case XML_HTML_DOCUMENT_NODE:
	case XML_DOCUMENT_FRAG_NODE:
		DomHtmlDumpKids(pOut,pNode);
		break;
	default:
		/* An attribute handed in on its own writes nothing, and so does every
		 * declaration node a document may carry. */
		break;
	}
}
/*
 * The WHATWG encoding LABELS, grouped under the encoding NAME each one is a
 * label of. This is the table php screens an HTML document's encoding against
 * -- not libxml's converter list and not iconv's. The difference is visible in
 * both directions: `l1`, `macintosh` and `ANSI_X3.4-1968` are labels and pass,
 * while `UCS-4`, `EBCDIC` and `csUnicode` are converters libxml has and are
 * refused here.
 *
 * Both faces are asked of it, and they are not the same face. `createEmpty()`
 * asks MEMBERSHIP only and keeps the encoding the program SPELLED --
 * `createEmpty('utf8')` reads back `utf8` and `createEmpty('iso-8859-1')`
 * declares `encoding="iso-8859-1"`. The two PARSING producers canonicalize:
 * an `$overrideEncoding` of `iso-8859-1` makes a document whose `charset` is
 * `windows-1252`, because the label names an encoding and it is the ENCODING
 * the parse is run under.
 *
 * One flat list rather than forty arrays: the first entry of a run is the
 * canonical name, the rest are its other labels, and a null ends the run. The
 * name is a label of itself, so it is not repeated inside its own run. The
 * whole table is the oracle's answer -- every label swept through
 * `Dom\HTMLDocument::createFromString(..., $label)->charset`, php 8.5.10.
 */
static const char *azDomEncLabel[] = {
	"UTF-8","unicode-1-1-utf-8","utf8",0,
	"IBM866","866","cp866","csibm866",0,
	"ISO-8859-2","csisolatin2","iso-ir-101","iso8859-2","iso88592",
	"iso_8859-2","iso_8859-2:1987","l2","latin2",0,
	"ISO-8859-3","csisolatin3","iso-ir-109","iso8859-3","iso88593",
	"iso_8859-3","iso_8859-3:1988","l3","latin3",0,
	"ISO-8859-4","csisolatin4","iso-ir-110","iso8859-4","iso88594",
	"iso_8859-4","iso_8859-4:1988","l4","latin4",0,
	"ISO-8859-5","csisolatincyrillic","cyrillic","iso-ir-144",
	"iso8859-5","iso88595","iso_8859-5","iso_8859-5:1988",0,
	"ISO-8859-6","arabic","asmo-708","csiso88596e","csiso88596i",
	"csisolatinarabic","ecma-114","iso-8859-6-e","iso-8859-6-i",
	"iso-ir-127","iso8859-6","iso88596","iso_8859-6","iso_8859-6:1987",
	0,
	"ISO-8859-7","csisolatingreek","ecma-118","elot_928","greek",
	"greek8","iso-ir-126","iso8859-7","iso88597","iso_8859-7",
	"iso_8859-7:1987","sun_eu_greek",0,
	"ISO-8859-8","csiso88598e","csisolatinhebrew","hebrew",
	"iso-8859-8-e","iso-ir-138","iso8859-8","iso88598","iso_8859-8",
	"iso_8859-8:1988","visual",0,
	"ISO-8859-8-I","csiso88598i","logical",0,
	"ISO-8859-10","csisolatin6","iso-ir-157","iso8859-10","iso885910",
	"l6","latin6",0,
	"ISO-8859-13","iso8859-13","iso885913",0,
	"ISO-8859-14","iso8859-14","iso885914",0,
	"ISO-8859-15","csisolatin9","iso8859-15","iso885915","iso_8859-15",
	"l9",0,
	"ISO-8859-16",0,
	"KOI8-R","cskoi8r","koi","koi8","koi8_r",0,
	"KOI8-U","koi8-ru",0,
	"macintosh","csmacintosh","mac","x-mac-roman",0,
	"windows-874","dos-874","iso-8859-11","iso8859-11","iso885911",
	"tis-620",0,
	"windows-1250","cp1250","x-cp1250",0,
	"windows-1251","cp1251","x-cp1251",0,
	"windows-1252","ansi_x3.4-1968","ascii","cp1252","cp819",
	"csisolatin1","ibm819","iso-8859-1","iso-ir-100","iso8859-1",
	"iso88591","iso_8859-1","iso_8859-1:1987","l1","latin1","us-ascii",
	"x-cp1252",0,
	"windows-1253","cp1253","x-cp1253",0,
	"windows-1254","cp1254","csisolatin5","iso-8859-9","iso-ir-148",
	"iso8859-9","iso88599","iso_8859-9","iso_8859-9:1989","l5",
	"latin5","x-cp1254",0,
	"windows-1255","cp1255","x-cp1255",0,
	"windows-1256","cp1256","x-cp1256",0,
	"windows-1257","cp1257","x-cp1257",0,
	"windows-1258","cp1258","x-cp1258",0,
	"x-mac-cyrillic","x-mac-ukrainian",0,
	"GBK","chinese","csgb2312","csiso58gb231280","gb2312","gb_2312",
	"gb_2312-80","iso-ir-58","x-gbk",0,
	"gb18030",0,
	"Big5","big5-hkscs","cn-big5","csbig5","x-x-big5",0,
	"EUC-JP","cseucpkdfmtjapanese","x-euc-jp",0,
	"ISO-2022-JP","csiso2022jp",0,
	"Shift_JIS","csshiftjis","ms932","ms_kanji","shift-jis","sjis",
	"windows-31j","x-sjis",0,
	"EUC-KR","cseuckr","csksc56011987","iso-ir-149","korean",
	"ks_c_5601-1987","ks_c_5601-1989","ksc5601","ksc_5601",
	"windows-949",0,
	"replacement","csiso2022kr","hz-gb-2312","iso-2022-cn",
	"iso-2022-cn-ext","iso-2022-kr",0,
	"UTF-16BE",0,
	"UTF-16LE","utf-16",0,
	"x-user-defined",0,
	0
};
/*
 * The canonical NAME the WHATWG table gives this label, or null when the label
 * is outside it. Membership is `DomEncCanonName(...) != 0`.
 */
static const char * DomEncCanonName(const char *zEnc,int nEnc)
{
	const char *zName = 0;
	int i;
	if( nEnc < 1 ){
		return 0;
	}
	for( i = 0 ; i < (int)SX_ARRAYSIZE(azDomEncLabel) ; ++i ){
		const char *z = azDomEncLabel[i];
		if( z == 0 ){
			/* A run ended: the next entry opens the next one. */
			zName = 0;
			continue;
		}
		if( zName == 0 ){
			zName = z;
		}
		if( (int)SyStrlen(z) == nEnc
		 && SyStrnicmp(z,zEnc,(sxu32)nEnc) == 0 ){
			return zName;
		}
	}
	return 0;
}
/*
 * The BYTES of an HTML document, as distinct from its NAME. php decodes the
 * source with the encoding the name resolves to and re-encodes at the
 * document dump -- `saveHtml()`, `saveHtmlFile()` and `saveHtml($node)`, but
 * not `innerHTML`, which is UTF-8 whatever the document says -- so a UTF-16
 * source reads as text and writes back as UTF-16, and a latin-1 byte is one
 * character in the tree and one byte again on the way out. Both halves are
 * the WHATWG encoding standard as lexbor runs it, and both are one unit: a
 * decoder alone would break the dump of every legacy-encoded document.
 *
 * Decoding is byte-exact to lexbor's, with a U+FFFD per error: a malformed
 * UTF-8 sequence is replaced at its MAXIMAL SUBPART (a truncated three-byte
 * prefix is one replacement, an overlong lead or a stray continuation byte one
 * each), a lone UTF-16 surrogate or an odd trailing byte is one, and a
 * windows-1252 byte the standard leaves undefined (`0x81`, `0x8D`, `0x8F`,
 * `0x90`, `0x9D`) is its own C1 control. Encoding writes a code point the
 * target cannot spell as `?` -- lexbor's fallback, which php installs for
 * every non-UTF-8 target -- and a UTF-8 target writes U+FFFD for tree bytes
 * that are not UTF-8, which is what the fast path does for a `textContent` a
 * program assigned raw bytes to. A byte-order mark is stripped only by the
 * sniff, never under an override: php decodes U+FEFF as text there.
 *
 * Thirty-nine of the table's forty encodings have a converter: UTF-8, both
 * UTF-16s, windows-1252 (the name `iso-8859-1`, `latin1`, `ascii` and
 * eighteen other labels resolve to), x-user-defined, the twenty-seven other
 * single-byte encodings, ISO-8859-8-I sharing ISO-8859-8's table as the
 * standard says, and all six of the CJK names -- Shift_JIS, EUC-KR, EUC-JP,
 * Big5 and the two that share one decoder, GBK and gb18030. Their cells are
 * the oracle's: every high byte of every name decoded through php 8.5.10, and
 * every code point that came out encoded back. An undefined cell decodes to
 * U+FFFD, and nothing encodes to it. ISO-2022-JP is the fortieth and the only one
 * that is not a table lookup: an ESCAPE SEQUENCE selects a code set and every
 * byte after it is read in that set until the next escape, so it carries a
 * state on both faces -- three single-byte sets and one of pairs on the way in,
 * and on the way out the shift INTO the pair set before a character that needs
 * it, the shift back out before an ASCII one, and a last shift at the end of
 * the stream. `vm_dom_iso2022jp.h` holds its one table and its generator holds
 * the sweep for everything about it that is a law instead.
 *
 * `replacement` is the standard's mitigation rather than a converter, and it
 * is both faces at once: the decoder answers the EMPTY string for any source
 * -- a page served under `iso-2022-kr`, `hz-gb-2312` or either `iso-2022-cn`
 * parses to the bare `html`/`head`/`body` the tree builder mints from nothing,
 * with not one character of its own -- and the encoder writes nothing at all,
 * so `saveHtml()` answers `""` however much the program appended afterwards
 * and `saveHtmlFile()` truncates its file and answers 0. The standard emits
 * one U+FFFD here; lexbor, which is the oracle, emits none.
 */
#define DOM_ENC_PASS    -1
#define DOM_ENC_REPL    -2
#define DOM_ENC_UTF8     0
#define DOM_ENC_UTF16LE  1
#define DOM_ENC_UTF16BE  2
#define DOM_ENC_CP1252   3
#define DOM_ENC_XUSER    4
#define DOM_ENC_SJIS    -3
#define DOM_ENC_BIG5    -4
#define DOM_ENC_EUCKR   -5
#define DOM_ENC_EUCJP   -6
#define DOM_ENC_GBK     -7
#define DOM_ENC_GB18030 -8
#define DOM_ENC_JIS     -9
#define DOM_ENC_SBCS     5  /* + the index into aDomSbcs[] */
/* windows-1252's 0x80..0x9F; 0xA0..0xFF is the code point of the same value. */
static const unsigned short aDomCp1252[32] = {
	0x20AC,0x0081,0x201A,0x0192,0x201E,0x2026,0x2020,0x2021,
	0x02C6,0x2030,0x0160,0x2039,0x0152,0x008D,0x017D,0x008F,
	0x0090,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,
	0x02DC,0x2122,0x0161,0x203A,0x0153,0x009D,0x017E,0x0178
};
/* The single-byte tables, 0x80..0xFF each; 0 is a cell the standard leaves
 * undefined, which decodes to U+FFFD and which nothing encodes to. */
static const char *const azDomSbcsName[26] = {
	"IBM866","ISO-8859-2","ISO-8859-3","ISO-8859-4","ISO-8859-5","ISO-8859-6",
	"ISO-8859-7","ISO-8859-8","ISO-8859-10","ISO-8859-13","ISO-8859-14",
	"ISO-8859-15","ISO-8859-16","KOI8-R","KOI8-U","macintosh","windows-874",
	"windows-1250","windows-1251","windows-1253","windows-1254","windows-1255",
	"windows-1256","windows-1257","windows-1258","x-mac-cyrillic"
};
static const unsigned short aDomSbcs[26][128] = {
	{ /* IBM866 */
	0x0410,0x0411,0x0412,0x0413,0x0414,0x0415,0x0416,0x0417,
	0x0418,0x0419,0x041A,0x041B,0x041C,0x041D,0x041E,0x041F,
	0x0420,0x0421,0x0422,0x0423,0x0424,0x0425,0x0426,0x0427,
	0x0428,0x0429,0x042A,0x042B,0x042C,0x042D,0x042E,0x042F,
	0x0430,0x0431,0x0432,0x0433,0x0434,0x0435,0x0436,0x0437,
	0x0438,0x0439,0x043A,0x043B,0x043C,0x043D,0x043E,0x043F,
	0x2591,0x2592,0x2593,0x2502,0x2524,0x2561,0x2562,0x2556,
	0x2555,0x2563,0x2551,0x2557,0x255D,0x255C,0x255B,0x2510,
	0x2514,0x2534,0x252C,0x251C,0x2500,0x253C,0x255E,0x255F,
	0x255A,0x2554,0x2569,0x2566,0x2560,0x2550,0x256C,0x2567,
	0x2568,0x2564,0x2565,0x2559,0x2558,0x2552,0x2553,0x256B,
	0x256A,0x2518,0x250C,0x2588,0x2584,0x258C,0x2590,0x2580,
	0x0440,0x0441,0x0442,0x0443,0x0444,0x0445,0x0446,0x0447,
	0x0448,0x0449,0x044A,0x044B,0x044C,0x044D,0x044E,0x044F,
	0x0401,0x0451,0x0404,0x0454,0x0407,0x0457,0x040E,0x045E,
	0x00B0,0x2219,0x00B7,0x221A,0x2116,0x00A4,0x25A0,0x00A0,
	},
	{ /* ISO-8859-2 */
	0x0080,0x0081,0x0082,0x0083,0x0084,0x0085,0x0086,0x0087,
	0x0088,0x0089,0x008A,0x008B,0x008C,0x008D,0x008E,0x008F,
	0x0090,0x0091,0x0092,0x0093,0x0094,0x0095,0x0096,0x0097,
	0x0098,0x0099,0x009A,0x009B,0x009C,0x009D,0x009E,0x009F,
	0x00A0,0x0104,0x02D8,0x0141,0x00A4,0x013D,0x015A,0x00A7,
	0x00A8,0x0160,0x015E,0x0164,0x0179,0x00AD,0x017D,0x017B,
	0x00B0,0x0105,0x02DB,0x0142,0x00B4,0x013E,0x015B,0x02C7,
	0x00B8,0x0161,0x015F,0x0165,0x017A,0x02DD,0x017E,0x017C,
	0x0154,0x00C1,0x00C2,0x0102,0x00C4,0x0139,0x0106,0x00C7,
	0x010C,0x00C9,0x0118,0x00CB,0x011A,0x00CD,0x00CE,0x010E,
	0x0110,0x0143,0x0147,0x00D3,0x00D4,0x0150,0x00D6,0x00D7,
	0x0158,0x016E,0x00DA,0x0170,0x00DC,0x00DD,0x0162,0x00DF,
	0x0155,0x00E1,0x00E2,0x0103,0x00E4,0x013A,0x0107,0x00E7,
	0x010D,0x00E9,0x0119,0x00EB,0x011B,0x00ED,0x00EE,0x010F,
	0x0111,0x0144,0x0148,0x00F3,0x00F4,0x0151,0x00F6,0x00F7,
	0x0159,0x016F,0x00FA,0x0171,0x00FC,0x00FD,0x0163,0x02D9,
	},
	{ /* ISO-8859-3 */
	0x0080,0x0081,0x0082,0x0083,0x0084,0x0085,0x0086,0x0087,
	0x0088,0x0089,0x008A,0x008B,0x008C,0x008D,0x008E,0x008F,
	0x0090,0x0091,0x0092,0x0093,0x0094,0x0095,0x0096,0x0097,
	0x0098,0x0099,0x009A,0x009B,0x009C,0x009D,0x009E,0x009F,
	0x00A0,0x0126,0x02D8,0x00A3,0x00A4,0,0x0124,0x00A7,
	0x00A8,0x0130,0x015E,0x011E,0x0134,0x00AD,0,0x017B,
	0x00B0,0x0127,0x00B2,0x00B3,0x00B4,0x00B5,0x0125,0x00B7,
	0x00B8,0x0131,0x015F,0x011F,0x0135,0x00BD,0,0x017C,
	0x00C0,0x00C1,0x00C2,0,0x00C4,0x010A,0x0108,0x00C7,
	0x00C8,0x00C9,0x00CA,0x00CB,0x00CC,0x00CD,0x00CE,0x00CF,
	0,0x00D1,0x00D2,0x00D3,0x00D4,0x0120,0x00D6,0x00D7,
	0x011C,0x00D9,0x00DA,0x00DB,0x00DC,0x016C,0x015C,0x00DF,
	0x00E0,0x00E1,0x00E2,0,0x00E4,0x010B,0x0109,0x00E7,
	0x00E8,0x00E9,0x00EA,0x00EB,0x00EC,0x00ED,0x00EE,0x00EF,
	0,0x00F1,0x00F2,0x00F3,0x00F4,0x0121,0x00F6,0x00F7,
	0x011D,0x00F9,0x00FA,0x00FB,0x00FC,0x016D,0x015D,0x02D9,
	},
	{ /* ISO-8859-4 */
	0x0080,0x0081,0x0082,0x0083,0x0084,0x0085,0x0086,0x0087,
	0x0088,0x0089,0x008A,0x008B,0x008C,0x008D,0x008E,0x008F,
	0x0090,0x0091,0x0092,0x0093,0x0094,0x0095,0x0096,0x0097,
	0x0098,0x0099,0x009A,0x009B,0x009C,0x009D,0x009E,0x009F,
	0x00A0,0x0104,0x0138,0x0156,0x00A4,0x0128,0x013B,0x00A7,
	0x00A8,0x0160,0x0112,0x0122,0x0166,0x00AD,0x017D,0x00AF,
	0x00B0,0x0105,0x02DB,0x0157,0x00B4,0x0129,0x013C,0x02C7,
	0x00B8,0x0161,0x0113,0x0123,0x0167,0x014A,0x017E,0x014B,
	0x0100,0x00C1,0x00C2,0x00C3,0x00C4,0x00C5,0x00C6,0x012E,
	0x010C,0x00C9,0x0118,0x00CB,0x0116,0x00CD,0x00CE,0x012A,
	0x0110,0x0145,0x014C,0x0136,0x00D4,0x00D5,0x00D6,0x00D7,
	0x00D8,0x0172,0x00DA,0x00DB,0x00DC,0x0168,0x016A,0x00DF,
	0x0101,0x00E1,0x00E2,0x00E3,0x00E4,0x00E5,0x00E6,0x012F,
	0x010D,0x00E9,0x0119,0x00EB,0x0117,0x00ED,0x00EE,0x012B,
	0x0111,0x0146,0x014D,0x0137,0x00F4,0x00F5,0x00F6,0x00F7,
	0x00F8,0x0173,0x00FA,0x00FB,0x00FC,0x0169,0x016B,0x02D9,
	},
	{ /* ISO-8859-5 */
	0x0080,0x0081,0x0082,0x0083,0x0084,0x0085,0x0086,0x0087,
	0x0088,0x0089,0x008A,0x008B,0x008C,0x008D,0x008E,0x008F,
	0x0090,0x0091,0x0092,0x0093,0x0094,0x0095,0x0096,0x0097,
	0x0098,0x0099,0x009A,0x009B,0x009C,0x009D,0x009E,0x009F,
	0x00A0,0x0401,0x0402,0x0403,0x0404,0x0405,0x0406,0x0407,
	0x0408,0x0409,0x040A,0x040B,0x040C,0x00AD,0x040E,0x040F,
	0x0410,0x0411,0x0412,0x0413,0x0414,0x0415,0x0416,0x0417,
	0x0418,0x0419,0x041A,0x041B,0x041C,0x041D,0x041E,0x041F,
	0x0420,0x0421,0x0422,0x0423,0x0424,0x0425,0x0426,0x0427,
	0x0428,0x0429,0x042A,0x042B,0x042C,0x042D,0x042E,0x042F,
	0x0430,0x0431,0x0432,0x0433,0x0434,0x0435,0x0436,0x0437,
	0x0438,0x0439,0x043A,0x043B,0x043C,0x043D,0x043E,0x043F,
	0x0440,0x0441,0x0442,0x0443,0x0444,0x0445,0x0446,0x0447,
	0x0448,0x0449,0x044A,0x044B,0x044C,0x044D,0x044E,0x044F,
	0x2116,0x0451,0x0452,0x0453,0x0454,0x0455,0x0456,0x0457,
	0x0458,0x0459,0x045A,0x045B,0x045C,0x00A7,0x045E,0x045F,
	},
	{ /* ISO-8859-6 */
	0x0080,0x0081,0x0082,0x0083,0x0084,0x0085,0x0086,0x0087,
	0x0088,0x0089,0x008A,0x008B,0x008C,0x008D,0x008E,0x008F,
	0x0090,0x0091,0x0092,0x0093,0x0094,0x0095,0x0096,0x0097,
	0x0098,0x0099,0x009A,0x009B,0x009C,0x009D,0x009E,0x009F,
	0x00A0,0,0,0,0x00A4,0,0,0,
	0,0,0,0,0x060C,0x00AD,0,0,
	0,0,0,0,0,0,0,0,
	0,0,0,0x061B,0,0,0,0x061F,
	0,0x0621,0x0622,0x0623,0x0624,0x0625,0x0626,0x0627,
	0x0628,0x0629,0x062A,0x062B,0x062C,0x062D,0x062E,0x062F,
	0x0630,0x0631,0x0632,0x0633,0x0634,0x0635,0x0636,0x0637,
	0x0638,0x0639,0x063A,0,0,0,0,0,
	0x0640,0x0641,0x0642,0x0643,0x0644,0x0645,0x0646,0x0647,
	0x0648,0x0649,0x064A,0x064B,0x064C,0x064D,0x064E,0x064F,
	0x0650,0x0651,0x0652,0,0,0,0,0,
	0,0,0,0,0,0,0,0,
	},
	{ /* ISO-8859-7 */
	0x0080,0x0081,0x0082,0x0083,0x0084,0x0085,0x0086,0x0087,
	0x0088,0x0089,0x008A,0x008B,0x008C,0x008D,0x008E,0x008F,
	0x0090,0x0091,0x0092,0x0093,0x0094,0x0095,0x0096,0x0097,
	0x0098,0x0099,0x009A,0x009B,0x009C,0x009D,0x009E,0x009F,
	0x00A0,0x2018,0x2019,0x00A3,0x20AC,0x20AF,0x00A6,0x00A7,
	0x00A8,0x00A9,0x037A,0x00AB,0x00AC,0x00AD,0,0x2015,
	0x00B0,0x00B1,0x00B2,0x00B3,0x0384,0x0385,0x0386,0x00B7,
	0x0388,0x0389,0x038A,0x00BB,0x038C,0x00BD,0x038E,0x038F,
	0x0390,0x0391,0x0392,0x0393,0x0394,0x0395,0x0396,0x0397,
	0x0398,0x0399,0x039A,0x039B,0x039C,0x039D,0x039E,0x039F,
	0x03A0,0x03A1,0,0x03A3,0x03A4,0x03A5,0x03A6,0x03A7,
	0x03A8,0x03A9,0x03AA,0x03AB,0x03AC,0x03AD,0x03AE,0x03AF,
	0x03B0,0x03B1,0x03B2,0x03B3,0x03B4,0x03B5,0x03B6,0x03B7,
	0x03B8,0x03B9,0x03BA,0x03BB,0x03BC,0x03BD,0x03BE,0x03BF,
	0x03C0,0x03C1,0x03C2,0x03C3,0x03C4,0x03C5,0x03C6,0x03C7,
	0x03C8,0x03C9,0x03CA,0x03CB,0x03CC,0x03CD,0x03CE,0,
	},
	{ /* ISO-8859-8 */
	0x0080,0x0081,0x0082,0x0083,0x0084,0x0085,0x0086,0x0087,
	0x0088,0x0089,0x008A,0x008B,0x008C,0x008D,0x008E,0x008F,
	0x0090,0x0091,0x0092,0x0093,0x0094,0x0095,0x0096,0x0097,
	0x0098,0x0099,0x009A,0x009B,0x009C,0x009D,0x009E,0x009F,
	0x00A0,0,0x00A2,0x00A3,0x00A4,0x00A5,0x00A6,0x00A7,
	0x00A8,0x00A9,0x00D7,0x00AB,0x00AC,0x00AD,0x00AE,0x00AF,
	0x00B0,0x00B1,0x00B2,0x00B3,0x00B4,0x00B5,0x00B6,0x00B7,
	0x00B8,0x00B9,0x00F7,0x00BB,0x00BC,0x00BD,0x00BE,0,
	0,0,0,0,0,0,0,0,
	0,0,0,0,0,0,0,0,
	0,0,0,0,0,0,0,0,
	0,0,0,0,0,0,0,0x2017,
	0x05D0,0x05D1,0x05D2,0x05D3,0x05D4,0x05D5,0x05D6,0x05D7,
	0x05D8,0x05D9,0x05DA,0x05DB,0x05DC,0x05DD,0x05DE,0x05DF,
	0x05E0,0x05E1,0x05E2,0x05E3,0x05E4,0x05E5,0x05E6,0x05E7,
	0x05E8,0x05E9,0x05EA,0,0,0x200E,0x200F,0,
	},
	{ /* ISO-8859-10 */
	0x0080,0x0081,0x0082,0x0083,0x0084,0x0085,0x0086,0x0087,
	0x0088,0x0089,0x008A,0x008B,0x008C,0x008D,0x008E,0x008F,
	0x0090,0x0091,0x0092,0x0093,0x0094,0x0095,0x0096,0x0097,
	0x0098,0x0099,0x009A,0x009B,0x009C,0x009D,0x009E,0x009F,
	0x00A0,0x0104,0x0112,0x0122,0x012A,0x0128,0x0136,0x00A7,
	0x013B,0x0110,0x0160,0x0166,0x017D,0x00AD,0x016A,0x014A,
	0x00B0,0x0105,0x0113,0x0123,0x012B,0x0129,0x0137,0x00B7,
	0x013C,0x0111,0x0161,0x0167,0x017E,0x2015,0x016B,0x014B,
	0x0100,0x00C1,0x00C2,0x00C3,0x00C4,0x00C5,0x00C6,0x012E,
	0x010C,0x00C9,0x0118,0x00CB,0x0116,0x00CD,0x00CE,0x00CF,
	0x00D0,0x0145,0x014C,0x00D3,0x00D4,0x00D5,0x00D6,0x0168,
	0x00D8,0x0172,0x00DA,0x00DB,0x00DC,0x00DD,0x00DE,0x00DF,
	0x0101,0x00E1,0x00E2,0x00E3,0x00E4,0x00E5,0x00E6,0x012F,
	0x010D,0x00E9,0x0119,0x00EB,0x0117,0x00ED,0x00EE,0x00EF,
	0x00F0,0x0146,0x014D,0x00F3,0x00F4,0x00F5,0x00F6,0x0169,
	0x00F8,0x0173,0x00FA,0x00FB,0x00FC,0x00FD,0x00FE,0x0138,
	},
	{ /* ISO-8859-13 */
	0x0080,0x0081,0x0082,0x0083,0x0084,0x0085,0x0086,0x0087,
	0x0088,0x0089,0x008A,0x008B,0x008C,0x008D,0x008E,0x008F,
	0x0090,0x0091,0x0092,0x0093,0x0094,0x0095,0x0096,0x0097,
	0x0098,0x0099,0x009A,0x009B,0x009C,0x009D,0x009E,0x009F,
	0x00A0,0x201D,0x00A2,0x00A3,0x00A4,0x201E,0x00A6,0x00A7,
	0x00D8,0x00A9,0x0156,0x00AB,0x00AC,0x00AD,0x00AE,0x00C6,
	0x00B0,0x00B1,0x00B2,0x00B3,0x201C,0x00B5,0x00B6,0x00B7,
	0x00F8,0x00B9,0x0157,0x00BB,0x00BC,0x00BD,0x00BE,0x00E6,
	0x0104,0x012E,0x0100,0x0106,0x00C4,0x00C5,0x0118,0x0112,
	0x010C,0x00C9,0x0179,0x0116,0x0122,0x0136,0x012A,0x013B,
	0x0160,0x0143,0x0145,0x00D3,0x014C,0x00D5,0x00D6,0x00D7,
	0x0172,0x0141,0x015A,0x016A,0x00DC,0x017B,0x017D,0x00DF,
	0x0105,0x012F,0x0101,0x0107,0x00E4,0x00E5,0x0119,0x0113,
	0x010D,0x00E9,0x017A,0x0117,0x0123,0x0137,0x012B,0x013C,
	0x0161,0x0144,0x0146,0x00F3,0x014D,0x00F5,0x00F6,0x00F7,
	0x0173,0x0142,0x015B,0x016B,0x00FC,0x017C,0x017E,0x2019,
	},
	{ /* ISO-8859-14 */
	0x0080,0x0081,0x0082,0x0083,0x0084,0x0085,0x0086,0x0087,
	0x0088,0x0089,0x008A,0x008B,0x008C,0x008D,0x008E,0x008F,
	0x0090,0x0091,0x0092,0x0093,0x0094,0x0095,0x0096,0x0097,
	0x0098,0x0099,0x009A,0x009B,0x009C,0x009D,0x009E,0x009F,
	0x00A0,0x1E02,0x1E03,0x00A3,0x010A,0x010B,0x1E0A,0x00A7,
	0x1E80,0x00A9,0x1E82,0x1E0B,0x1EF2,0x00AD,0x00AE,0x0178,
	0x1E1E,0x1E1F,0x0120,0x0121,0x1E40,0x1E41,0x00B6,0x1E56,
	0x1E81,0x1E57,0x1E83,0x1E60,0x1EF3,0x1E84,0x1E85,0x1E61,
	0x00C0,0x00C1,0x00C2,0x00C3,0x00C4,0x00C5,0x00C6,0x00C7,
	0x00C8,0x00C9,0x00CA,0x00CB,0x00CC,0x00CD,0x00CE,0x00CF,
	0x0174,0x00D1,0x00D2,0x00D3,0x00D4,0x00D5,0x00D6,0x1E6A,
	0x00D8,0x00D9,0x00DA,0x00DB,0x00DC,0x00DD,0x0176,0x00DF,
	0x00E0,0x00E1,0x00E2,0x00E3,0x00E4,0x00E5,0x00E6,0x00E7,
	0x00E8,0x00E9,0x00EA,0x00EB,0x00EC,0x00ED,0x00EE,0x00EF,
	0x0175,0x00F1,0x00F2,0x00F3,0x00F4,0x00F5,0x00F6,0x1E6B,
	0x00F8,0x00F9,0x00FA,0x00FB,0x00FC,0x00FD,0x0177,0x00FF,
	},
	{ /* ISO-8859-15 */
	0x0080,0x0081,0x0082,0x0083,0x0084,0x0085,0x0086,0x0087,
	0x0088,0x0089,0x008A,0x008B,0x008C,0x008D,0x008E,0x008F,
	0x0090,0x0091,0x0092,0x0093,0x0094,0x0095,0x0096,0x0097,
	0x0098,0x0099,0x009A,0x009B,0x009C,0x009D,0x009E,0x009F,
	0x00A0,0x00A1,0x00A2,0x00A3,0x20AC,0x00A5,0x0160,0x00A7,
	0x0161,0x00A9,0x00AA,0x00AB,0x00AC,0x00AD,0x00AE,0x00AF,
	0x00B0,0x00B1,0x00B2,0x00B3,0x017D,0x00B5,0x00B6,0x00B7,
	0x017E,0x00B9,0x00BA,0x00BB,0x0152,0x0153,0x0178,0x00BF,
	0x00C0,0x00C1,0x00C2,0x00C3,0x00C4,0x00C5,0x00C6,0x00C7,
	0x00C8,0x00C9,0x00CA,0x00CB,0x00CC,0x00CD,0x00CE,0x00CF,
	0x00D0,0x00D1,0x00D2,0x00D3,0x00D4,0x00D5,0x00D6,0x00D7,
	0x00D8,0x00D9,0x00DA,0x00DB,0x00DC,0x00DD,0x00DE,0x00DF,
	0x00E0,0x00E1,0x00E2,0x00E3,0x00E4,0x00E5,0x00E6,0x00E7,
	0x00E8,0x00E9,0x00EA,0x00EB,0x00EC,0x00ED,0x00EE,0x00EF,
	0x00F0,0x00F1,0x00F2,0x00F3,0x00F4,0x00F5,0x00F6,0x00F7,
	0x00F8,0x00F9,0x00FA,0x00FB,0x00FC,0x00FD,0x00FE,0x00FF,
	},
	{ /* ISO-8859-16 */
	0x0080,0x0081,0x0082,0x0083,0x0084,0x0085,0x0086,0x0087,
	0x0088,0x0089,0x008A,0x008B,0x008C,0x008D,0x008E,0x008F,
	0x0090,0x0091,0x0092,0x0093,0x0094,0x0095,0x0096,0x0097,
	0x0098,0x0099,0x009A,0x009B,0x009C,0x009D,0x009E,0x009F,
	0x00A0,0x0104,0x0105,0x0141,0x20AC,0x201E,0x0160,0x00A7,
	0x0161,0x00A9,0x0218,0x00AB,0x0179,0x00AD,0x017A,0x017B,
	0x00B0,0x00B1,0x010C,0x0142,0x017D,0x201D,0x00B6,0x00B7,
	0x017E,0x010D,0x0219,0x00BB,0x0152,0x0153,0x0178,0x017C,
	0x00C0,0x00C1,0x00C2,0x0102,0x00C4,0x0106,0x00C6,0x00C7,
	0x00C8,0x00C9,0x00CA,0x00CB,0x00CC,0x00CD,0x00CE,0x00CF,
	0x0110,0x0143,0x00D2,0x00D3,0x00D4,0x0150,0x00D6,0x015A,
	0x0170,0x00D9,0x00DA,0x00DB,0x00DC,0x0118,0x021A,0x00DF,
	0x00E0,0x00E1,0x00E2,0x0103,0x00E4,0x0107,0x00E6,0x00E7,
	0x00E8,0x00E9,0x00EA,0x00EB,0x00EC,0x00ED,0x00EE,0x00EF,
	0x0111,0x0144,0x00F2,0x00F3,0x00F4,0x0151,0x00F6,0x015B,
	0x0171,0x00F9,0x00FA,0x00FB,0x00FC,0x0119,0x021B,0x00FF,
	},
	{ /* KOI8-R */
	0x2500,0x2502,0x250C,0x2510,0x2514,0x2518,0x251C,0x2524,
	0x252C,0x2534,0x253C,0x2580,0x2584,0x2588,0x258C,0x2590,
	0x2591,0x2592,0x2593,0x2320,0x25A0,0x2219,0x221A,0x2248,
	0x2264,0x2265,0x00A0,0x2321,0x00B0,0x00B2,0x00B7,0x00F7,
	0x2550,0x2551,0x2552,0x0451,0x2553,0x2554,0x2555,0x2556,
	0x2557,0x2558,0x2559,0x255A,0x255B,0x255C,0x255D,0x255E,
	0x255F,0x2560,0x2561,0x0401,0x2562,0x2563,0x2564,0x2565,
	0x2566,0x2567,0x2568,0x2569,0x256A,0x256B,0x256C,0x00A9,
	0x044E,0x0430,0x0431,0x0446,0x0434,0x0435,0x0444,0x0433,
	0x0445,0x0438,0x0439,0x043A,0x043B,0x043C,0x043D,0x043E,
	0x043F,0x044F,0x0440,0x0441,0x0442,0x0443,0x0436,0x0432,
	0x044C,0x044B,0x0437,0x0448,0x044D,0x0449,0x0447,0x044A,
	0x042E,0x0410,0x0411,0x0426,0x0414,0x0415,0x0424,0x0413,
	0x0425,0x0418,0x0419,0x041A,0x041B,0x041C,0x041D,0x041E,
	0x041F,0x042F,0x0420,0x0421,0x0422,0x0423,0x0416,0x0412,
	0x042C,0x042B,0x0417,0x0428,0x042D,0x0429,0x0427,0x042A,
	},
	{ /* KOI8-U */
	0x2500,0x2502,0x250C,0x2510,0x2514,0x2518,0x251C,0x2524,
	0x252C,0x2534,0x253C,0x2580,0x2584,0x2588,0x258C,0x2590,
	0x2591,0x2592,0x2593,0x2320,0x25A0,0x2219,0x221A,0x2248,
	0x2264,0x2265,0x00A0,0x2321,0x00B0,0x00B2,0x00B7,0x00F7,
	0x2550,0x2551,0x2552,0x0451,0x0454,0x2554,0x0456,0x0457,
	0x2557,0x2558,0x2559,0x255A,0x255B,0x0491,0x045E,0x255E,
	0x255F,0x2560,0x2561,0x0401,0x0404,0x2563,0x0406,0x0407,
	0x2566,0x2567,0x2568,0x2569,0x256A,0x0490,0x040E,0x00A9,
	0x044E,0x0430,0x0431,0x0446,0x0434,0x0435,0x0444,0x0433,
	0x0445,0x0438,0x0439,0x043A,0x043B,0x043C,0x043D,0x043E,
	0x043F,0x044F,0x0440,0x0441,0x0442,0x0443,0x0436,0x0432,
	0x044C,0x044B,0x0437,0x0448,0x044D,0x0449,0x0447,0x044A,
	0x042E,0x0410,0x0411,0x0426,0x0414,0x0415,0x0424,0x0413,
	0x0425,0x0418,0x0419,0x041A,0x041B,0x041C,0x041D,0x041E,
	0x041F,0x042F,0x0420,0x0421,0x0422,0x0423,0x0416,0x0412,
	0x042C,0x042B,0x0417,0x0428,0x042D,0x0429,0x0427,0x042A,
	},
	{ /* macintosh */
	0x00C4,0x00C5,0x00C7,0x00C9,0x00D1,0x00D6,0x00DC,0x00E1,
	0x00E0,0x00E2,0x00E4,0x00E3,0x00E5,0x00E7,0x00E9,0x00E8,
	0x00EA,0x00EB,0x00ED,0x00EC,0x00EE,0x00EF,0x00F1,0x00F3,
	0x00F2,0x00F4,0x00F6,0x00F5,0x00FA,0x00F9,0x00FB,0x00FC,
	0x2020,0x00B0,0x00A2,0x00A3,0x00A7,0x2022,0x00B6,0x00DF,
	0x00AE,0x00A9,0x2122,0x00B4,0x00A8,0x2260,0x00C6,0x00D8,
	0x221E,0x00B1,0x2264,0x2265,0x00A5,0x00B5,0x2202,0x2211,
	0x220F,0x03C0,0x222B,0x00AA,0x00BA,0x03A9,0x00E6,0x00F8,
	0x00BF,0x00A1,0x00AC,0x221A,0x0192,0x2248,0x2206,0x00AB,
	0x00BB,0x2026,0x00A0,0x00C0,0x00C3,0x00D5,0x0152,0x0153,
	0x2013,0x2014,0x201C,0x201D,0x2018,0x2019,0x00F7,0x25CA,
	0x00FF,0x0178,0x2044,0x20AC,0x2039,0x203A,0xFB01,0xFB02,
	0x2021,0x00B7,0x201A,0x201E,0x2030,0x00C2,0x00CA,0x00C1,
	0x00CB,0x00C8,0x00CD,0x00CE,0x00CF,0x00CC,0x00D3,0x00D4,
	0xF8FF,0x00D2,0x00DA,0x00DB,0x00D9,0x0131,0x02C6,0x02DC,
	0x00AF,0x02D8,0x02D9,0x02DA,0x00B8,0x02DD,0x02DB,0x02C7,
	},
	{ /* windows-874 */
	0x20AC,0x0081,0x0082,0x0083,0x0084,0x2026,0x0086,0x0087,
	0x0088,0x0089,0x008A,0x008B,0x008C,0x008D,0x008E,0x008F,
	0x0090,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,
	0x0098,0x0099,0x009A,0x009B,0x009C,0x009D,0x009E,0x009F,
	0x00A0,0x0E01,0x0E02,0x0E03,0x0E04,0x0E05,0x0E06,0x0E07,
	0x0E08,0x0E09,0x0E0A,0x0E0B,0x0E0C,0x0E0D,0x0E0E,0x0E0F,
	0x0E10,0x0E11,0x0E12,0x0E13,0x0E14,0x0E15,0x0E16,0x0E17,
	0x0E18,0x0E19,0x0E1A,0x0E1B,0x0E1C,0x0E1D,0x0E1E,0x0E1F,
	0x0E20,0x0E21,0x0E22,0x0E23,0x0E24,0x0E25,0x0E26,0x0E27,
	0x0E28,0x0E29,0x0E2A,0x0E2B,0x0E2C,0x0E2D,0x0E2E,0x0E2F,
	0x0E30,0x0E31,0x0E32,0x0E33,0x0E34,0x0E35,0x0E36,0x0E37,
	0x0E38,0x0E39,0x0E3A,0,0,0,0,0x0E3F,
	0x0E40,0x0E41,0x0E42,0x0E43,0x0E44,0x0E45,0x0E46,0x0E47,
	0x0E48,0x0E49,0x0E4A,0x0E4B,0x0E4C,0x0E4D,0x0E4E,0x0E4F,
	0x0E50,0x0E51,0x0E52,0x0E53,0x0E54,0x0E55,0x0E56,0x0E57,
	0x0E58,0x0E59,0x0E5A,0x0E5B,0,0,0,0,
	},
	{ /* windows-1250 */
	0x20AC,0x0081,0x201A,0x0083,0x201E,0x2026,0x2020,0x2021,
	0x0088,0x2030,0x0160,0x2039,0x015A,0x0164,0x017D,0x0179,
	0x0090,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,
	0x0098,0x2122,0x0161,0x203A,0x015B,0x0165,0x017E,0x017A,
	0x00A0,0x02C7,0x02D8,0x0141,0x00A4,0x0104,0x00A6,0x00A7,
	0x00A8,0x00A9,0x015E,0x00AB,0x00AC,0x00AD,0x00AE,0x017B,
	0x00B0,0x00B1,0x02DB,0x0142,0x00B4,0x00B5,0x00B6,0x00B7,
	0x00B8,0x0105,0x015F,0x00BB,0x013D,0x02DD,0x013E,0x017C,
	0x0154,0x00C1,0x00C2,0x0102,0x00C4,0x0139,0x0106,0x00C7,
	0x010C,0x00C9,0x0118,0x00CB,0x011A,0x00CD,0x00CE,0x010E,
	0x0110,0x0143,0x0147,0x00D3,0x00D4,0x0150,0x00D6,0x00D7,
	0x0158,0x016E,0x00DA,0x0170,0x00DC,0x00DD,0x0162,0x00DF,
	0x0155,0x00E1,0x00E2,0x0103,0x00E4,0x013A,0x0107,0x00E7,
	0x010D,0x00E9,0x0119,0x00EB,0x011B,0x00ED,0x00EE,0x010F,
	0x0111,0x0144,0x0148,0x00F3,0x00F4,0x0151,0x00F6,0x00F7,
	0x0159,0x016F,0x00FA,0x0171,0x00FC,0x00FD,0x0163,0x02D9,
	},
	{ /* windows-1251 */
	0x0402,0x0403,0x201A,0x0453,0x201E,0x2026,0x2020,0x2021,
	0x20AC,0x2030,0x0409,0x2039,0x040A,0x040C,0x040B,0x040F,
	0x0452,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,
	0x0098,0x2122,0x0459,0x203A,0x045A,0x045C,0x045B,0x045F,
	0x00A0,0x040E,0x045E,0x0408,0x00A4,0x0490,0x00A6,0x00A7,
	0x0401,0x00A9,0x0404,0x00AB,0x00AC,0x00AD,0x00AE,0x0407,
	0x00B0,0x00B1,0x0406,0x0456,0x0491,0x00B5,0x00B6,0x00B7,
	0x0451,0x2116,0x0454,0x00BB,0x0458,0x0405,0x0455,0x0457,
	0x0410,0x0411,0x0412,0x0413,0x0414,0x0415,0x0416,0x0417,
	0x0418,0x0419,0x041A,0x041B,0x041C,0x041D,0x041E,0x041F,
	0x0420,0x0421,0x0422,0x0423,0x0424,0x0425,0x0426,0x0427,
	0x0428,0x0429,0x042A,0x042B,0x042C,0x042D,0x042E,0x042F,
	0x0430,0x0431,0x0432,0x0433,0x0434,0x0435,0x0436,0x0437,
	0x0438,0x0439,0x043A,0x043B,0x043C,0x043D,0x043E,0x043F,
	0x0440,0x0441,0x0442,0x0443,0x0444,0x0445,0x0446,0x0447,
	0x0448,0x0449,0x044A,0x044B,0x044C,0x044D,0x044E,0x044F,
	},
	{ /* windows-1253 */
	0x20AC,0x0081,0x201A,0x0192,0x201E,0x2026,0x2020,0x2021,
	0x0088,0x2030,0x008A,0x2039,0x008C,0x008D,0x008E,0x008F,
	0x0090,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,
	0x0098,0x2122,0x009A,0x203A,0x009C,0x009D,0x009E,0x009F,
	0x00A0,0x0385,0x0386,0x00A3,0x00A4,0x00A5,0x00A6,0x00A7,
	0x00A8,0x00A9,0,0x00AB,0x00AC,0x00AD,0x00AE,0x2015,
	0x00B0,0x00B1,0x00B2,0x00B3,0x0384,0x00B5,0x00B6,0x00B7,
	0x0388,0x0389,0x038A,0x00BB,0x038C,0x00BD,0x038E,0x038F,
	0x0390,0x0391,0x0392,0x0393,0x0394,0x0395,0x0396,0x0397,
	0x0398,0x0399,0x039A,0x039B,0x039C,0x039D,0x039E,0x039F,
	0x03A0,0x03A1,0,0x03A3,0x03A4,0x03A5,0x03A6,0x03A7,
	0x03A8,0x03A9,0x03AA,0x03AB,0x03AC,0x03AD,0x03AE,0x03AF,
	0x03B0,0x03B1,0x03B2,0x03B3,0x03B4,0x03B5,0x03B6,0x03B7,
	0x03B8,0x03B9,0x03BA,0x03BB,0x03BC,0x03BD,0x03BE,0x03BF,
	0x03C0,0x03C1,0x03C2,0x03C3,0x03C4,0x03C5,0x03C6,0x03C7,
	0x03C8,0x03C9,0x03CA,0x03CB,0x03CC,0x03CD,0x03CE,0,
	},
	{ /* windows-1254 */
	0x20AC,0x0081,0x201A,0x0192,0x201E,0x2026,0x2020,0x2021,
	0x02C6,0x2030,0x0160,0x2039,0x0152,0x008D,0x008E,0x008F,
	0x0090,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,
	0x02DC,0x2122,0x0161,0x203A,0x0153,0x009D,0x009E,0x0178,
	0x00A0,0x00A1,0x00A2,0x00A3,0x00A4,0x00A5,0x00A6,0x00A7,
	0x00A8,0x00A9,0x00AA,0x00AB,0x00AC,0x00AD,0x00AE,0x00AF,
	0x00B0,0x00B1,0x00B2,0x00B3,0x00B4,0x00B5,0x00B6,0x00B7,
	0x00B8,0x00B9,0x00BA,0x00BB,0x00BC,0x00BD,0x00BE,0x00BF,
	0x00C0,0x00C1,0x00C2,0x00C3,0x00C4,0x00C5,0x00C6,0x00C7,
	0x00C8,0x00C9,0x00CA,0x00CB,0x00CC,0x00CD,0x00CE,0x00CF,
	0x011E,0x00D1,0x00D2,0x00D3,0x00D4,0x00D5,0x00D6,0x00D7,
	0x00D8,0x00D9,0x00DA,0x00DB,0x00DC,0x0130,0x015E,0x00DF,
	0x00E0,0x00E1,0x00E2,0x00E3,0x00E4,0x00E5,0x00E6,0x00E7,
	0x00E8,0x00E9,0x00EA,0x00EB,0x00EC,0x00ED,0x00EE,0x00EF,
	0x011F,0x00F1,0x00F2,0x00F3,0x00F4,0x00F5,0x00F6,0x00F7,
	0x00F8,0x00F9,0x00FA,0x00FB,0x00FC,0x0131,0x015F,0x00FF,
	},
	{ /* windows-1255 */
	0x20AC,0x0081,0x201A,0x0192,0x201E,0x2026,0x2020,0x2021,
	0x02C6,0x2030,0x008A,0x2039,0x008C,0x008D,0x008E,0x008F,
	0x0090,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,
	0x02DC,0x2122,0x009A,0x203A,0x009C,0x009D,0x009E,0x009F,
	0x00A0,0x00A1,0x00A2,0x00A3,0x20AA,0x00A5,0x00A6,0x00A7,
	0x00A8,0x00A9,0x00D7,0x00AB,0x00AC,0x00AD,0x00AE,0x00AF,
	0x00B0,0x00B1,0x00B2,0x00B3,0x00B4,0x00B5,0x00B6,0x00B7,
	0x00B8,0x00B9,0x00F7,0x00BB,0x00BC,0x00BD,0x00BE,0x00BF,
	0x05B0,0x05B1,0x05B2,0x05B3,0x05B4,0x05B5,0x05B6,0x05B7,
	0x05B8,0x05B9,0x05BA,0x05BB,0x05BC,0x05BD,0x05BE,0x05BF,
	0x05C0,0x05C1,0x05C2,0x05C3,0x05F0,0x05F1,0x05F2,0x05F3,
	0x05F4,0,0,0,0,0,0,0,
	0x05D0,0x05D1,0x05D2,0x05D3,0x05D4,0x05D5,0x05D6,0x05D7,
	0x05D8,0x05D9,0x05DA,0x05DB,0x05DC,0x05DD,0x05DE,0x05DF,
	0x05E0,0x05E1,0x05E2,0x05E3,0x05E4,0x05E5,0x05E6,0x05E7,
	0x05E8,0x05E9,0x05EA,0,0,0x200E,0x200F,0,
	},
	{ /* windows-1256 */
	0x20AC,0x067E,0x201A,0x0192,0x201E,0x2026,0x2020,0x2021,
	0x02C6,0x2030,0x0679,0x2039,0x0152,0x0686,0x0698,0x0688,
	0x06AF,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,
	0x06A9,0x2122,0x0691,0x203A,0x0153,0x200C,0x200D,0x06BA,
	0x00A0,0x060C,0x00A2,0x00A3,0x00A4,0x00A5,0x00A6,0x00A7,
	0x00A8,0x00A9,0x06BE,0x00AB,0x00AC,0x00AD,0x00AE,0x00AF,
	0x00B0,0x00B1,0x00B2,0x00B3,0x00B4,0x00B5,0x00B6,0x00B7,
	0x00B8,0x00B9,0x061B,0x00BB,0x00BC,0x00BD,0x00BE,0x061F,
	0x06C1,0x0621,0x0622,0x0623,0x0624,0x0625,0x0626,0x0627,
	0x0628,0x0629,0x062A,0x062B,0x062C,0x062D,0x062E,0x062F,
	0x0630,0x0631,0x0632,0x0633,0x0634,0x0635,0x0636,0x00D7,
	0x0637,0x0638,0x0639,0x063A,0x0640,0x0641,0x0642,0x0643,
	0x00E0,0x0644,0x00E2,0x0645,0x0646,0x0647,0x0648,0x00E7,
	0x00E8,0x00E9,0x00EA,0x00EB,0x0649,0x064A,0x00EE,0x00EF,
	0x064B,0x064C,0x064D,0x064E,0x00F4,0x064F,0x0650,0x00F7,
	0x0651,0x00F9,0x0652,0x00FB,0x00FC,0x200E,0x200F,0x06D2,
	},
	{ /* windows-1257 */
	0x20AC,0x0081,0x201A,0x0083,0x201E,0x2026,0x2020,0x2021,
	0x0088,0x2030,0x008A,0x2039,0x008C,0x00A8,0x02C7,0x00B8,
	0x0090,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,
	0x0098,0x2122,0x009A,0x203A,0x009C,0x00AF,0x02DB,0x009F,
	0x00A0,0,0x00A2,0x00A3,0x00A4,0,0x00A6,0x00A7,
	0x00D8,0x00A9,0x0156,0x00AB,0x00AC,0x00AD,0x00AE,0x00C6,
	0x00B0,0x00B1,0x00B2,0x00B3,0x00B4,0x00B5,0x00B6,0x00B7,
	0x00F8,0x00B9,0x0157,0x00BB,0x00BC,0x00BD,0x00BE,0x00E6,
	0x0104,0x012E,0x0100,0x0106,0x00C4,0x00C5,0x0118,0x0112,
	0x010C,0x00C9,0x0179,0x0116,0x0122,0x0136,0x012A,0x013B,
	0x0160,0x0143,0x0145,0x00D3,0x014C,0x00D5,0x00D6,0x00D7,
	0x0172,0x0141,0x015A,0x016A,0x00DC,0x017B,0x017D,0x00DF,
	0x0105,0x012F,0x0101,0x0107,0x00E4,0x00E5,0x0119,0x0113,
	0x010D,0x00E9,0x017A,0x0117,0x0123,0x0137,0x012B,0x013C,
	0x0161,0x0144,0x0146,0x00F3,0x014D,0x00F5,0x00F6,0x00F7,
	0x0173,0x0142,0x015B,0x016B,0x00FC,0x017C,0x017E,0x02D9,
	},
	{ /* windows-1258 */
	0x20AC,0x0081,0x201A,0x0192,0x201E,0x2026,0x2020,0x2021,
	0x02C6,0x2030,0x008A,0x2039,0x0152,0x008D,0x008E,0x008F,
	0x0090,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,
	0x02DC,0x2122,0x009A,0x203A,0x0153,0x009D,0x009E,0x0178,
	0x00A0,0x00A1,0x00A2,0x00A3,0x00A4,0x00A5,0x00A6,0x00A7,
	0x00A8,0x00A9,0x00AA,0x00AB,0x00AC,0x00AD,0x00AE,0x00AF,
	0x00B0,0x00B1,0x00B2,0x00B3,0x00B4,0x00B5,0x00B6,0x00B7,
	0x00B8,0x00B9,0x00BA,0x00BB,0x00BC,0x00BD,0x00BE,0x00BF,
	0x00C0,0x00C1,0x00C2,0x0102,0x00C4,0x00C5,0x00C6,0x00C7,
	0x00C8,0x00C9,0x00CA,0x00CB,0x0300,0x00CD,0x00CE,0x00CF,
	0x0110,0x00D1,0x0309,0x00D3,0x00D4,0x01A0,0x00D6,0x00D7,
	0x00D8,0x00D9,0x00DA,0x00DB,0x00DC,0x01AF,0x0303,0x00DF,
	0x00E0,0x00E1,0x00E2,0x0103,0x00E4,0x00E5,0x00E6,0x00E7,
	0x00E8,0x00E9,0x00EA,0x00EB,0x0301,0x00ED,0x00EE,0x00EF,
	0x0111,0x00F1,0x0323,0x00F3,0x00F4,0x01A1,0x00F6,0x00F7,
	0x00F8,0x00F9,0x00FA,0x00FB,0x00FC,0x01B0,0x20AB,0x00FF,
	},
	{ /* x-mac-cyrillic */
	0x0410,0x0411,0x0412,0x0413,0x0414,0x0415,0x0416,0x0417,
	0x0418,0x0419,0x041A,0x041B,0x041C,0x041D,0x041E,0x041F,
	0x0420,0x0421,0x0422,0x0423,0x0424,0x0425,0x0426,0x0427,
	0x0428,0x0429,0x042A,0x042B,0x042C,0x042D,0x042E,0x042F,
	0x2020,0x00B0,0x0490,0x00A3,0x00A7,0x2022,0x00B6,0x0406,
	0x00AE,0x00A9,0x2122,0x0402,0x0452,0x2260,0x0403,0x0453,
	0x221E,0x00B1,0x2264,0x2265,0x0456,0x00B5,0x0491,0x0408,
	0x0404,0x0454,0x0407,0x0457,0x0409,0x0459,0x040A,0x045A,
	0x0458,0x0405,0x00AC,0x221A,0x0192,0x2248,0x2206,0x00AB,
	0x00BB,0x2026,0x00A0,0x040B,0x045B,0x040C,0x045C,0x0455,
	0x2013,0x2014,0x201C,0x201D,0x2018,0x2019,0x00F7,0x201E,
	0x040E,0x045E,0x040F,0x045F,0x2116,0x0401,0x0451,0x044F,
	0x0430,0x0431,0x0432,0x0433,0x0434,0x0435,0x0436,0x0437,
	0x0438,0x0439,0x043A,0x043B,0x043C,0x043D,0x043E,0x043F,
	0x0440,0x0441,0x0442,0x0443,0x0444,0x0445,0x0446,0x0447,
	0x0448,0x0449,0x044A,0x044B,0x044C,0x044D,0x044E,0x20AC,
	},
};
#include "vm_dom_sjis.h"
/*
 * Shift_JIS, both framings of the one index. The cell a lead and a trail byte
 * name is the standard's pointer arithmetic -- two lead ranges with an offset
 * each, a trail numbering that steps over 0x7F -- and the tables it indexes are
 * php's own, swept one direction at a time because php's two directions do not
 * hold the same characters.
 */
static int DomSjisPtr(int iLead,int iTrail)
{
	int iOff,iLo;
	if( iTrail < 0x40 || iTrail > 0xFC || iTrail == 0x7F ){
		return -1;
	}
	iOff = iTrail < 0x7F ? 0x40 : 0x41;
	iLo  = iLead < 0xA0 ? 0x81 : 0xC1;
	return (iLead - iLo) * 188 + iTrail - iOff;
}
/* The cell a code point is written to, or -1 where the encoder has none.
 * Ordered by code point, so this is a binary search over a table with no
 * duplicate keys: where php's index carries a character in two cells it
 * encodes to the first, and the generator asserts that before emitting. */
static int DomSjisFromUni(sxu32 cp)
{
	int iLo = 0,iHi = PH7_DOM_SJIS_ENC - 1;
	if( cp > 0xFFFF ){
		return -1;
	}
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		sxu32 u = (sxu32)aDomSjisEncCp[iMid];
		if( u == cp ){
			return (int)aDomSjisEncPtr[iMid];
		}
		if( u < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return -1;
}
#include "vm_dom_dbcs.h"
#include "vm_dom_eucjp.h"
#include "vm_dom_iso2022jp.h"
/*
 * The code sets ISO-2022-JP's escapes select. Three of them hold single bytes
 * and the fourth holds pairs; the decoder reads all four and the encoder writes
 * only three, because nothing makes it choose the katakana set -- a half-width
 * katakana character is spelled as its full-width cell in the pair set instead.
 */
#define DOM_JIS_ASCII 0
#define DOM_JIS_ROMAN 1
#define DOM_JIS_PAIR  2
#define DOM_JIS_KATA  3
#define DOM_JIS_L0    0x21              /* the pair set's lead and trail */
#define DOM_JIS_L1    0x7E              /* window, swept rather than assumed */
#define DOM_JIS_COLS  (DOM_JIS_L1 - DOM_JIS_L0 + 1)
/* The character a pair names, or 0 where php answers U+FFFD for it. */
static sxu32 DomJisCell(int iLead,int iTrail)
{
	if( iLead < DOM_JIS_L0 || iLead > DOM_JIS_L1
	 || iTrail < DOM_JIS_L0 || iTrail > DOM_JIS_L1 ){
		return 0;
	}
	return (sxu32)aDomJisCell[(iLead - DOM_JIS_L0) * DOM_JIS_COLS
		+ iTrail - DOM_JIS_L0];
}
/* The pair a code point is written as, or -1 where php has none. The table is
 * ordered by code point and holds no duplicate key, so this is a binary
 * search; more code points reach a cell than the cell table has cells,
 * because php folds the half-width katakana and a second minus sign onto
 * cells of their own. */
static int DomJisFromUni(sxu32 cp)
{
	int iLo = 0,iHi = PH7_DOM_JIS_ENC - 1;
	if( cp > 0xFFFF ){
		return -1;
	}
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		sxu32 u = (sxu32)aDomJisEncCp[iMid];
		if( u == cp ){
			return (int)aDomJisEncB[iMid];
		}
		if( u < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return -1;
}
/*
 * A byte-indexed framing: a byte either stands for a character on its own or
 * opens a longer sequence, and that sequence names a cell directly by its
 * bytes. EUC-KR is the plain two-byte case; EUC-JP adds a THIRD byte behind
 * one lead (0x8F, `iWide`), whose cell comes out of a second table indexed the
 * same way by the second and third bytes. Both faces are tables php was swept
 * for -- including WHICH bytes open a sequence, because php's lead set has
 * already been caught not being the standard's on an encoding of this shape,
 * and including the two directions separately, because EUC-JP decodes 6067
 * cells it cannot encode one of.
 *
 * Only a name whose every character is one cell or one byte belongs here.
 * Big5 is a pair table too but not this one -- its cells reach past the BMP --
 * and GBK and gb18030 add a FOUR-byte sequence to the pair, so both are cut
 * and read separately, below.
 */
#define DOM_DBCS_ROWS 126               /* the leads 0x81..0xFE */
#define DOM_DBCS_COLS 191               /* the trails 0x40..0xFE */
typedef struct dom_dbcs_tab dom_dbcs_tab;
struct dom_dbcs_tab {
	const sxu16 *aByte;                 /* what 0x80..0xFF answers alone */
	const sxu16 *aCell;                 /* the pair table, row-major */
	const sxu16 *aAux;                  /* the three-byte table, or null */
	int iWide;                          /* the lead aAux sits behind, or 0 */
	int iRow0,iRow1;                    /* the middle bytes that lead accepts */
	const sxu16 *aEncCp;                /* the encoder, by code point */
	const sxu16 *aEncB;                 /* the byte, or lead<<8|trail */
	int nEnc;
};
static const dom_dbcs_tab aDomDbcs[] = {
	{ aDomEuckrByte,aDomEuckrCell,0,0,0,0,
	  aDomEuckrEncCp,aDomEuckrEncB,PH7_DOM_EUCKR_ENC },
	{ aDomEucjpByte,aDomEucjpCell,aDomEucjpAux,PH7_DOM_EUCJP_WIDE,
	  PH7_DOM_EUCJP_ROW0,PH7_DOM_EUCJP_ROW1,
	  aDomEucjpEncCp,aDomEucjpEncB,PH7_DOM_EUCJP_ENC },
};
#define DOM_DBCS_TAB(e) (&aDomDbcs[DOM_ENC_EUCKR - (e)])
/* The bytes a code point is written as, or -1 where the encoder has none. The
 * table is ordered by code point and holds no duplicate key, so this is a
 * binary search; an answer below 0x100 is a single byte. */
static int DomDbcsFromUni(const dom_dbcs_tab *pTab,sxu32 cp)
{
	int iLo = 0,iHi = pTab->nEnc - 1;
	if( cp > 0xFFFF ){
		return -1;
	}
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		sxu32 u = (sxu32)pTab->aEncCp[iMid];
		if( u == cp ){
			return (int)pTab->aEncB[iMid];
		}
		if( u < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return -1;
}
#include "vm_dom_big5.h"
/*
 * Big5, which is neither of the two framings above. Every byte of 0x81..0xFE
 * opens a pair and nothing above ASCII stands for a character alone, so there
 * is no byte table; but 1717 of its cells do not fit the plain index's sxu16,
 * 1713 standing for a supplementary code point and four for TWO code points,
 * and those live in a side table the cell marks with 0xFFFF. The encoder is
 * two tables for the same reason -- and it is the swept one, not an inversion
 * of the decoder: 1713 cells decode to a supplementary code point where only
 * 291 of them encode back.
 */
static int DomBig5Ex(int k)
{
	int iLo = 0,iHi = PH7_DOM_BIG5_EX - 1;
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		int x = (int)aDomBig5ExIdx[iMid];
		if( x == k ){
			return iMid;
		}
		if( x < k ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return -1;
}
/* The pair a code point is written as, or -1 where the encoder has none. Both
 * halves are ordered by code point and hold no duplicate key, so each is a
 * binary search; which half answers is the code point's plane. */
static int DomBig5FromUni(sxu32 cp)
{
	const sxu32 *aCp = 0;
	const sxu16 *aB = 0;
	int iLo = 0,iHi;
	if( cp > 0xFFFF ){
		if( cp > 0x10FFFF ){
			return -1;
		}
		iHi = PH7_DOM_BIG5_SUP - 1;
		aCp = aDomBig5SupCp;
		aB  = aDomBig5SupB;
	}else{
		iHi = PH7_DOM_BIG5_ENC - 1;
		aB  = aDomBig5EncB;
	}
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		sxu32 u = aCp ? aCp[iMid] : (sxu32)aDomBig5EncCp[iMid];
		if( u == cp ){
			return (int)aB[iMid];
		}
		if( u < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return -1;
}
#include "vm_dom_gbk.h"
/*
 * GBK and gb18030, the one framing here whose character is not always a byte
 * or a pair: a lead may instead open a FOUR-byte sequence, whose ordinal in
 * the four byte windows -- the pointer -- names a code point through a run
 * table rather than a cell. The two names share every decode table, which the
 * generator asserts by sweeping both, and share no encode table at all: GBK
 * writes the euro as the single byte 0x80 and gb18030 as the pair 0xA2E3, and
 * only gb18030 writes a four-byte sequence, so a character that only they
 * spell is `?` under GBK.
 *
 * The four-byte form's TWO failures are different answers, and both are php's
 * rather than the standard's. A sequence that is well framed but whose pointer
 * names nothing consumes all four bytes for one U+FFFD. A sequence that is
 * framed wrong -- a third byte outside 0x81..0xFE, a fourth outside the
 * digits, or the source ending early -- consumes only the LEAD: the second
 * byte is re-read, so `\x81\x30\x81\x41` is one replacement, the digit as
 * text, and then the pair 0x8141, where the standard would push back two bytes
 * and answer differently.
 */
#define DOM_GBK_N2   (PH7_DOM_GBK_B2HI - PH7_DOM_GBK_B2LO + 1)
#define DOM_GBK_N3   (PH7_DOM_GBK_B3HI - PH7_DOM_GBK_B3LO + 1)
/* The code point a four-byte pointer names, or 0 where it names none. The runs
 * are ascending and do not overlap, so this is a binary search over them. */
static sxu32 DomGbkFromPtr(sxu32 iPtr)
{
	int iLo = 0,iHi = PH7_DOM_GBK_DECRUN - 1;
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		sxu32 iFirst = aDomGbkDecPtr[iMid];
		if( iPtr < iFirst ){
			iHi = iMid - 1;
		}else if( iPtr - iFirst < aDomGbkDecLen[iMid] ){
			return aDomGbkDecCp[iMid] + (iPtr - iFirst);
		}else{
			iLo = iMid + 1;
		}
	}
	return 0;
}
/* And the pointer gb18030 writes a code point as, or -1 where it writes none.
 * This is not DomGbkFromPtr inverted: eighteen pointers decode to a character
 * the encoder spells as a PAIR instead, and two code points write a pointer
 * the decoder answers U+FFFD for. */
static sxi64 DomGb18030ToPtr(sxu32 cp)
{
	int iLo = 0,iHi = PH7_DOM_GB18030_E4RUN - 1;
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		sxu32 iFirst = aDomGb18030E4Cp[iMid];
		if( cp < iFirst ){
			iHi = iMid - 1;
		}else if( cp - iFirst < aDomGb18030E4Len[iMid] ){
			return (sxi64)aDomGb18030E4Ptr[iMid] + (cp - iFirst);
		}else{
			iLo = iMid + 1;
		}
	}
	return -1;
}
/* The byte or the lead<<8|trail a label's pair encoder writes, or -1. Ordered
 * by code point and holding no duplicate key, so a binary search. */
static int DomGbkPairFromUni(const sxu16 *aCp,const sxu16 *aB,int nEnc,sxu32 cp)
{
	int iLo = 0,iHi = nEnc - 1;
	if( cp > 0xFFFF ){
		return -1;
	}
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		sxu32 u = (sxu32)aCp[iMid];
		if( u == cp ){
			return (int)aB[iMid];
		}
		if( u < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return -1;
}
/* The converter behind a document's encoding: the label the document keeps
 * (a parsed one keeps the NAME, `createEmpty()` the program's spelling) is
 * resolved through the label table first, so `latin1` and `utf-16` reach the
 * converter their name owns. */
static int DomEncConverter(const char *zEnc)
{
	const char *zCanon = zEnc ? DomEncCanonName(zEnc,(int)SyStrlen(zEnc)) : 0;
	int i;
	if( zCanon == 0 || SyStrncmp(zCanon,"UTF-8",5) == 0 ){
		return DOM_ENC_UTF8;
	}
	if( SyStrncmp(zCanon,"UTF-16LE",8) == 0 ){
		return DOM_ENC_UTF16LE;
	}
	if( SyStrncmp(zCanon,"UTF-16BE",8) == 0 ){
		return DOM_ENC_UTF16BE;
	}
	if( SyStrncmp(zCanon,"windows-1252",12) == 0 ){
		return DOM_ENC_CP1252;
	}
	if( SyStrncmp(zCanon,"x-user-defined",14) == 0 ){
		return DOM_ENC_XUSER;
	}
	if( SyStrncmp(zCanon,"replacement",11) == 0 ){
		return DOM_ENC_REPL;
	}
	if( SyStrncmp(zCanon,"Shift_JIS",9) == 0 ){
		return DOM_ENC_SJIS;
	}
	if( SyStrncmp(zCanon,"EUC-KR",6) == 0 ){
		return DOM_ENC_EUCKR;
	}
	if( SyStrncmp(zCanon,"EUC-JP",6) == 0 ){
		return DOM_ENC_EUCJP;
	}
	if( SyStrncmp(zCanon,"ISO-2022-JP",11) == 0 ){
		return DOM_ENC_JIS;
	}
	if( SyStrncmp(zCanon,"Big5",4) == 0 ){
		return DOM_ENC_BIG5;
	}
	if( SyStrncmp(zCanon,"GBK",3) == 0 ){
		return DOM_ENC_GBK;
	}
	if( SyStrncmp(zCanon,"gb18030",7) == 0 ){
		return DOM_ENC_GB18030;
	}
	if( SyStrncmp(zCanon,"ISO-8859-8-I",12) == 0 ){
		zCanon = "ISO-8859-8";
	}
	for( i = 0 ; i < (int)SX_ARRAYSIZE(azDomSbcsName) ; ++i ){
		sxu32 nName = SyStrlen(azDomSbcsName[i]);
		if( SyStrlen(zCanon) == nName && SyStrncmp(zCanon,azDomSbcsName[i],nName) == 0 ){
			return DOM_ENC_SBCS + i;
		}
	}
	return DOM_ENC_PASS;
}
static void DomEncPutUtf8(SyBlob *pOut,sxu32 cp)
{
	unsigned char z[4];
	int n;
	if( cp < 0x80 ){
		z[0] = (unsigned char)cp;
		n = 1;
	}else if( cp < 0x800 ){
		z[0] = (unsigned char)(0xC0 | (cp >> 6));
		z[1] = (unsigned char)(0x80 | (cp & 0x3F));
		n = 2;
	}else if( cp < 0x10000 ){
		z[0] = (unsigned char)(0xE0 | (cp >> 12));
		z[1] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
		z[2] = (unsigned char)(0x80 | (cp & 0x3F));
		n = 3;
	}else{
		z[0] = (unsigned char)(0xF0 | (cp >> 18));
		z[1] = (unsigned char)(0x80 | ((cp >> 12) & 0x3F));
		z[2] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
		z[3] = (unsigned char)(0x80 | (cp & 0x3F));
		n = 4;
	}
	SyBlobAppend(pOut,z,(sxu32)n);
}
/* Write one code point in the target encoding; `?` for one it cannot spell. */
static void DomEncPut(SyBlob *pOut,int iEnc,sxu32 cp)
{
	unsigned char z[4];
	if( iEnc >= DOM_ENC_SBCS ){
		const unsigned short *aCell = aDomSbcs[iEnc - DOM_ENC_SBCS];
		int i;
		z[0] = '?';
		if( cp < 0x80 ){
			z[0] = (unsigned char)cp;
		}else{
			/* The first cell holding the code point, as the standard's
			 * index pointer is; an undefined cell is 0 and matches none. */
			for( i = 0 ; i < 128 ; ++i ){
				if( aCell[i] == cp ){
					z[0] = (unsigned char)(0x80 + i);
					break;
				}
			}
		}
		SyBlobAppend(pOut,z,1);
		return;
	}
	switch( iEnc ){
	case DOM_ENC_UTF16LE:
	case DOM_ENC_UTF16BE:
		if( cp >= 0x10000 ){
			sxu32 hi = 0xD800 + ((cp - 0x10000) >> 10);
			sxu32 lo = 0xDC00 + ((cp - 0x10000) & 0x3FF);
			DomEncPut(pOut,iEnc,hi);
			DomEncPut(pOut,iEnc,lo);
			return;
		}
		if( iEnc == DOM_ENC_UTF16LE ){
			z[0] = (unsigned char)(cp & 0xFF);
			z[1] = (unsigned char)(cp >> 8);
		}else{
			z[0] = (unsigned char)(cp >> 8);
			z[1] = (unsigned char)(cp & 0xFF);
		}
		SyBlobAppend(pOut,z,2);
		return;
	case DOM_ENC_SJIS: {
		int iPtr = -1;
		if( cp <= 0x80 ){
			z[0] = (unsigned char)cp;
		}else if( cp == 0x00A5 ){
			/* The yen sign and the overline take the two bytes JIS X 0201's
			 * Roman set moved them onto -- and the backslash and the tilde keep
			 * those same bytes, so the encoder is not that set, it merely folds
			 * onto it. */
			z[0] = 0x5C;
		}else if( cp == 0x203E ){
			z[0] = 0x7E;
		}else if( cp >= 0xFF61 && cp <= 0xFF9F ){
			z[0] = (unsigned char)(0xA1 + (cp - 0xFF61));
		}else if( (iPtr = DomSjisFromUni(cp)) >= 0 ){
			int q = iPtr / 188,r = iPtr % 188;
			z[0] = (unsigned char)(q < 31 ? 0x81 + q : 0xC1 + q);
			z[1] = (unsigned char)(r < 0x3F ? r + 0x40 : r + 0x41);
			SyBlobAppend(pOut,z,2);
			return;
		}else{
			z[0] = '?';
		}
		SyBlobAppend(pOut,z,1);
		return;
	}
	case DOM_ENC_BIG5: {
		int iB;
		if( cp < 0x80 ){
			z[0] = (unsigned char)cp;
		}else if( (iB = DomBig5FromUni(cp)) >= 0 ){
			z[0] = (unsigned char)(iB >> 8);
			z[1] = (unsigned char)(iB & 0xFF);
			SyBlobAppend(pOut,z,2);
			return;
		}else{
			/* Including each half of the four cells php spells with two code
			 * points: neither is in the encoder, so the pair writes "??". */
			z[0] = '?';
		}
		SyBlobAppend(pOut,z,1);
		return;
	}
	case DOM_ENC_EUCKR:
	case DOM_ENC_EUCJP: {
		int iB;
		if( cp < 0x80 ){
			z[0] = (unsigned char)cp;
		}else if( (iB = DomDbcsFromUni(DOM_DBCS_TAB(iEnc),cp)) >= 0 ){
			if( iB >= 0x100 ){
				z[0] = (unsigned char)(iB >> 8);
				z[1] = (unsigned char)(iB & 0xFF);
				SyBlobAppend(pOut,z,2);
				return;
			}
			z[0] = (unsigned char)iB;
		}else{
			z[0] = '?';
		}
		SyBlobAppend(pOut,z,1);
		return;
	}
	case DOM_ENC_GBK:
	case DOM_ENC_GB18030: {
		int bWide = iEnc == DOM_ENC_GB18030,iB;
		sxi64 iPtr;
		if( cp < 0x80 ){
			z[0] = (unsigned char)cp;
		}else if( (iB = bWide
			? DomGbkPairFromUni(aDomGb18030EncCp,aDomGb18030EncB,PH7_DOM_GB18030_ENC,cp)
			: DomGbkPairFromUni(aDomGbkEncCp,aDomGbkEncB,PH7_DOM_GBK_ENC,cp)) >= 0 ){
			/* The pair wins wherever the label has one -- which is why the
			 * euro is 0x80 here and 0xA2E3 there, and why eighteen characters
			 * a four-byte pointer decodes to are written as a pair. */
			if( iB >= 0x100 ){
				z[0] = (unsigned char)(iB >> 8);
				z[1] = (unsigned char)(iB & 0xFF);
				SyBlobAppend(pOut,z,2);
				return;
			}
			z[0] = (unsigned char)iB;
		}else if( bWide && (iPtr = DomGb18030ToPtr(cp)) >= 0 ){
			/* GBK never reaches here: it has no four-byte encoder at all, so a
			 * character only the wide form spells is `?` under that name. */
			z[0] = (unsigned char)(0x81 + iPtr / (DOM_GBK_N2 * DOM_GBK_N3 * DOM_GBK_N2));
			z[1] = (unsigned char)(PH7_DOM_GBK_B2LO
				+ iPtr / (DOM_GBK_N3 * DOM_GBK_N2) % DOM_GBK_N2);
			z[2] = (unsigned char)(PH7_DOM_GBK_B3LO + iPtr / DOM_GBK_N2 % DOM_GBK_N3);
			z[3] = (unsigned char)(PH7_DOM_GBK_B2LO + iPtr % DOM_GBK_N2);
			SyBlobAppend(pOut,z,4);
			return;
		}else{
			z[0] = '?';
		}
		SyBlobAppend(pOut,z,1);
		return;
	}
	case DOM_ENC_CP1252:
		if( cp < 0x80 || (cp >= 0xA0 && cp <= 0xFF) ){
			z[0] = (unsigned char)cp;
		}else{
			int i;
			z[0] = '?';
			for( i = 0 ; i < 32 ; ++i ){
				if( aDomCp1252[i] == cp ){
					z[0] = (unsigned char)(0x80 + i);
					break;
				}
			}
		}
		SyBlobAppend(pOut,z,1);
		return;
	case DOM_ENC_XUSER:
		if( cp < 0x80 ){
			z[0] = (unsigned char)cp;
		}else if( cp >= 0xF780 && cp <= 0xF7FF ){
			z[0] = (unsigned char)(cp - 0xF780 + 0x80);
		}else{
			z[0] = '?';
		}
		SyBlobAppend(pOut,z,1);
		return;
	default:
		DomEncPutUtf8(pOut,cp);
		return;
	}
}
/*
 * UTF-8 in, code points out through DomEncPut() in the target encoding, with
 * the standard's replacement at each maximal subpart. This one walk is both
 * the decoder for a UTF-8 source (target UTF-8) and the first half of every
 * dump: the tree is UTF-8, or is supposed to be.
 */
/*
 * One code point into ISO-2022-JP, which is the one target that carries a
 * state: `*pSet` is the code set the stream is in, read and advanced here. The
 * order of the rules is php's rather than the standard's in one place, and it
 * is observable: U+000E, U+000F and U+001B are refused, but only when the
 * stream is ALREADY in the ASCII or Roman set. Reached from the pair set the
 * shift out happens first and the byte is then written RAW, because the refusal
 * is not re-asked after a shift.
 */
static void DomEncPutJis(SyBlob *pOut,int *pSet,sxu32 cp)
{
	unsigned char z[2];
	int iB;
	if( (*pSet == DOM_JIS_ASCII || *pSet == DOM_JIS_ROMAN)
	 && (cp == 0x0E || cp == 0x0F || cp == 0x1B) ){
		SyBlobAppend(pOut,"?",1);
		return;
	}
	if( cp == 0x00A5 || cp == 0x203E ){
		/* The two characters the Roman set redefines its own 0x5C and 0x7E to
		 * be. Nothing else enters that set, and an ordinary ASCII character
		 * does not leave it. */
		if( *pSet != DOM_JIS_ROMAN ){
			SyBlobAppend(pOut,"\x1B(J",3);
			*pSet = DOM_JIS_ROMAN;
		}
		z[0] = (unsigned char)(cp == 0x00A5 ? 0x5C : 0x7E);
		SyBlobAppend(pOut,z,1);
		return;
	}
	if( cp < 0x80 ){
		/* 0x5C and 0x7E are the two bytes the Roman set spends on the
		 * characters above, so the backslash and the tilde themselves need the
		 * ASCII set back; every other ASCII character is written where it is. */
		if( *pSet == DOM_JIS_PAIR
		 || (*pSet == DOM_JIS_ROMAN && (cp == 0x5C || cp == 0x7E)) ){
			SyBlobAppend(pOut,"\x1B(B",3);
			*pSet = DOM_JIS_ASCII;
		}
		z[0] = (unsigned char)cp;
		SyBlobAppend(pOut,z,1);
		return;
	}
	if( (iB = DomJisFromUni(cp)) < 0 ){
		/* Written where the stream stands: the refusal does not shift. */
		SyBlobAppend(pOut,"?",1);
		return;
	}
	if( *pSet != DOM_JIS_PAIR ){
		SyBlobAppend(pOut,"\x1B$B",3);
		*pSet = DOM_JIS_PAIR;
	}
	z[0] = (unsigned char)(iB >> 8);
	z[1] = (unsigned char)(iB & 0xFF);
	SyBlobAppend(pOut,z,2);
}
/* One code point in the target encoding, carrying the state the one stateful
 * target needs and the others have no use for. */
static void DomEncPutSt(SyBlob *pOut,int iTarget,int *pSet,sxu32 cp)
{
	if( iTarget == DOM_ENC_JIS ){
		DomEncPutJis(pOut,pSet,cp);
		return;
	}
	DomEncPut(pOut,iTarget,cp);
}
static void DomEncFromUtf8(SyBlob *pOut,int iTarget,const unsigned char *z,int n)
{
	sxu32 cp = 0;
	int nNeed = 0,nSeen = 0,i;
	int iSet = DOM_JIS_ASCII;           /* ISO-2022-JP's, unused by the rest */
	unsigned char lo = 0x80,hi = 0xBF;
	for( i = 0 ; i < n ; ++i ){
		unsigned char b = z[i];
		if( nNeed == 0 ){
			if( b < 0x80 ){
				DomEncPutSt(pOut,iTarget,&iSet,b);
			}else if( b >= 0xC2 && b <= 0xDF ){
				nNeed = 1;
				cp = b & 0x1F;
			}else if( b >= 0xE0 && b <= 0xEF ){
				lo = (b == 0xE0) ? 0xA0 : 0x80;
				hi = (b == 0xED) ? 0x9F : 0xBF;
				nNeed = 2;
				cp = b & 0x0F;
			}else if( b >= 0xF0 && b <= 0xF4 ){
				lo = (b == 0xF0) ? 0x90 : 0x80;
				hi = (b == 0xF4) ? 0x8F : 0xBF;
				nNeed = 3;
				cp = b & 0x07;
			}else{
				DomEncPutSt(pOut,iTarget,&iSet,0xFFFD);
			}
			continue;
		}
		if( b < lo || b > hi ){
			/* The sequence ends here and this byte opens the next one. */
			nNeed = nSeen = 0;
			lo = 0x80;
			hi = 0xBF;
			DomEncPutSt(pOut,iTarget,&iSet,0xFFFD);
			i--;
			continue;
		}
		lo = 0x80;
		hi = 0xBF;
		cp = (cp << 6) | (b & 0x3F);
		if( ++nSeen == nNeed ){
			DomEncPutSt(pOut,iTarget,&iSet,cp);
			nNeed = nSeen = 0;
		}
	}
	if( nNeed ){
		DomEncPutSt(pOut,iTarget,&iSet,0xFFFD);
	}
	if( iTarget == DOM_ENC_JIS && iSet != DOM_JIS_ASCII ){
		/* A stream never ends in another code set: the last thing php writes
		 * is the shift back, whatever the document's last character was. */
		SyBlobAppend(pOut,"\x1B(B",3);
	}
}
static void DomEncFromUtf16(SyBlob *pOut,int bLe,const unsigned char *z,int n)
{
	sxu32 iLead = 0;
	int i;
	for( i = 0 ; i + 1 < n ; i += 2 ){
		sxu32 cu = bLe ? (sxu32)(z[i] | (z[i + 1] << 8)) : (sxu32)((z[i] << 8) | z[i + 1]);
		if( iLead ){
			sxu32 hi = iLead;
			iLead = 0;
			if( cu >= 0xDC00 && cu <= 0xDFFF ){
				DomEncPutUtf8(pOut,0x10000 + ((hi - 0xD800) << 10) + (cu - 0xDC00));
				continue;
			}
			/* A high surrogate with no low one is an error, and the unit
			 * that broke the pair is read again on its own. */
			DomEncPutUtf8(pOut,0xFFFD);
		}
		if( cu >= 0xD800 && cu <= 0xDBFF ){
			iLead = cu;
		}else if( cu >= 0xDC00 && cu <= 0xDFFF ){
			DomEncPutUtf8(pOut,0xFFFD);
		}else{
			DomEncPutUtf8(pOut,cu);
		}
	}
	if( iLead || (n & 1) ){
		DomEncPutUtf8(pOut,0xFFFD);
	}
}
/* Decode a source in `iEnc` to the UTF-8 the parser reads. Answers 0 when the
 * encoding has no converter yet and the bytes must pass through. */
static int DomEncDecode(SyBlob *pOut,int iEnc,const unsigned char *z,int n)
{
	int i;
	switch( iEnc ){
	case DOM_ENC_REPL:
		/* Every source decodes to nothing; the parser is handed no bytes. */
		return 1;
	case DOM_ENC_UTF8:
		DomEncFromUtf8(pOut,DOM_ENC_UTF8,z,n);
		return 1;
	case DOM_ENC_UTF16LE:
	case DOM_ENC_UTF16BE:
		DomEncFromUtf16(pOut,iEnc == DOM_ENC_UTF16LE,z,n);
		return 1;
	case DOM_ENC_SJIS: {
		int iLead = 0;
		for( i = 0 ; i < n ; ++i ){
			unsigned char b = z[i];
			if( iLead ){
				int iPtr = DomSjisPtr(iLead,b);
				sxu32 cp = (iPtr >= 0 && iPtr < PH7_DOM_SJIS_CELLS)
					? (sxu32)aDomSjisUni[iPtr] : 0;
				iLead = 0;
				if( cp ){
					DomEncPutUtf8(pOut,cp);
					continue;
				}
				/* No character here. The byte that failed to complete the pair
				 * opens the next one when it is ASCII rather than being eaten
				 * with it, so a stray lead costs one replacement and not two
				 * bytes of text. */
				DomEncPutUtf8(pOut,0xFFFD);
				if( b < 0x80 ){
					i--;
				}
				continue;
			}
			if( b <= 0x80 ){
				DomEncPutUtf8(pOut,b);
			}else if( b >= 0xA1 && b <= 0xDF ){
				DomEncPutUtf8(pOut,0xFF61 + (b - 0xA1));
			}else if( (b >= 0x81 && b <= 0x9F) || b == 0xE0 || b == 0xFC ){
				/* php's lead set, which is not the framing's: only 0xE0 and
				 * 0xFC of the upper range open a pair, so the whole of
				 * 0xE1..0xFB is an invalid byte on its own and the byte after
				 * it starts a character of its own rather than being eaten as
				 * a trail. Most of the second-level kanji is unreachable
				 * through this door because of it. */
				iLead = b;
			}else{
				DomEncPutUtf8(pOut,0xFFFD);
			}
		}
		if( iLead ){
			DomEncPutUtf8(pOut,0xFFFD);
		}
		return 1;
	}
	case DOM_ENC_BIG5: {
		int iLead = 0;
		for( i = 0 ; i < n ; ++i ){
			unsigned char b = z[i];
			if( iLead ){
				sxu32 cp = 0;
				int k = -1;
				if( b >= 0x40 && b <= 0xFE ){
					k = (iLead - 0x81) * DOM_DBCS_COLS + b - 0x40;
					cp = (sxu32)aDomBig5Cell[k];
				}
				iLead = 0;
				if( cp == 0xFFFF ){
					/* The cell is in the side table: a supplementary code
					 * point, or one of the four written with two. */
					int iEx = DomBig5Ex(k);
					cp = 0;
					if( iEx >= 0 ){
						DomEncPutUtf8(pOut,aDomBig5ExA[iEx]);
						if( aDomBig5ExB[iEx] ){
							DomEncPutUtf8(pOut,(sxu32)aDomBig5ExB[iEx]);
						}
						continue;
					}
				}
				if( cp ){
					DomEncPutUtf8(pOut,cp);
					continue;
				}
				/* The pair names no character. Only an ASCII byte opens the
				 * next character of its own rather than being eaten with the
				 * lead, so a stray lead costs one replacement, not two bytes
				 * of text. */
				DomEncPutUtf8(pOut,0xFFFD);
				if( b < 0x80 ){
					i--;
				}
				continue;
			}
			if( b < 0x80 ){
				DomEncPutUtf8(pOut,b);
			}else if( b >= 0x81 && b <= 0xFE ){
				/* Every one of them opens a pair, and 0x80 and 0xFF are an
				 * error on their own: this index has no single-byte character
				 * above ASCII. */
				iLead = (int)b;
			}else{
				DomEncPutUtf8(pOut,0xFFFD);
			}
		}
		if( iLead ){
			DomEncPutUtf8(pOut,0xFFFD);
		}
		return 1;
	}
	case DOM_ENC_JIS: {
		/* Three pieces of state, and every one of them is observable. `iSet` is
		 * the code set an escape selected. `iLead` is a pair's first byte, due
		 * its second. And `bMark` is php's output flag: an escape SETS it and a
		 * character emitted clears it, so a second escape arriving with nothing
		 * between it and the first is one U+FFFD -- and still selects its set. */
		int iSet = DOM_JIS_ASCII,iOut = DOM_JIS_ASCII;
		int iLead = 0,bMark = 0,iEsc = 0;
		for( i = 0 ; i < n ; ++i ){
			unsigned char b = z[i];
			if( iEsc ){
				int iNew = -1;
				if( iEsc == 0x28 && b == 0x42 ){
					iNew = DOM_JIS_ASCII;
				}else if( iEsc == 0x28 && b == 0x4A ){
					iNew = DOM_JIS_ROMAN;
				}else if( iEsc == 0x28 && b == 0x49 ){
					iNew = DOM_JIS_KATA;
				}else if( iEsc == 0x24 && (b == 0x40 || b == 0x42) ){
					iNew = DOM_JIS_PAIR;
				}
				if( iNew < 0 ){
					/* No set is named. The escape is one replacement, its first
					 * byte is then read as a character of the set the stream was
					 * already in, and so is this one. */
					iEsc = 0;
					iSet = iOut;
					bMark = 0;
					DomEncPutUtf8(pOut,0xFFFD);
					i -= 2;
					continue;
				}
				iEsc = 0;
				iSet = iOut = iNew;
				if( bMark ){
					DomEncPutUtf8(pOut,0xFFFD);
				}
				bMark = 1;
				continue;
			}
			if( b == 0x1B ){
				/* An escape interrupts a pair: the lead is a replacement and
				 * the escape is then read whole. */
				if( iLead ){
					iLead = 0;
					bMark = 0;
					DomEncPutUtf8(pOut,0xFFFD);
				}
				if( i + 1 < n && (z[i + 1] == 0x24 || z[i + 1] == 0x28) ){
					iEsc = (int)z[++i];
					continue;
				}
				/* The byte behind it names no set, so the escape is one
				 * replacement and that byte is read again on its own. */
				iSet = iOut;
				bMark = 0;
				DomEncPutUtf8(pOut,0xFFFD);
				continue;
			}
			if( iLead ){
				sxu32 cp = DomJisCell(iLead,(int)b);
				iLead = 0;
				bMark = 0;
				/* Every byte but the escape completes the pair, whether or not
				 * it names a cell: nothing is handed back here. */
				DomEncPutUtf8(pOut,cp ? cp : 0xFFFD);
				continue;
			}
			bMark = 0;
			if( iSet == DOM_JIS_PAIR ){
				if( b >= DOM_JIS_L0 && b <= DOM_JIS_L1 ){
					iLead = (int)b;
					continue;
				}
				DomEncPutUtf8(pOut,0xFFFD);
				continue;
			}
			if( iSet == DOM_JIS_KATA ){
				DomEncPutUtf8(pOut,(b >= 0x21 && b <= 0x5F)
					? 0xFF61 + (sxu32)(b - 0x21) : 0xFFFD);
				continue;
			}
			if( iSet == DOM_JIS_ROMAN && (b == 0x5C || b == 0x7E) ){
				/* The two bytes this set moves off ASCII. */
				DomEncPutUtf8(pOut,b == 0x5C ? 0x00A5 : 0x203E);
				continue;
			}
			/* The shift bytes JIS X 0201 reserves are refused in every set. */
			DomEncPutUtf8(pOut,(b < 0x80 && b != 0x0E && b != 0x0F)
				? (sxu32)b : 0xFFFD);
		}
		if( iLead || iEsc ){
			/* A pair or an escape that ran out of input is one replacement. */
			DomEncPutUtf8(pOut,0xFFFD);
		}
		return 1;
	}
	case DOM_ENC_EUCKR:
	case DOM_ENC_EUCJP: {
		const dom_dbcs_tab *pTab = DOM_DBCS_TAB(iEnc);
		int iLead = 0;                  /* the byte that names the row, or 0 */
		int bAux  = 0;                  /* that row is the auxiliary table's */
		int bWide = 0;                  /* the row byte itself is still due */
		for( i = 0 ; i < n ; ++i ){
			unsigned char b = z[i];
			if( iLead || bWide ){
				sxu32 cp = 0;
				if( bWide ){
					/* The middle byte of a three-byte sequence names the row
					 * of the auxiliary table; the character is one byte away
					 * still, so nothing is written yet. A byte the lead does
					 * not accept ends the sequence HERE, which is not what an
					 * accepted byte naming an empty row does: the third byte
					 * is left to open a character of its own. */
					bWide = 0;
					if( b >= pTab->iRow0 && b <= pTab->iRow1 ){
						iLead = (int)b;
						bAux = 1;
						continue;
					}
				}else if( b >= 0x40 && b <= 0xFE ){
					const sxu16 *aCell = bAux ? pTab->aAux : pTab->aCell;
					cp = (sxu32)aCell[(iLead - 0x81) * DOM_DBCS_COLS + b - 0x40];
				}
				iLead = 0;
				bAux = 0;
				if( cp ){
					DomEncPutUtf8(pOut,cp);
					continue;
				}
				/* The sequence names no character. Only an ASCII byte opens
				 * the next character of its own rather than being eaten with
				 * what came before it, so a stray lead costs one replacement,
				 * not the bytes that follow it as text. */
				DomEncPutUtf8(pOut,0xFFFD);
				if( b < 0x80 ){
					i--;
				}
				continue;
			}
			if( b < 0x80 ){
				DomEncPutUtf8(pOut,b);
			}else{
				sxu16 v = pTab->aByte[b - 0x80];
				if( v == 0xFFFF ){
					if( (int)b == pTab->iWide ){
						bWide = 1;
					}else{
						iLead = (int)b;
					}
				}else{
					DomEncPutUtf8(pOut,v ? (sxu32)v : 0xFFFD);
				}
			}
		}
		if( iLead || bWide ){
			DomEncPutUtf8(pOut,0xFFFD);
		}
		return 1;
	}
	case DOM_ENC_GBK:
	case DOM_ENC_GB18030:
		/* One decoder for both names, and it is not a byte-at-a-time state
		 * machine: a lead has to look three bytes ahead to know whether it
		 * opened a pair or a four-byte sequence, and the two spend a different
		 * number of bytes when they fail. */
		for( i = 0 ; i < n ; ++i ){
			unsigned char b = z[i],t;
			sxu32 cp;
			if( b < 0x80 ){
				DomEncPutUtf8(pOut,b);
				continue;
			}
			if( aDomGbkByte[b - 0x80] != 0xFFFF ){
				/* A byte that stands for a character alone -- 0x80, the euro,
				 * under BOTH names -- or for none. */
				cp = (sxu32)aDomGbkByte[b - 0x80];
				DomEncPutUtf8(pOut,cp ? cp : 0xFFFD);
				continue;
			}
			if( i + 1 >= n ){
				DomEncPutUtf8(pOut,0xFFFD);      /* the source ended on a lead */
				continue;
			}
			t = z[i + 1];
			if( t >= PH7_DOM_GBK_B2LO && t <= PH7_DOM_GBK_B2HI ){
				if( i + 3 < n
				 && z[i + 2] >= PH7_DOM_GBK_B3LO && z[i + 2] <= PH7_DOM_GBK_B3HI
				 && z[i + 3] >= PH7_DOM_GBK_B2LO && z[i + 3] <= PH7_DOM_GBK_B2HI ){
					/* The pointer is the sequence's ordinal in the four
					 * windows, counted one window at a time. */
					sxu32 iPtr = (sxu32)b - 0x81;
					iPtr = iPtr * DOM_GBK_N2 + t - PH7_DOM_GBK_B2LO;
					iPtr = iPtr * DOM_GBK_N3 + z[i + 2] - PH7_DOM_GBK_B3LO;
					iPtr = iPtr * DOM_GBK_N2 + z[i + 3] - PH7_DOM_GBK_B2LO;
					cp = DomGbkFromPtr(iPtr);
					/* Framed right, all four bytes are one character whether
					 * the pointer names one or not. */
					DomEncPutUtf8(pOut,cp ? cp : 0xFFFD);
					i += 3;
					continue;
				}
				/* Framed wrong -- a third or fourth byte outside its window, or
				 * a source that ended early. Only the LEAD is spent, so the
				 * digit behind it is re-read as text and may open a pair of its
				 * own: the standard pushes back two bytes here and answers
				 * something else. */
				DomEncPutUtf8(pOut,0xFFFD);
				continue;
			}
			cp = t >= 0x40 && t <= 0xFE
				? (sxu32)aDomGbkCell[((int)b - 0x81) * DOM_DBCS_COLS + t - 0x40]
				: 0;
			if( cp ){
				DomEncPutUtf8(pOut,cp);
				i++;
				continue;
			}
			/* The pair names no character. Only an ASCII byte opens the next
			 * character of its own rather than being eaten with the lead. */
			DomEncPutUtf8(pOut,0xFFFD);
			if( t >= 0x80 ){
				i++;
			}
		}
		return 1;
	case DOM_ENC_CP1252:
		for( i = 0 ; i < n ; ++i ){
			unsigned char b = z[i];
			DomEncPutUtf8(pOut,b < 0x80 ? b : b < 0xA0 ? aDomCp1252[b - 0x80] : b);
		}
		return 1;
	case DOM_ENC_XUSER:
		for( i = 0 ; i < n ; ++i ){
			unsigned char b = z[i];
			DomEncPutUtf8(pOut,b < 0x80 ? b : 0xF780 + (b - 0x80));
		}
		return 1;
	default:
		if( iEnc >= DOM_ENC_SBCS ){
			const unsigned short *aCell = aDomSbcs[iEnc - DOM_ENC_SBCS];
			for( i = 0 ; i < n ; ++i ){
				unsigned char b = z[i];
				sxu32 cp = b < 0x80 ? b : aCell[b - 0x80];
				DomEncPutUtf8(pOut,cp ? cp : 0xFFFD);
			}
			return 1;
		}
		return 0;
	}
}
/* Re-encode a UTF-8 dump into the document's encoding, in place. A
 * pass-through encoding and a UTF-8 dump that is plain ASCII are untouched. */
static void DomEncEncodeDump(SyBlob *pOut,SyMemBackend *pAlloc,int iEnc)
{
	SyBlob sTmp;
	const unsigned char *z = (const unsigned char *)SyBlobData(pOut);
	int n = (int)SyBlobLength(pOut),i;
	if( iEnc == DOM_ENC_PASS ){
		return;
	}
	if( iEnc == DOM_ENC_REPL ){
		/* Nothing is spellable here, so the dump is dropped whole. */
		SyBlobReset(pOut);
		return;
	}
	if( iEnc == DOM_ENC_UTF8 ){
		for( i = 0 ; i < n && z[i] < 0x80 ; ++i ){
			;
		}
		if( i == n ){
			return;
		}
	}
	SyBlobInit(&sTmp,pAlloc);
	DomEncFromUtf8(&sTmp,iEnc,z,n);
	SyBlobReset(pOut);
	SyBlobAppend(pOut,SyBlobData(&sTmp),SyBlobLength(&sTmp));
	SyBlobRelease(&sTmp);
}
/*
 * The encoding a parse with NO override runs under: php's "BOM, then the
 * meta prescan, then UTF-8", and every rule of it is lexbor's rather than
 * the WHATWG text -- the two disagree in places a real page reaches, and
 * the oracle is lexbor.
 *
 * A byte-order mark decides alone and is not part of the document: three
 * bytes for UTF-8 and two for either UTF-16, stripped before the tokenizer
 * sees them, so a diagnostic's column counts from the byte after it and a
 * second mark is text. Without one, the first 1024 BYTES are prescanned for
 * a `<meta>` naming a charset -- not the first 1024 bytes of markup, and a
 * tag that straddles the cut is cut. The prescan is byte-level: it does not
 * know `<script>` or `<title>` from anything else, it skips a comment only
 * to the first `-->` (so `<!-->` and `<!--->` both close one), it skips a
 * `<!`/`<?`/`</x` construct to its first `>`, and it walks the attributes
 * of any other tag so a `<meta` quoted inside one is not seen.
 *
 * Within a `<meta>` -- `<meta` and then a space, newline, tab, form feed,
 * carriage return or slash; `\v` is none of those -- the attributes are read
 * with a grammar of their own: a duplicate NAME is ignored, only the first
 * SEVEN letters of a name are compared (so `charsets=` and `contentious=`
 * count), an unquoted value runs to whitespace or `>` (a slash is part of
 * it), and an unclosed quote swallows the rest. `charset=X` wins outright;
 * `content="…charset=X…"` wins only under an `http-equiv=content-type` on
 * the same tag, and only the first `content` of a tag is read. When both
 * are present the one written FIRST is the answer, whatever the pragma.
 * The first tag that yields a name ends the search; a tag whose value is
 * empty or spelled outside the label table yields nothing and the search
 * goes on. The value is trimmed of ASCII whitespace and resolved through
 * the same label table as an override, and a UTF-16 label stays UTF-16
 * where the specification says UTF-8: lexbor keeps it, and php reports it.
 *
 * What is sniffed is the NAME; the bytes are then decoded under it by the
 * converters above, or passed through where none exists yet.
 */
#define DOM_PRESCAN_LIMIT 1024
static int DomPrescanIsSpace(unsigned char c)
{
	return c == 0x09 || c == 0x0A || c == 0x0C || c == 0x0D || c == 0x20;
}
static int DomPrescanIsAlpha(unsigned char c)
{
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}
static const unsigned char * DomPrescanSkipSpaces(const unsigned char *z,const unsigned char *zEnd)
{
	while( z < zEnd && DomPrescanIsSpace(*z) ){
		z++;
	}
	return z;
}
static const unsigned char * DomPrescanSkipName(const unsigned char *z,const unsigned char *zEnd)
{
	while( z < zEnd && !DomPrescanIsSpace(*z) && *z != '>' ){
		z++;
	}
	return z;
}
static const unsigned char * DomPrescanTagEnd(const unsigned char *z,const unsigned char *zEnd)
{
	const unsigned char *p = (const unsigned char *)memchr(z,'>',(size_t)(zEnd - z));
	return p ? p + 1 : zEnd;
}
/*
 * One attribute of the prescan's grammar. `*pzName` is null when the tag is
 * over; `*pzVal` is null when the attribute has no usable value -- absent,
 * cut by the limit, or an unclosed quote.
 */
static const unsigned char * DomPrescanAttr(
	const unsigned char *z,const unsigned char *zEnd,
	const unsigned char **pzName,const unsigned char **pzNameEnd,
	const unsigned char **pzVal,const unsigned char **pzValEnd)
{
	unsigned char cQuote;
	*pzName = 0;
	*pzVal = 0;
	for( ; z < zEnd ; z++ ){
		if( DomPrescanIsSpace(*z) || *z == '/' ){
			continue;
		}
		if( *z == '>' ){
			return z + 1;
		}
		break;
	}
	if( z == zEnd ){
		return z;
	}
	*pzName = z;
	while( z < zEnd ){
		if( DomPrescanIsSpace(*z) ){
			*pzNameEnd = z++;
			goto spaces;
		}
		if( *z == '/' || *z == '>' ){
			*pzNameEnd = z;
			return z;
		}
		if( *z == '=' ){
			*pzNameEnd = z++;
			goto value;
		}
		z++;
	}
	*pzNameEnd = z;
spaces:
	z = DomPrescanSkipSpaces(z,zEnd);
	if( z == zEnd || *z != '=' ){
		return z;
	}
	z++;
value:
	z = DomPrescanSkipSpaces(z,zEnd);
	if( z == zEnd ){
		return z;
	}
	if( *z == '"' || *z == '\'' ){
		cQuote = *z++;
		if( z == zEnd ){
			return z;
		}
		*pzVal = z;
		for( ; z < zEnd ; z++ ){
			if( *z == cQuote ){
				*pzValEnd = z;
				return z + 1;
			}
		}
		*pzVal = 0;
		return z;
	}
	if( *z == '>' ){
		return z;
	}
	*pzVal = z++;
	for( ; z < zEnd ; z++ ){
		if( DomPrescanIsSpace(*z) || *z == '>' ){
			*pzValEnd = z;
			return z;
		}
	}
	*pzVal = 0;
	return z;
}
/*
 * The charset named inside a `content` value: the first `charset` whose
 * next non-space byte is `=`, then a quoted run or an unquoted run to `;`
 * or whitespace -- one that meets a quote is refused, not cut.
 */
static const unsigned char * DomPrescanContent(
	const unsigned char *z,const unsigned char *zEnd,const unsigned char **pzNameEnd)
{
	const unsigned char *zName;
	for(;;){
		for( ; z + 7 < zEnd ; z++ ){
			if( SyStrnicmp((const char *)z,"charset",7) == 0 ){
				break;
			}
		}
		if( z + 7 >= zEnd ){
			return 0;
		}
		z = DomPrescanSkipSpaces(z + 7,zEnd);
		if( z >= zEnd ){
			return 0;
		}
		if( *z != '=' ){
			continue;
		}
		z = DomPrescanSkipSpaces(z + 1,zEnd);
		if( z >= zEnd ){
			return 0;
		}
		break;
	}
	if( *z == '\'' || *z == '"' ){
		unsigned char cQuote = *z++;
		zName = z;
		for( ; z < zEnd ; z++ ){
			if( *z == cQuote ){
				*pzNameEnd = z;
				return zName;
			}
		}
		return 0;
	}
	zName = z;
	for( ; z < zEnd ; z++ ){
		if( *z == ';' || DomPrescanIsSpace(*z) ){
			break;
		}
		if( *z == '"' || *z == '\'' ){
			return 0;
		}
	}
	if( z == zName ){
		return 0;
	}
	*pzNameEnd = z;
	return zName;
}
/*
 * One `<meta>`'s attributes, `z` just past the byte that followed `meta`.
 * The result list php reads only the head of is kept as that head plus a
 * count: a tag pushes at most two entries and takes back at most one, so
 * the head is intact whenever the count is.
 */
typedef struct dom_prescan_res dom_prescan_res;
struct dom_prescan_res {
	const unsigned char *zName;
	const unsigned char *zNameEnd;
	int nRes;
};
static void DomPrescanPush(dom_prescan_res *pRes,const unsigned char *z,const unsigned char *zEnd)
{
	if( pRes->nRes == 0 ){
		pRes->zName = z;
		pRes->zNameEnd = zEnd;
	}
	pRes->nRes++;
}
static const unsigned char * DomPrescanMeta(
	dom_prescan_res *pRes,const unsigned char *z,const unsigned char *zEnd)
{
	const unsigned char *zName,*zNameEnd,*zVal,*zValEnd;
	const unsigned char *azSeen[64];
	int nSeen = 0;
	int bGotPragma = 0,bHaveContent = 0;
	int iNeedPragma = 0;
	int nBefore = pRes->nRes;
	while( z < zEnd ){
		int i,n;
		z = DomPrescanAttr(z,zEnd,&zName,&zNameEnd,&zVal,&zValEnd);
		if( zName == 0 ){
			break;
		}
		n = (int)(zNameEnd - zName);
		if( n < 7 ){
			continue;
		}
		for( i = 0 ; i < nSeen ; i += 2 ){
			if( azSeen[i + 1] - azSeen[i] == n
			 && SyStrnicmp((const char *)azSeen[i],(const char *)zName,(sxu32)n) == 0 ){
				break;
			}
		}
		if( i < nSeen ){
			continue;
		}
		if( nSeen + 2 <= (int)SX_ARRAYSIZE(azSeen) ){
			azSeen[nSeen++] = zName;
			azSeen[nSeen++] = zNameEnd;
		}
		if( zVal == 0 ){
			continue;
		}
		if( n == (int)sizeof("http-equiv") - 1 ){
			if( SyStrnicmp("http-equiv",(const char *)zName,(sxu32)n) != 0 ){
				continue;
			}
			if( zValEnd - zVal == (int)sizeof("content-type") - 1
			 && SyStrnicmp("content-type",(const char *)zVal,(sxu32)(sizeof("content-type") - 1)) == 0 ){
				bGotPragma = 1;
			}
			continue;
		}
		if( SyStrnicmp("content",(const char *)zName,7) == 0 ){
			if( !bHaveContent ){
				const unsigned char *zFound = DomPrescanContent(zVal,zValEnd,&zNameEnd);
				if( zFound == 0 ){
					continue;
				}
				DomPrescanPush(pRes,zFound,zNameEnd);
				iNeedPragma = 2;
				bHaveContent = 1;
			}
			continue;
		}
		if( SyStrnicmp("charset",(const char *)zName,7) == 0 ){
			DomPrescanPush(pRes,zVal,zValEnd);
			iNeedPragma = 1;
		}
	}
	if( iNeedPragma == 0 || (iNeedPragma == 2 && !bGotPragma) ){
		if( nBefore != pRes->nRes ){
			pRes->nRes--;
		}
	}
	return z;
}
/*
 * The prescan over a byte range; answers the head of the result list, or
 * null with no name found.
 */
static const unsigned char * DomPrescan(
	const unsigned char *z,const unsigned char *zEnd,const unsigned char **pzNameEnd)
{
	dom_prescan_res sRes;
	const unsigned char *zName,*zNameEnd,*zVal,*zValEnd;
	sRes.nRes = 0;
	sRes.zName = 0;
	sRes.zNameEnd = 0;
	while( z < zEnd ){
		z = (const unsigned char *)memchr(z,'<',(size_t)(zEnd - z));
		if( z == 0 || ++z == zEnd ){
			break;
		}
		if( *z == '!' ){
			if( z + 5 > zEnd ){
				break;
			}
			if( z[1] != '-' || z[2] != '-' ){
				z = DomPrescanTagEnd(z,zEnd);
				continue;
			}
			while( z < zEnd ){
				z = DomPrescanTagEnd(z,zEnd);
				if( z[-3] == '-' && z[-2] == '-' ){
					break;
				}
			}
			continue;
		}
		if( *z == '?' ){
			z = DomPrescanTagEnd(z,zEnd);
			continue;
		}
		if( *z == '/' ){
			z++;
			if( z + 3 > zEnd ){
				break;
			}
			if( !DomPrescanIsAlpha(*z) ){
				z = DomPrescanTagEnd(z,zEnd);
				continue;
			}
			/* An end tag's attributes are walked like a start tag's. */
		}else{
			if( !DomPrescanIsAlpha(*z) ){
				continue;
			}
			if( z + 6 > zEnd ){
				break;
			}
			if( SyStrnicmp((const char *)z,"meta",4) == 0 ){
				if( DomPrescanIsSpace(z[4]) || z[4] == '/' ){
					z = DomPrescanMeta(&sRes,z + 5,zEnd);
					continue;
				}
				/* A `<meta>` with nothing after its name has that byte
				 * consumed, so a bare `<meta>` swallows the NEXT tag's
				 * attributes as its own and hides a charset written there. */
				z += 5;
			}
		}
		z = DomPrescanSkipName(z,zEnd);
		if( z >= zEnd ){
			break;
		}
		if( *z == '>' ){
			z++;
			continue;
		}
		while( z < zEnd ){
			z = DomPrescanAttr(z,zEnd,&zName,&zNameEnd,&zVal,&zValEnd);
			if( zName == 0 ){
				break;
			}
		}
	}
	if( sRes.nRes == 0 ){
		return 0;
	}
	*pzNameEnd = sRes.zNameEnd;
	return sRes.zName;
}
/*
 * The canonical name a parse with no override runs under, and how many
 * leading bytes were a byte-order mark and are not the document's.
 */
static const char * DomHtml5SniffEncoding(const char *zSrc,int nSrc,int *pnBom)
{
	const unsigned char *z = (const unsigned char *)zSrc;
	const unsigned char *zName,*zNameEnd;
	const char *zCanon;
	*pnBom = 0;
	if( nSrc >= 3 && z[0] == 0xEF && z[1] == 0xBB && z[2] == 0xBF ){
		*pnBom = 3;
		return "UTF-8";
	}
	if( nSrc >= 2 ){
		if( z[0] == 0xFE && z[1] == 0xFF ){
			*pnBom = 2;
			return "UTF-16BE";
		}
		if( z[0] == 0xFF && z[1] == 0xFE ){
			*pnBom = 2;
			return "UTF-16LE";
		}
	}
	zName = DomPrescan(z,z + (nSrc > DOM_PRESCAN_LIMIT ? DOM_PRESCAN_LIMIT : nSrc),&zNameEnd);
	if( zName == 0 ){
		return "UTF-8";
	}
	while( zName < zNameEnd && DomPrescanIsSpace(*zName) ){
		zName++;
	}
	while( zName < zNameEnd && DomPrescanIsSpace(zNameEnd[-1]) ){
		zNameEnd--;
	}
	zCanon = DomEncCanonName((const char *)zName,(int)(zNameEnd - zName));
	return zCanon ? zCanon : "UTF-8";
}
/*
 * The `Dom\HTMLDocument` twin of DomNewModernDoc: the same shell over the same
 * libxml document, in the third family. `standalone` is set on the document
 * itself rather than at serialization time, which is what makes the XML writer
 * -- unchanged, and shared with `Dom\XMLDocument` -- print the
 * `standalone="yes"` php prints for an HTML document and omit it for an XML one.
 */
static ph7_class_instance * DomNewHtmlDoc(ph7_context *pCtx,xmlDocPtr pDoc)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class *pClass = PH7_VmExtractClass(pVm,"Dom\\HTMLDocument",
		sizeof("Dom\\HTMLDocument")-1,FALSE,0);
	ph7_class_instance *pThis = pClass ? PH7_NewClassInstance(pVm,pClass) : 0;
	phl_xmldoc *pShell = pThis ? PH7_LibxmlNewDoc(pVm,pDoc) : 0;
	phl_domnode *pRes = pShell ? DomNewRes(pVm,pShell,pDoc) : 0;
	if( pDoc ){
		/* php builds the tree on an HTML document (htmlNewDocNoDtD): its
		 * nodeType -- from the document, its root's parentNode, any node's
		 * ownerDocument -- is XML_HTML_DOCUMENT_NODE, 13, not 9 */
		pDoc->type = XML_HTML_DOCUMENT_NODE;
	}
	if( pRes == 0 ){
		if( pShell == 0 ){
			xmlFreeDoc(pDoc);
		}
		if( pThis ){
			PH7_ClassInstanceUnref(pThis);
		}
		return 0;
	}
	PH7_NativeSetAttrInt(pVm,pThis,DOM_DFLAGS,DOM_F_DEFAULT|DOM_F_MODERN|DOM_F_HTML);
	DomSetRes(pVm,pThis,pRes);
	PH7_NativeSetAttrObj(pVm,pThis,DOM_DOC,pThis);
	return pThis;
}
/* The empty HTML document both producers start from: no children at all, the
 * encoding the caller spelled, and `about:blank` for a document that came from
 * nowhere -- the same URI `Dom\XMLDocument::createEmpty()` states. */
static ph7_class_instance * DomBuildHtmlDoc(ph7_context *pCtx,const char *zEnc)
{
	xmlDocPtr pDoc = xmlNewDoc((const xmlChar *)"1.0");
	if( pDoc == 0 ){
		return 0;
	}
	pDoc->encoding = xmlStrdup((const xmlChar *)zEnc);
	pDoc->URL = xmlStrdup((const xmlChar *)"about:blank");
	pDoc->standalone = 1;
	return DomNewHtmlDoc(pCtx,pDoc);
}
/*
 * Dom\HTMLDocument::createEmpty(string $encoding = 'UTF-8'): Dom\HTMLDocument
 *
 * A document with NOTHING in it -- no doctype, no `<html>`, `childNodes` empty
 * -- which is what separates it from `Dom\Implementation::createHTMLDocument()`
 * below. There is no `$version` here: an HTML document has no XML version to
 * state, and `xmlVersion` is not even a property of one.
 */
DOM_METHOD(vm_builtin_DomHTMLDocument_createEmpty)
{
	int nEnc = 0;
	const char *zEnc = nArg > 0 ? ph7_value_to_string(apArg[0],&nEnc) : "UTF-8";
	ph7_class_instance *pThis;
	if( nArg < 1 ){
		nEnc = (int)SyStrlen(zEnc);
	}
	if( nEnc != (int)SyStrlen(zEnc) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"Dom\\HTMLDocument::createEmpty(): Argument #1 ($encoding) must not contain any null bytes");
	}
	if( DomEncCanonName(zEnc,nEnc) == 0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"Dom\\HTMLDocument::createEmpty(): Argument #1 ($encoding) must be a valid document encoding");
	}
	pThis = DomBuildHtmlDoc(pCtx,zEnc);
	if( pThis == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	return DomResultOwned(pCtx,pThis);
}
/*
 * The two parsing producers, `Dom\HTMLDocument::createFromString(string $source,
 * int $options = 0, ?string $overrideEncoding = null)` and its `createFromFile`
 * twin.
 *
 * php parses HTML for this tree through lexbor, and the tree it answers is not
 * the one libxml's HTML parser builds: an implied `<head>` and an implied
 * `<tbody>` are both there, and neither is reachable from `htmlReadMemory` at
 * any option setting. The algorithm is therefore ours -- PH7_Html5Parse --
 * over the same libxml tree every other door of this family reads.
 *
 * Only FOUR of libxml's option bits are spellable here, and php names them in
 * the refusal when a fifth is: this is not the 2004 parser's whole option word
 * under a new name. The diagnostics are the algorithm's own, not libxml's, so
 * they do not go through the structured channel -- they are plain warnings,
 * which is what php prints for them, and `LIBXML_NOERROR` is what silences one.
 */
typedef struct dom_html5_errctx dom_html5_errctx;
struct dom_html5_errctx {
	ph7_context *pCtx;
	int bQuiet;
	/*
	 * php prints every TOKENIZER diagnostic of a parse before any TREE one,
	 * whatever order the source put them in -- lexbor hands it two lists and
	 * it walks them in turn.  Both are collected as NUL-terminated runs and
	 * flushed in that order once the parse is over.
	 */
	SyBlob sTok;
	SyBlob sTree;
};
static void DomHtml5Err(void *pUser,const char *zKind,const char *zName,
	sxu32 iLine,sxu32 iCol,sxu32 iCol2)
{
	dom_html5_errctx *pErr = (dom_html5_errctx *)pUser;
	SyBlob *pOut = (zKind[0] == 't' && zKind[1] == 'o') ? &pErr->sTok : &pErr->sTree;
	if( pErr->bQuiet ){
		return;
	}
	/* php prints the span of the token's NAME, and a one-character span as a
	 * single number rather than as `n-n`. */
	if( iCol2 > iCol ){
		SyBlobFormat(pOut,"%s error %s in Entity, line: %u, column: %u-%u",
			zKind,zName,(unsigned int)iLine,
			(unsigned int)iCol,(unsigned int)iCol2);
	}else{
		SyBlobFormat(pOut,"%s error %s in Entity, line: %u, column: %u",
			zKind,zName,(unsigned int)iLine,(unsigned int)iCol);
	}
	SyBlobAppend(pOut,"",1);
}
/* Flush one collected run of diagnostics, in the order it was collected. */
static void DomHtml5Flush(ph7_context *pCtx,SyBlob *pRun)
{
	const char *zCur = (const char *)SyBlobData(pRun);
	const char *zEnd = zCur + SyBlobLength(pRun);
	while( zCur < zEnd ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,zCur);
		zCur += SyStrlen(zCur) + 1;
	}
}
/*
 * The HTML producers read their file through the STREAM layer, where the XML
 * ones read it through libxml: php's HTML parser is lexbor, which never had a
 * libxml I/O channel to fail in, so the refusal a missing path draws here is
 * php's own `Failed to open stream` and not the `failed to load external
 * entity` its XML twin prints for the same path.
 */
static int DomHtml5ReadFile(ph7_context *pCtx,const char *zFile,int nFile,SyBlob *pBody)
{
	ph7_vm *pVm = pCtx->pVm;
	const ph7_io_stream *pStream;
	void *pHandle;
	SyBlobInit(pBody,&pVm->sAllocator);
	pStream = PH7_VmGetStreamDevice(pVm,&zFile,nFile);
	pHandle = (pStream && pStream->xRead) ? PH7_StreamOpenHandle(pVm,pStream,zFile,
		PH7_IO_OPEN_RDONLY,FALSE,0,FALSE,0,ph7_function_name(pCtx)) : 0;
	if( pHandle == 0 ){
		VfsThrowOpenWarning(pCtx,zFile);
		return 0;
	}
	PH7_StreamReadWholeFile(pHandle,pStream,pBody);
	PH7_StreamCloseHandle(pStream,pHandle);
	return 1;
}
static int DomHtml5Create(ph7_context *pCtx,int nArg,ph7_value **apArg,int bFile)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zFn = bFile ? "Dom\\HTMLDocument::createFromFile"
		: "Dom\\HTMLDocument::createFromString";
	const sxi64 iAllowed = (sxi64)XML_PARSE_NOERROR | (sxi64)XML_PARSE_COMPACT
		| (sxi64)HTML_PARSE_NOIMPLIED | (sxi64)DOM_HTML_NO_DEFAULT_NS;
	sxi64 iOpts = nArg > 1 ? ph7_value_to_int64(apArg[1]) : 0;
	const char *zSrc;
	int nSrc = 0,nEnc = 0,iFlags = 0;
	const char *zEnc = (nArg > 2 && !ph7_value_is_null(apArg[2]))
		? ph7_value_to_string(apArg[2],&nEnc) : 0;
	/* The encoding the parse runs under, and the one the document keeps: the
	 * label the caller spelled names it, and the document states the NAME. A
	 * parse with no override is UTF-8's. */
	const char *zCanon = "UTF-8";
	int nBom = 0,bQuirks = 1;
	dom_html5_errctx sErr;
	ph7_class_instance *pThis;
	phl_domnode *pRes;
	SyBlob sBody,sText,sPath;
	xmlDocPtr pDoc;
	zSrc = nArg > 0 ? ph7_value_to_string(apArg[0],&nSrc) : "";
	if( bFile && nSrc != (int)SyStrlen(zSrc) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #1 ($path) must not contain any null bytes",zFn);
	}
	if( (iOpts & ~iAllowed) != 0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #2 ($options) contains invalid flags (allowed flags: "
			"LIBXML_NOERROR, LIBXML_COMPACT, LIBXML_HTML_NOIMPLIED, "
			"Dom\\HTML_NO_DEFAULT_NS)",zFn);
	}
	if( zEnc ){
		if( nEnc != (int)SyStrlen(zEnc) ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"%s(): Argument #3 ($overrideEncoding) must not contain any null bytes",zFn);
		}
		zCanon = DomEncCanonName(zEnc,nEnc);
		if( zCanon == 0 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"%s(): Argument #3 ($overrideEncoding) must be a valid document encoding",zFn);
		}
	}
	if( bFile && nSrc < 1 ){
		/* The empty path is the ONE refusal on this class that does not name
		 * the method it came from: php raises it from the stream layer. */
		return PH7_VmThrowException(pCtx,"ValueError","Path must not be empty");
	}
	if( bFile ){
		if( !DomHtml5ReadFile(pCtx,zSrc,nSrc,&sBody) ){
			SyBlobRelease(&sBody);
			return PH7_VmThrowException(pCtx,"Exception",
				"Cannot open file '%.*s'",nSrc,zSrc);
		}
		SyBlobInit(&sPath,&pVm->sAllocator);
		{
			/* php names a PLAIN file by the path it opened, as a file:// URI,
			 * and anything a wrapper read by the name as written */
			const char *zLocal = zSrc;
			if( nSrc >= (int)sizeof("file:///")-1
			 && SyStrnicmp(zSrc,"file:///",sizeof("file:///")-1) == 0 ){
				zLocal = zSrc + sizeof("file://")-1;
			}else if( nSrc >= (int)sizeof("file://localhost/")-1
			 && SyStrnicmp(zSrc,"file://localhost/",sizeof("file://localhost/")-1) == 0 ){
				zLocal = zSrc + sizeof("file://localhost")-1;
			}else if( PH7_VmUrlSchemeLen(zSrc,nSrc) > 0 || DomIsStreamPath(zSrc) ){
				zLocal = 0;
			}
			if( zLocal ){
				SyBlob sAbs;
				xmlChar *zConv,*zUri;
				DomAbsPath(pCtx,zLocal,&sAbs);
				zConv = xmlPathToURI((const xmlChar *)SyBlobData(&sAbs));
				zUri = zConv ? DomFileUri(zConv) : 0;
				if( zUri ){
					SyBlobAppend(&sPath,zUri,(sxu32)xmlStrlen(zUri));
					xmlFree(zUri);
				}
				if( zConv ){
					xmlFree(zConv);
				}
				SyBlobRelease(&sAbs);
			}else{
				SyBlobAppend(&sPath,zSrc,(sxu32)nSrc);
			}
			SyBlobNullAppend(&sPath);
		}
	}else{
		SyBlobInit(&sBody,&pVm->sAllocator);
		SyBlobAppend(&sBody,zSrc,(sxu32)nSrc);
		SyBlobInit(&sPath,&pVm->sAllocator);
		SyBlobAppend(&sPath,"about:blank",sizeof("about:blank")-1);
		SyBlobNullAppend(&sPath);
	}
	if( iOpts & (sxi64)HTML_PARSE_NOIMPLIED ){
		iFlags |= DOM_HTML5_NOIMPLIED;
	}
	if( iOpts & (sxi64)DOM_HTML_NO_DEFAULT_NS ){
		iFlags |= DOM_HTML5_NO_DEF_NS;
	}
	if( zEnc == 0 ){
		/* No override: a byte-order mark or a `<meta>` names the encoding,
		 * and the mark is not part of the document. */
		zCanon = DomHtml5SniffEncoding((const char *)SyBlobData(&sBody),
			(int)SyBlobLength(&sBody),&nBom);
	}
	sErr.pCtx = pCtx;
	sErr.bQuiet = (iOpts & (sxi64)XML_PARSE_NOERROR) ? 1 : 0;
	SyBlobInit(&sErr.sTok,&pVm->sAllocator);
	SyBlobInit(&sErr.sTree,&pVm->sAllocator);
	/* The bytes are decoded under the name, so the parser reads UTF-8 and
	 * the tree holds it; an encoding with no converter yet passes through. */
	SyBlobInit(&sText,&pVm->sAllocator);
	if( DomEncDecode(&sText,DomEncConverter(zCanon),
		(const unsigned char *)SyBlobData(&sBody) + nBom,(int)SyBlobLength(&sBody) - nBom) ){
		pDoc = PH7_Html5Parse(&pVm->sAllocator,(const char *)SyBlobData(&sText),
			(int)SyBlobLength(&sText),iFlags,zCanon,DomHtml5Err,(void *)&sErr,&bQuirks);
	}else{
		pDoc = PH7_Html5Parse(&pVm->sAllocator,(const char *)SyBlobData(&sBody) + nBom,
			(int)SyBlobLength(&sBody) - nBom,iFlags,zCanon,DomHtml5Err,(void *)&sErr,&bQuirks);
	}
	SyBlobRelease(&sText);
	DomHtml5Flush(pCtx,&sErr.sTok);
	DomHtml5Flush(pCtx,&sErr.sTree);
	SyBlobRelease(&sErr.sTok);
	SyBlobRelease(&sErr.sTree);
	if( pDoc == 0 ){
		SyBlobRelease(&sBody);
		SyBlobRelease(&sPath);
		return PH7_ContextMemoryError(pCtx);
	}
	pDoc->URL = xmlStrdup((const xmlChar *)SyBlobData(&sPath));
	SyBlobRelease(&sBody);
	SyBlobRelease(&sPath);
	pThis = DomNewHtmlDoc(pCtx,pDoc);
	pRes = pThis ? DomResOf(pThis) : 0;
	if( pRes == 0 ){
		if( pThis ){
			PH7_ClassInstanceUnref(pThis);
		}
		return PH7_ContextMemoryError(pCtx);
	}
	/* What was parsed between a `<template>`'s tags is its CONTENT and not its
	 * children; the tree the parser handed back keeps it as children, so the
	 * split is made here, once, over the whole document. */
	DomTemplateHarvest(pRes->pShell,(xmlNodePtr)pDoc);
	pRes->pShell->bQuirks = bQuirks;
	return DomResultOwned(pCtx,pThis);
}
DOM_METHOD(vm_builtin_DomHTMLDocument_createFromString)
{
	return DomHtml5Create(pCtx,nArg,apArg,FALSE);
}
DOM_METHOD(vm_builtin_DomHTMLDocument_createFromFile)
{
	return DomHtml5Create(pCtx,nArg,apArg,TRUE);
}
/*
 * Dom\Implementation::createHTMLDocument(?string $title = null): Dom\HTMLDocument
 *
 * php's third producer, and an INSTANCE method where the two document-class
 * producers beside it are static. It builds the skeleton the HTML5 spec states
 * -- `<!DOCTYPE html><html><head></head><body></body></html>` -- with a
 * `<title>` in the head only when the argument is non-null, so a `''` title is
 * an EMPTY title element and a null one is no element at all.
 *
 * Every element is minted in the HTML namespace, which is why `saveXml()` on
 * the result carries `xmlns="http://www.w3.org/1999/xhtml"` on the root where
 * `saveHtml()` -- minting no declarations at all -- does not.
 */
DOM_METHOD(vm_builtin_Dom_Implementation_createHTMLDocument)
{
	int nTitle = 0;
	const char *zTitle = (nArg > 0 && !ph7_value_is_null(apArg[0]))
		? ph7_value_to_string(apArg[0],&nTitle) : 0;
	ph7_class_instance *pThis = DomBuildHtmlDoc(pCtx,"UTF-8");
	phl_domnode *pRes = pThis ? DomResOf(pThis) : 0;
	xmlDocPtr pDoc = pRes ? (xmlDocPtr)pRes->pNode : 0;
	xmlNodePtr pHtml,pHead,pBody;
	xmlNsPtr pNs;
	if( pDoc == 0 ){
		if( pThis ){
			PH7_ClassInstanceUnref(pThis);
		}
		return PH7_ContextMemoryError(pCtx);
	}
	xmlCreateIntSubset(pDoc,(const xmlChar *)"html",0,0);
	pHtml = xmlNewDocNode(pDoc,0,(const xmlChar *)"html",0);
	pNs = pHtml ? xmlNewNs(pHtml,(const xmlChar *)DOM_XHTML_NS,0) : 0;
	/* the factory's binding, which no document spells (as the parser's) */
	DomNsMarkMinted(pNs);
	pHead = pHtml ? xmlNewDocNode(pDoc,pNs,(const xmlChar *)"head",0) : 0;
	pBody = pHead ? xmlNewDocNode(pDoc,pNs,(const xmlChar *)"body",0) : 0;
	if( pBody == 0 ){
		if( pHead ){
			xmlFreeNode(pHead);
		}
		if( pHtml ){
			xmlFreeNode(pHtml);
		}
		PH7_ClassInstanceUnref(pThis);
		return PH7_ContextMemoryError(pCtx);
	}
	xmlSetNs(pHtml,pNs);
	xmlDocSetRootElement(pDoc,pHtml);
	xmlAddChild(pHtml,pHead);
	if( zTitle ){
		xmlNodePtr pTitle = xmlNewDocNode(pDoc,pNs,(const xmlChar *)"title",0);
		if( pTitle ){
			xmlAddChild(pHead,pTitle);
			if( nTitle > 0 ){
				xmlNodePtr pTxt = xmlNewDocTextLen(pDoc,(const xmlChar *)zTitle,nTitle);
				if( pTxt ){
					xmlAddChild(pTitle,pTxt);
				}
			}
		}
	}
	xmlAddChild(pHtml,pBody);
	return DomResultOwned(pCtx,pThis);
}
/*
 * Dom\HTMLDocument::saveHtml(?Dom\Node $node = null): string
 * Dom\HTMLDocument::saveHtmlFile(string $filename): int|false
 *
 * The HTML5 walk above, over the whole document or over one node of it. Unlike
 * the 2004 `saveHTML()` these take no save options and read no `formatOutput`
 * -- php declares neither on this class -- and unlike the 2004 file saver this
 * one stamps NO `http-equiv` meta into the document on its way out, so the
 * bytes a file gets are exactly the bytes the string door answers.
 *
 * A node belonging to another document is the Wrong Document Error, which is
 * the only refusal either one has. `saveHtmlFile` on a path that will not open
 * warns and answers `false`, where the XML file saver answers the count.
 */
static int DomSaveHtml5(ph7_context *pCtx,int nArg,ph7_value **apArg,int bFile)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_domnode *pDocNd = DomThisNode(pCtx);
	phl_domnode *pTgt = (!bFile && nArg > 0 && !ph7_value_is_null(apArg[0])) ? DomObjArg(apArg[0]) : 0;
	const ph7_io_stream *pStream;
	const char *zFile = "";
	int nFile = 0,nOut;
	void *pHandle;
	SyBlob sOut;
	if( bFile ){
		zFile = nArg > 0 ? ph7_value_to_string(apArg[0],&nFile) : "";
		if( nFile != (int)SyStrlen(zFile) ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"Dom\\HTMLDocument::saveHtmlFile(): Argument #1 ($filename) must not contain any null bytes");
		}
		if( nFile < 1 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"Dom\\HTMLDocument::saveHtmlFile(): Argument #1 ($filename) must not be empty");
		}
	}
	if( pDocNd == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pTgt && pTgt->pShell != pDocNd->pShell ){
		return DomThrow(pCtx,DOM_ERR_WRONG_DOC);
	}
	SyBlobInit(&sOut,&pVm->sAllocator);
	DomHtmlDumpNode(&sOut,(xmlNodePtr)((pTgt && pTgt->pNode != pDocNd->pNode)
		? pTgt->pNode : pDocNd->pNode));
	/* The walk writes the tree's UTF-8; the document's encoding is what the
	 * bytes go out in, for a node's dump as much as the whole document's. */
	DomEncEncodeDump(&sOut,&pVm->sAllocator,
		DomEncConverter((const char *)((xmlDocPtr)pDocNd->pNode)->encoding));
	nOut = (int)SyBlobLength(&sOut);
	if( !bFile ){
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),nOut);
		SyBlobRelease(&sOut);
		return PH7_OK;
	}
	pStream = PH7_VmGetStreamDevice(pVm,&zFile,nFile);
	pHandle = (pStream && pStream->xWrite) ? PH7_StreamOpenHandle(pVm,pStream,zFile,
		PH7_IO_OPEN_WRONLY|PH7_IO_OPEN_CREATE|PH7_IO_OPEN_TRUNC,FALSE,0,FALSE,0,
		ph7_function_name(pCtx)) : 0;
	if( pHandle == 0 ){
		SyBlobRelease(&sOut);
		VfsThrowOpenWarning(pCtx,zFile);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nOut > 0 && pStream->xWrite(pHandle,SyBlobData(&sOut),nOut) < 0 ){
		nOut = -1;
	}
	PH7_StreamCloseHandle(pStream,pHandle);
	SyBlobRelease(&sOut);
	if( nOut < 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_int(pCtx,nOut);
	return PH7_OK;
}
DOM_METHOD(vm_builtin_DomHTMLDocument_saveHtml)
{
	return DomSaveHtml5(pCtx,nArg,apArg,FALSE);
}
DOM_METHOD(vm_builtin_DomHTMLDocument_saveHtmlFile)
{
	return DomSaveHtml5(pCtx,nArg,apArg,TRUE);
}
/* The XML writers are the XML document's own bodies under the HTML document's
 * NAME: one tree, one serializer, and only the diagnostic differs. */
DOM_METHOD(vm_builtin_DomHTMLDocument_saveXml)
{
	return DomSaveXml(pCtx,nArg,apArg,"Dom\\HTMLDocument::saveXml");
}
DOM_METHOD(vm_builtin_DomHTMLDocument_saveXmlFile)
{
	return DomSaveXmlFile(pCtx,nArg,apArg,"Dom\\HTMLDocument::saveXmlFile");
}
/*
 * php 8.4's `Dom\Implementation`, reached as `$document->implementation` or by
 * `new Dom\Implementation` -- the 2004 DOMImplementation's two XML doors under
 * the namespaced tree's rules, which are NOT the same rules.
 *
 * `hasFeature()` is gone (the 2004 table it answered from went with the old
 * API), `createHTMLDocument()` is the HTML5 producer and belongs with the rest
 * of that stage, and both doors that DO exist here diverge from their 2004
 * twins in what they refuse:
 *
 *   createDocumentType()  every argument is REQUIRED, and a name that is not a
 *                         QName is the Namespace Error where the 2004 door
 *                         takes any non-empty byte string at all. So `a:b` is a
 *                         doctype on both, and `p:q:r`, `1bad` and `a b` are
 *                         doctypes only on the old one.
 *   createDocument()      the first two arguments are required, the name runs
 *                         the namespaced element grammar (so a grammar failure
 *                         is the Invalid Character Error, and a prefix with no
 *                         namespace is the Namespace Error where the 2004 door
 *                         silently DROPS such a prefix and builds `<root/>`),
 *                         and a doctype that already belongs to a document is
 *                         simply MOVED rather than refused -- the old door's
 *                         Wrong Document Error is not raised here, so seeding a
 *                         second document takes the doctype out of the first.
 */
DOM_METHOD(vm_builtin_Dom_Implementation_createDocumentType)
{
	int nName = 0;
	const char *zName = nArg > 0 ? ph7_value_to_string(apArg[0],&nName) : "";
	const char *zPub = nArg > 1 ? ph7_value_to_string(apArg[1],0) : "";
	const char *zSys = nArg > 2 ? ph7_value_to_string(apArg[2],0) : "";
	ph7_class_instance *pObj;
	xmlDtdPtr pDtd;
	if( nName < 1 || xmlValidateQName((const xmlChar *)zName,0) != 0 ){
		return DomThrowAlways(pCtx,DOM_ERR_NAMESPACE);
	}
	pDtd = xmlNewDtd(0,(const xmlChar *)zName,
		zPub[0] ? (const xmlChar *)zPub : 0,
		zSys[0] ? (const xmlChar *)zSys : 0);
	if( pDtd == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	pObj = DomLimboWrap(pCtx->pVm,1,(xmlNodePtr)pDtd);
	if( pObj == 0 ){
		xmlFreeDtd(pDtd);
		return PH7_ContextMemoryError(pCtx);
	}
	PH7_NativeResultObject(pCtx,pObj);
	return PH7_OK;
}
DOM_METHOD(vm_builtin_Dom_Implementation_createDocument)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zUri = DomArgStrOrNull(nArg,apArg,0);
	int nName = 0;
	const char *zName = nArg > 1 ? ph7_value_to_string(apArg[1],&nName) : "";
	phl_domnode *pDtdNd = (nArg > 2 && !ph7_value_is_null(apArg[2])) ? DomObjArg(apArg[2]) : 0;
	xmlDtdPtr pDtd = pDtdNd ? (xmlDtdPtr)pDtdNd->pNode : 0;
	ph7_class_instance *pThis;
	phl_domnode *pRes;
	xmlDocPtr pDoc;
	xmlNodePtr pRoot;
	xmlNsPtr pNs;
	dom_qname sQ;
	int rc;
	/* The namespaced tree keeps no '' apart from null, here as everywhere. */
	if( zUri != 0 && zUri[0] == 0 ){
		zUri = 0;
	}
	sQ.zPrefix = sQ.zLocal = 0;
	if( nName > 0 ){
		/* An EMPTY name is a document with no root at all, which is what makes
		 * the three-argument call carrying only a doctype meaningful -- so the
		 * grammar is only asked about a name that was actually given. */
		rc = DomQNameParse(zName,zUri,DOM_QN_MELEM,&sQ);
		if( rc ){
			return DomThrowAlways(pCtx,rc);
		}
	}
	pDoc = xmlNewDoc((const xmlChar *)"1.0");
	if( pDoc == 0 ){
		DomQNameRelease(&sQ);
		return PH7_ContextMemoryError(pCtx);
	}
	/* Made from nowhere, so php's WHATWG spelling for exactly that -- the pair
	 * `Dom\XMLDocument::createEmpty()` states for the same reason. */
	pDoc->encoding = xmlStrdup((const xmlChar *)"UTF-8");
	pDoc->URL = xmlStrdup((const xmlChar *)"about:blank");
	pThis = DomNewModernDoc(pCtx,pDoc);
	if( pThis == 0 ){
		DomQNameRelease(&sQ);
		return PH7_ContextMemoryError(pCtx);
	}
	pRes = DomResOf(pThis);
	if( pDtd ){
		/* The doctype MOVES: it leaves whatever held it -- the limbo shell it
		 * was made on, or an EARLIER document seeded with it -- for this one,
		 * and every wrapper of it re-homes on adoptNode's machinery, which is
		 * what makes it answer this document as its `ownerDocument`. */
		ph7_class_instance *pDtdObj = (ph7_class_instance *)apArg[2]->x.pOther;
		/* Whatever the doctype answers TODAY as its document -- itself while it
		 * sits in limbo, an earlier document once one has been seeded with it --
		 * is the cache its wrappers have to be taken out of. */
		ph7_class_instance *pSrcDoc = PH7_NativeAttrObj(pDtdObj,DOM_DOC);
		if( pDtd->doc ){
			if( pDtd->doc->intSubset == pDtd ){
				pDtd->doc->intSubset = 0;
			}
			xmlUnlinkNode((xmlNodePtr)pDtd);
		}else{
			DomOrphanRemove(pDtdNd->pShell,(xmlNodePtr)pDtd);
		}
		pDtd->doc = pDoc;
		pDoc->intSubset = pDtd;
		DomLinkLast((xmlNodePtr)pDoc,(xmlNodePtr)pDtd);
		DomAdoptWrappers(pVm,pSrcDoc,pThis,pRes ? pRes->pShell : 0,(xmlNodePtr)pDtd);
	}
	if( sQ.zLocal ){
		pRoot = xmlNewDocNode(pDoc,0,sQ.zLocal,0);
		if( pRoot ){
			xmlDocSetRootElement(pDoc,pRoot);
			if( zUri ){
				/* php hangs the declaration on the root once the element
				 * exists, so an unprefixed name under a URI takes the DEFAULT
				 * namespace and a prefixed one binds its prefix -- the same
				 * declaration a root element carries, and the writer emits it
				 * from the node. The reserved prefix is the exception: libxml
				 * will not MINT a binding for `xml`, so the document's own
				 * built-in one is what an `xml:`-prefixed root takes. */
				pNs = (sQ.zPrefix != 0
					&& xmlStrEqual(sQ.zPrefix,(const xmlChar *)"xml"))
					? xmlSearchNs(pDoc,(xmlNodePtr)pDoc,(const xmlChar *)"xml")
					: xmlNewNs(pRoot,(const xmlChar *)zUri,sQ.zPrefix);
				if( pNs ){
					/* ...minted, as createElementNS()'s: php's root carries
					 * no xmlns attribute, and its in-scope namespaces and
					 * attribute map are empty until one is written. */
					if( pNs->_private == 0 && pNs != xmlSearchNs(pDoc,(xmlNodePtr)pDoc,(const xmlChar *)"xml") ){
						DomNsMarkMinted(pNs);
					}
					xmlSetNs(pRoot,pNs);
				}
			}
		}
	}
	DomQNameRelease(&sQ);
	return DomResultOwned(pCtx,pThis);
}
/*
 * php's namespaced parsers name an encoding on a document that declared none:
 * the override if one was given, else UTF-8. The 2004 loaders leave it NULL,
 * and the difference is visible in the declaration the writers emit.
 */
static void DomModernDefaultEncoding(xmlDocPtr pDoc,const char *zEnc)
{
	if( pDoc->encoding == 0 ){
		pDoc->encoding = xmlStrdup((const xmlChar *)(zEnc ? zEnc : "UTF-8"));
	}
}
/*
 * Dom\XMLDocument::createFromString(string $source, int $options = 0,
 *                                   ?string $overrideEncoding = null)
 *
 * The 2004 loader answers `false` and leaves the receiver as it was; this one
 * has no receiver to leave, so a parse that does not produce a document is a
 * THROW -- php's DOMException 12 (SYNTAX_ERR), raised after the parser's own
 * warnings have already been drained. The empty string never reaches libxml at
 * all: php refuses it by argument, the way loadXML() does.
 *
 * `$overrideEncoding` is libxml's parse encoding, which is the third argument
 * the memory parser has always taken and the 2004 API never exposed.
 */
DOM_METHOD(vm_builtin_DomXMLDocument_createFromString)
{
	ph7_vm *pVm = pCtx->pVm;
	int nLen = 0;
	const char *zSrc = nArg > 0 ? ph7_value_to_string(apArg[0],&nLen) : "";
	int iOpts = nArg > 1 ? ph7_value_to_int(apArg[1]) : 0;
	const char *zEnc = (nArg > 2 && !ph7_value_is_null(apArg[2]))
		? ph7_value_to_string(apArg[2],0) : 0;
	ph7_class_instance *pThis;
	phl_dom_errsave sErr;
	xmlDocPtr pDoc;
	sxu32 nMark;
	if( nLen < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"Dom\\XMLDocument::createFromString(): Argument #1 ($source) must not be empty");
	}
	sErr = DomForceWarnings(pVm,(iOpts & XML_PARSE_RECOVER) != 0);
	nMark = PH7_LibxmlCaptureBegin(pVm);
	pDoc = xmlReadMemory(zSrc,nLen,0,zEnc,iOpts);
	PH7_LibxmlCaptureEndOpts(pVm,nMark,"Dom\\XMLDocument::createFromString",iOpts);
	DomRestoreWarnings(pVm,sErr);
	if( pDoc == 0 ){
		return PH7_VmThrowExceptionCode(pCtx,"DOMException",DOM_ERR_SYNTAX,
			"XML fragment is not well-formed");
	}
	DomStampCwd(pCtx,pDoc);
	DomModernDefaultEncoding(pDoc,zEnc);
	pThis = DomNewModernDoc(pCtx,pDoc);
	if( pThis == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	return DomResultOwned(pCtx,pThis);
}
/*
 * Dom\XMLDocument::createFromFile(string $path, int $options = 0,
 *                                 ?string $overrideEncoding = null)
 *
 * The same parse from a file, and the two ways it can fail are two DIFFERENT
 * refusals: a file that cannot be opened is a plain `Exception` naming the path
 * (php's own, code 0 -- it is not a DOM error), and a file that opens but does
 * not parse is the DOMException the string producer raises. Both come after the
 * I/O or parse warning the reader has already emitted.
 */
DOM_METHOD(vm_builtin_DomXMLDocument_createFromFile)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zFile = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	int nFile = 0;
	int iOpts = nArg > 1 ? ph7_value_to_int(apArg[1]) : 0;
	const char *zEnc = (nArg > 2 && !ph7_value_is_null(apArg[2]))
		? ph7_value_to_string(apArg[2],0) : 0;
	ph7_class_instance *pThis;
	phl_dom_errsave sErr;
	SyBlob sBody,sPath;
	xmlDocPtr pDoc;
	sxu32 nMark;
	zFile = nArg > 0 ? ph7_value_to_string(apArg[0],&nFile) : "";
	if( nFile != (int)SyStrlen(zFile) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"Dom\\XMLDocument::createFromFile(): Argument #1 ($path) must not contain "
			"any null bytes");
	}
	if( !PH7_DomReadFile(pCtx,zFile,nFile,"Dom\\XMLDocument::createFromFile",
			&sBody,&sPath,0) ){
		return PH7_VmThrowException(pCtx,"Exception","Cannot open file '%.*s'",
			nFile,zFile);
	}
	sErr = DomForceWarnings(pVm,(iOpts & XML_PARSE_RECOVER) != 0);
	nMark = PH7_LibxmlCaptureBegin(pVm);
	pDoc = xmlReadMemory((const char *)SyBlobData(&sBody),(int)SyBlobLength(&sBody),
		(const char *)SyBlobData(&sPath),zEnc,iOpts);
	PH7_LibxmlCaptureEndOpts(pVm,nMark,"Dom\\XMLDocument::createFromFile",iOpts);
	DomRestoreWarnings(pVm,sErr);
	SyBlobRelease(&sBody);
	SyBlobRelease(&sPath);
	if( pDoc == 0 ){
		return PH7_VmThrowExceptionCode(pCtx,"DOMException",DOM_ERR_SYNTAX,
			"XML fragment is not well-formed");
	}
	DomModernDefaultEncoding(pDoc,zEnc);
	if( pDoc->URL ){
		xmlChar *zUri = DomFileUri(pDoc->URL);
		if( zUri ){
			xmlFree((void *)pDoc->URL);
			pDoc->URL = zUri;
		}
	}
	pThis = DomNewModernDoc(pCtx,pDoc);
	if( pThis == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	return DomResultOwned(pCtx,pThis);
}
/*
 * `Dom\Node::__construct()`, which php declares FINAL PRIVATE: the whole tree is
 * unconstructible from PHP, `new Dom\Element` is "Call to private
 * Dom\Node::__construct() from global scope", and no subclass can reopen it.
 * Reflection can still invoke the body on an existing object, and php's body
 * refuses there, naming the object's class -- `Dom\NamespaceInfo` shares it.
 */
DOM_METHOD(vm_builtin_DomNode_construct)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pThis == 0 ){
		return PH7_OK;
	}
	return PH7_VmThrowException(pCtx,"Error",
		"Cannot directly construct %z, use document methods instead",&pThis->pClass->sDisp);
}

/*
 * php's DOM_GET_OBJ: a node object with no node behind it -- built by
 * newInstanceWithoutConstructor(), or a subclass whose constructor never called
 * parent::__construct() -- answers every method with "Couldn't fetch <its class>".
 * The constructor fills it, the serialization hooks refuse on their own, and a
 * DOMDocument's four loaders build the document they then hold.
 */
static sxi32 DomUninitializedGate(ph7_context *pCtx,ph7_class_instance *pThis,const SyString *pMethod)
{
	static const char *azFree[] = {
		"__construct", "__sleep", "__wakeup", "__serialize", "__unserialize",
		"load", "loadXML", "loadHTML", "loadHTMLFile",
	};
	sxu32 n;
	if( DomResOf(pThis) ){
		return PH7_OK;
	}
	for( n = 0 ; n < SX_ARRAYSIZE(azFree) ; ++n ){
		if( SyStringLength(pMethod) == SyStrlen(azFree[n])
		 && SyStrnicmp(SyStringData(pMethod),azFree[n],SyStringLength(pMethod)) == 0 ){
			return PH7_OK;
		}
	}
	return PH7_VmThrowException(pCtx,"Error","Couldn't fetch %z",&pThis->pClass->sDisp);
}
PH7_PRIVATE sxi32 PH7_VmInstallDom(ph7_vm *pVm)
{
	/* php's eighteen DOMNode properties -- all VIRTUAL there, so the object holds
	 * none of them and every one is answered by DomNodeProp -- followed by the two
	 * slots every wrapper really carries and the identity cache, which are PHL's
	 * own storage and hidden from every surface. */
	static const PH7_NativePropDef aNodeProp[] = {
		DOM_NODE_VPROPS,
		{ DOM_RES, PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
		{ DOM_DOC, PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
		/* The identity cache. Only a DOCUMENT'S is a document's; a CONSTRUCTED
		 * ownerless node is its own holder (its $__doc points at itself) and
		 * caches its tree's wrappers HERE until an insertion adopts them into
		 * a real document's cache. Empty and unread on every owned node. */
		{ DOM_NODES, PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
	};
	/* php's own signatures. Declaring `DOMNode $node` is what makes
	 * `$n->appendChild(1)` the TypeError php raises instead of a warning from
	 * reading ->__res off an int. */
	static const PH7_NativeMethodDef aNodeMethod[] = {
		{ "appendChild",    PH7_MOD_PUBLIC, "DOMNode $node", "", vm_builtin_DOMNode_appendChild },
		{ "C14N",           PH7_MOD_PUBLIC,
		  "bool $exclusive = false, bool $withComments = false, ?array $xpath = null, "
		  "?array $nsPrefixes = null", "@string|false", vm_builtin_DOMNode_C14N },
		{ "C14NFile",       PH7_MOD_PUBLIC,
		  "string $uri, bool $exclusive = false, bool $withComments = false, "
		  "?array $xpath = null, ?array $nsPrefixes = null", "@int|false",
		  vm_builtin_DOMNode_C14NFile },
		/* php declares no return type at all on this one, not even a tentative
		 * one, so the row states none either. */
		{ "cloneNode",      PH7_MOD_PUBLIC, "bool $deep = false", "", vm_builtin_DOMNode_cloneNode },
		{ "getLineNo",      PH7_MOD_PUBLIC, "", "@int", vm_builtin_DOMNode_getLineNo },
		{ "getNodePath",    PH7_MOD_PUBLIC, "", "@?string", vm_builtin_DOMNode_getNodePath },
		{ "hasAttributes",  PH7_MOD_PUBLIC, "", "@bool", vm_builtin_DOMNode_hasAttributes },
		{ "hasChildNodes",  PH7_MOD_PUBLIC, "", "@bool", vm_builtin_DOMNode_hasChildNodes },
		{ "insertBefore",   PH7_MOD_PUBLIC, "DOMNode $node, ?DOMNode $child = null", "",
		  vm_builtin_DOMNode_insertBefore },
		{ "isDefaultNamespace", PH7_MOD_PUBLIC, "string $namespace", "@bool",
		  vm_builtin_DOMNode_isDefaultNamespace },
		{ "isSameNode",     PH7_MOD_PUBLIC, "DOMNode $otherNode", "@bool", vm_builtin_DOMNode_isSameNode },
		{ "isEqualNode",    PH7_MOD_PUBLIC, "?DOMNode $otherNode", "bool",
		  vm_builtin_DOMNode_isEqualNode },
		{ "isSupported",    PH7_MOD_PUBLIC, "string $feature, string $version", "@bool",
		  vm_builtin_DOMNode_isSupported },
		{ "lookupNamespaceURI", PH7_MOD_PUBLIC, "?string $prefix", "@?string",
		  vm_builtin_DOMNode_lookupNamespaceURI },
		{ "lookupPrefix",   PH7_MOD_PUBLIC, "string $namespace", "@?string",
		  vm_builtin_DOMNode_lookupPrefix },
		/* php runs the same walk normalizeDocument() does, from the receiver. */
		{ "normalize",      PH7_MOD_PUBLIC, "", "@void", vm_builtin_DOMDocument_normalizeDocument },
		{ "removeChild",    PH7_MOD_PUBLIC, "DOMNode $child", "", vm_builtin_DOMNode_removeChild },
		{ "replaceChild",   PH7_MOD_PUBLIC, "DOMNode $node, DOMNode $child", "",
		  vm_builtin_DOMNode_replaceChild },
		/* php's declared type names DOMNameSpaceNode, a class PHL does not have;
		 * the row states it anyway so Reflection reports php's, and nothing can
		 * be handed one. (php's own zpp rejects a NON-object here with a
		 * "?object" message instead -- recorded, the error-format class.) */
		{ "contains",       PH7_MOD_PUBLIC, "DOMNode|DOMNameSpaceNode|null $other", "bool",
		  vm_builtin_DOMNode_contains },
		{ "getRootNode",    PH7_MOD_PUBLIC, "?array $options = null", "DOMNode",
		  vm_builtin_DOMNode_getRootNode },
		{ "compareDocumentPosition", PH7_MOD_PUBLIC, "DOMNode $other", "int",
		  vm_builtin_DOMNode_compareDocumentPosition },
		/* The refusal MACHINERY, not decoration: serialize() finds __sleep and
		 * unserialize() calls __wakeup, so a subclass declaring either escapes. */
		{ "__sleep",        PH7_MOD_PUBLIC, "", "array", vm_builtin_DOMNode_sleep },
		{ "__wakeup",       PH7_MOD_PUBLIC, "", "void", vm_builtin_DOMNode_wakeup },
	};
	/* php declares the six on DOMNode; every node class inherits them. */
	static const PH7_NativeConstDef aNodeConst[] = {
		{ "DOCUMENT_POSITION_DISCONNECTED", PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT,
		  DOM_POS_DISCONNECTED, 0, 0.0 },
		{ "DOCUMENT_POSITION_PRECEDING", PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT,
		  DOM_POS_PRECEDING, 0, 0.0 },
		{ "DOCUMENT_POSITION_FOLLOWING", PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT,
		  DOM_POS_FOLLOWING, 0, 0.0 },
		{ "DOCUMENT_POSITION_CONTAINS", PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT,
		  DOM_POS_CONTAINS, 0, 0.0 },
		{ "DOCUMENT_POSITION_CONTAINED_BY", PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT,
		  DOM_POS_CONTAINED_BY, 0, 0.0 },
		{ "DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC", PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT,
		  DOM_POS_IMPL_SPEC, 0, 0.0 },
	};
	/* php's twenty-two, in its own declaration order. Nine are the XML declaration
	 * and the document's URI read straight off libxml, three are the DOMParentNode
	 * trio, and seven are the directives DOM_DFLAGS holds -- none of them a slot,
	 * which is what makes php's `(array)$doc` an EMPTY array. */
	static const PH7_NativePropDef aDocProp[] = {
		DOM_VPROP("doctype","?DOMDocumentType"),
		DOM_VPROP("implementation","DOMImplementation"),
		DOM_VPROP("documentElement","?DOMElement"),
		DOM_VPROP("actualEncoding","?string"),
		DOM_VPROP("encoding","?string"),
		DOM_VPROP("xmlEncoding","?string"),
		DOM_VPROP("standalone","bool"),
		DOM_VPROP("xmlStandalone","bool"),
		DOM_VPROP("version","?string"),
		DOM_VPROP("xmlVersion","?string"),
		DOM_VPROP("strictErrorChecking","bool"),
		DOM_VPROP("documentURI","?string"),
		DOM_VPROP("config","mixed"),
		DOM_VPROP("formatOutput","bool"),
		DOM_VPROP("validateOnParse","bool"),
		DOM_VPROP("resolveExternals","bool"),
		DOM_VPROP("preserveWhiteSpace","bool"),
		DOM_VPROP("recover","bool"),
		DOM_VPROP("substituteEntities","bool"),
		DOM_PARENT_VPROPS,
		/* The seven directives, as the one word that holds them. */
		{ DOM_DFLAGS,           PH7_MOD_PUBLIC|PH7_MOD_HIDDEN,
		  { 0, 0, PH7_NATIVE_VAL_INT, DOM_F_DEFAULT, 0, 0.0 }, 0 },
		/* The identity cache DomWrap keys by node pointer. */
		{ DOM_NODES,            PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
		/* ...and the base-class => user-class table registerNodeClass writes. */
		{ DOM_NCLS,             PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
	};
	static const PH7_NativeMethodDef aDocMethod[] = {
		{ "__construct",          PH7_MOD_PUBLIC, "string $version = '1.0', string $encoding = ''", "",
		  vm_builtin_DOMDocument_construct },
		{ "createAttribute",      PH7_MOD_PUBLIC, "string $localName", "",
		  vm_builtin_DOMDocument_createAttribute },
		{ "createAttributeNS",    PH7_MOD_PUBLIC, "?string $namespace, string $qualifiedName", "",
		  vm_builtin_DOMDocument_createAttributeNS },
		{ "createCDATASection",   PH7_MOD_PUBLIC, "string $data", "",
		  vm_builtin_DOMDocument_createCDATASection },
		{ "createComment",        PH7_MOD_PUBLIC, "string $data", "@DOMComment",
		  vm_builtin_DOMDocument_createComment },
		{ "createDocumentFragment", PH7_MOD_PUBLIC, "", "@DOMDocumentFragment",
		  vm_builtin_DOMDocument_createFragment },
		{ "createElement",        PH7_MOD_PUBLIC, "string $localName, string $value = ''", "",
		  vm_builtin_DOMDocument_createElement },
		/* php declares no return type at all on this one either -- its answer is
		 * `DOMElement|false` and it never wrote that down. */
		{ "createElementNS",      PH7_MOD_PUBLIC,
		  "?string $namespace, string $qualifiedName, string $value = ''", "",
		  vm_builtin_DOMDocument_createElementNS },
		{ "createEntityReference", PH7_MOD_PUBLIC, "string $name", "",
		  vm_builtin_DOMDocument_createEntityRef },
		{ "createProcessingInstruction", PH7_MOD_PUBLIC, "string $target, string $data = ''", "",
		  vm_builtin_DOMDocument_createPI },
		{ "createTextNode",       PH7_MOD_PUBLIC, "string $data", "@DOMText",
		  vm_builtin_DOMDocument_createTextNode },
		{ "getElementById",       PH7_MOD_PUBLIC, "string $elementId", "@?DOMElement",
		  vm_builtin_DOMDocument_getElementById },
		{ "getElementsByTagName", PH7_MOD_PUBLIC, "string $qualifiedName", "@DOMNodeList",
		  vm_builtin_Dom_getElementsByTagName },
		{ "getElementsByTagNameNS", PH7_MOD_PUBLIC, "?string $namespace, string $localName",
		  "@DOMNodeList", vm_builtin_Dom_getElementsByTagNameNS },
		/* php declares no return type on this one either: `DOMNode|false`. */
		{ "importNode",           PH7_MOD_PUBLIC, "DOMNode $node, bool $deep = false", "",
		  vm_builtin_DOMDocument_importNode },
		{ "load",                 PH7_MOD_PUBLIC, "string $filename, int $options = 0", "@bool",
		  vm_builtin_DOMDocument_load },
		{ "loadXML",              PH7_MOD_PUBLIC, "string $source, int $options = 0", "@bool",
		  vm_builtin_DOMDocument_loadXML },
		{ "normalizeDocument",    PH7_MOD_PUBLIC, "", "@void", vm_builtin_DOMDocument_normalizeDocument },
		{ "registerNodeClass",    PH7_MOD_PUBLIC, "string $baseClass, ?string $extendedClass",
		  "@true", vm_builtin_DOMDocument_registerNodeClass },
		{ "save",                 PH7_MOD_PUBLIC, "string $filename, int $options = 0", "@int|false",
		  vm_builtin_DOMDocument_save },
		{ "loadHTML",             PH7_MOD_PUBLIC, "string $source, int $options = 0", "@bool",
		  vm_builtin_DOMDocument_loadHTML },
		{ "loadHTMLFile",         PH7_MOD_PUBLIC, "string $filename, int $options = 0", "@bool",
		  vm_builtin_DOMDocument_loadHTMLFile },
		{ "saveHTML",             PH7_MOD_PUBLIC, "?DOMNode $node = null", "@string|false",
		  vm_builtin_DOMDocument_saveHTML },
		{ "saveHTMLFile",         PH7_MOD_PUBLIC, "string $filename", "@int|false",
		  vm_builtin_DOMDocument_saveHTMLFile },
		{ "saveXML",              PH7_MOD_PUBLIC, "?DOMNode $node = null, int $options = 0", "@string|false",
		  vm_builtin_DOMDocument_saveXML },
		{ "schemaValidate",       PH7_MOD_PUBLIC, "string $filename, int $flags = 0", "@bool",
		  vm_builtin_DOMDocument_schemaValidate },
		{ "schemaValidateSource", PH7_MOD_PUBLIC, "string $source, int $flags = 0", "@bool",
		  vm_builtin_DOMDocument_schemaValidateSource },
		/* php declares no option word on the RelaxNG pair at all. */
		{ "relaxNGValidate",       PH7_MOD_PUBLIC, "string $filename", "@bool",
		  vm_builtin_DOMDocument_relaxNGValidate },
		{ "relaxNGValidateSource", PH7_MOD_PUBLIC, "string $source", "@bool",
		  vm_builtin_DOMDocument_relaxNGValidateSource },
		{ "validate",             PH7_MOD_PUBLIC, "", "@bool",
		  vm_builtin_DOMDocument_validate },
		{ "xinclude",             PH7_MOD_PUBLIC, "int $options = 0", "@int|false",
		  vm_builtin_DOMDocument_xinclude },
		{ "adoptNode",            PH7_MOD_PUBLIC, "DOMNode $node", "@DOMNode|false",
		  vm_builtin_DOMDocument_adoptNode },
		/* The DOMParentNode three: real (non-tentative) void, one untyped
		 * variadic -- php's own rows, screened inside the body. */
		{ "append",          PH7_MOD_PUBLIC, "...$nodes", "void", vm_builtin_Dom_append },
		{ "prepend",         PH7_MOD_PUBLIC, "...$nodes", "void", vm_builtin_Dom_prepend },
		{ "replaceChildren", PH7_MOD_PUBLIC, "...$nodes", "void", vm_builtin_Dom_replaceChildren },
	};
	static const PH7_NativeMethodDef aElemMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC,
		  "string $qualifiedName, ?string $value = null, string $namespace = ''", "",
		  vm_builtin_DOMElement_construct },
		{ "getAttribute",         PH7_MOD_PUBLIC, "string $qualifiedName", "@string",
		  vm_builtin_DOMElement_getAttribute },
		{ "getAttributeNames",    PH7_MOD_PUBLIC, "", "array",
		  vm_builtin_DOMElement_getAttributeNames },
		{ "getAttributeNS",       PH7_MOD_PUBLIC, "?string $namespace, string $localName", "@string",
		  vm_builtin_DOMElement_getAttributeNS },
		/* php declares no return type at all on the five that hand out a NODE --
		 * not even a tentative one -- because their answer is a union it never
		 * wrote down. The rows state none either. */
		{ "getAttributeNode",     PH7_MOD_PUBLIC, "string $qualifiedName", "",
		  vm_builtin_DOMElement_getAttributeNode },
		{ "getAttributeNodeNS",   PH7_MOD_PUBLIC, "?string $namespace, string $localName", "",
		  vm_builtin_DOMElement_getAttributeNodeNS },
		{ "getElementsByTagName", PH7_MOD_PUBLIC, "string $qualifiedName", "@DOMNodeList",
		  vm_builtin_Dom_getElementsByTagName },
		{ "getElementsByTagNameNS", PH7_MOD_PUBLIC, "?string $namespace, string $localName",
		  "@DOMNodeList", vm_builtin_Dom_getElementsByTagNameNS },
		{ "hasAttribute",         PH7_MOD_PUBLIC, "string $qualifiedName", "@bool",
		  vm_builtin_DOMElement_hasAttribute },
		{ "hasAttributeNS",       PH7_MOD_PUBLIC, "?string $namespace, string $localName", "@bool",
		  vm_builtin_DOMElement_hasAttributeNS },
		{ "removeAttribute",      PH7_MOD_PUBLIC, "string $qualifiedName", "@bool",
		  vm_builtin_DOMElement_removeAttribute },
		{ "removeAttributeNS",    PH7_MOD_PUBLIC, "?string $namespace, string $localName", "@void",
		  vm_builtin_DOMElement_removeAttributeNS },
		{ "removeAttributeNode",  PH7_MOD_PUBLIC, "DOMAttr $attr", "",
		  vm_builtin_DOMElement_removeAttributeNode },
		{ "setAttribute",         PH7_MOD_PUBLIC, "string $qualifiedName, string $value", "",
		  vm_builtin_DOMElement_setAttribute },
		{ "setAttributeNS",       PH7_MOD_PUBLIC,
		  "?string $namespace, string $qualifiedName, string $value", "@void",
		  vm_builtin_DOMElement_setAttributeNS },
		{ "setAttributeNode",     PH7_MOD_PUBLIC, "DOMAttr $attr", "",
		  vm_builtin_DOMElement_setAttributeNode },
		{ "setAttributeNodeNS",   PH7_MOD_PUBLIC, "DOMAttr $attr", "",
		  vm_builtin_DOMElement_setAttributeNodeNS },
		{ "setIdAttribute",       PH7_MOD_PUBLIC, "string $qualifiedName, bool $isId", "@void",
		  vm_builtin_DOMElement_setIdAttribute },
		{ "setIdAttributeNS",     PH7_MOD_PUBLIC,
		  "string $namespace, string $qualifiedName, bool $isId", "@void",
		  vm_builtin_DOMElement_setIdAttributeNS },
		{ "setIdAttributeNode",   PH7_MOD_PUBLIC, "DOMAttr $attr, bool $isId", "@void",
		  vm_builtin_DOMElement_setIdAttributeNode },
		{ "toggleAttribute",      PH7_MOD_PUBLIC, "string $qualifiedName, ?bool $force = null", "bool",
		  vm_builtin_DOMElement_toggleAttribute },
		/* The DOMChildNode four, php's order on this class. */
		{ "remove",          PH7_MOD_PUBLIC, "", "void", vm_builtin_Dom_removeSelf },
		{ "before",          PH7_MOD_PUBLIC, "...$nodes", "void", vm_builtin_Dom_before },
		{ "after",           PH7_MOD_PUBLIC, "...$nodes", "void", vm_builtin_Dom_after },
		{ "replaceWith",     PH7_MOD_PUBLIC, "...$nodes", "void", vm_builtin_Dom_replaceWith },
		{ "append",          PH7_MOD_PUBLIC, "...$nodes", "void", vm_builtin_Dom_append },
		{ "prepend",         PH7_MOD_PUBLIC, "...$nodes", "void", vm_builtin_Dom_prepend },
		{ "replaceChildren", PH7_MOD_PUBLIC, "...$nodes", "void", vm_builtin_Dom_replaceChildren },
		/* The 8.3 pair. php declares the first's return as a plain ?DOMElement
		 * and the second's as a real void. */
		{ "insertAdjacentElement", PH7_MOD_PUBLIC, "string $where, DOMElement $element",
		  "?DOMElement", vm_builtin_DOMElement_insertAdjacentElement },
		{ "insertAdjacentText",    PH7_MOD_PUBLIC, "string $where, string $data", "void",
		  vm_builtin_DOMElement_insertAdjacentText },
	};
	static const PH7_NativeMethodDef aAttrMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC, "string $name, string $value = ''", "",
		  vm_builtin_DOMAttr_construct },
		{ "isId",    PH7_MOD_PUBLIC, "", "@bool", vm_builtin_DOMAttr_isId },
	};
	static const PH7_NativeMethodDef aCharMethod[] = {
		/* Every offset and count here is in UTF-8 CHARACTERS, php's unit. */
		{ "appendData",    PH7_MOD_PUBLIC, "string $data", "@true",
		  vm_builtin_DOMCharacterData_appendData },
		{ "substringData", PH7_MOD_PUBLIC, "int $offset, int $count", "",
		  vm_builtin_DOMCharacterData_substringData },
		{ "insertData",    PH7_MOD_PUBLIC, "int $offset, string $data", "@bool",
		  vm_builtin_DOMCharacterData_insertData },
		{ "deleteData",    PH7_MOD_PUBLIC, "int $offset, int $count", "@bool",
		  vm_builtin_DOMCharacterData_deleteData },
		{ "replaceData",   PH7_MOD_PUBLIC, "int $offset, int $count, string $data", "@bool",
		  vm_builtin_DOMCharacterData_replaceData },
		/* The DOMChildNode four, php's order on THIS class -- replaceWith
		 * leads here where DOMElement's list starts at remove. */
		{ "replaceWith", PH7_MOD_PUBLIC, "...$nodes", "void", vm_builtin_Dom_replaceWith },
		{ "remove",      PH7_MOD_PUBLIC, "", "void", vm_builtin_Dom_removeSelf },
		{ "before",      PH7_MOD_PUBLIC, "...$nodes", "void", vm_builtin_Dom_before },
		{ "after",       PH7_MOD_PUBLIC, "...$nodes", "void", vm_builtin_Dom_after },
	};
	static const PH7_NativeMethodDef aPiMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC, "string $name, string $value = ''", "",
		  vm_builtin_DOMProcessingInstruction_construct },
	};
	static const PH7_NativeMethodDef aFragMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC, "", "",
		  vm_builtin_DOMDocumentFragment_construct },
		{ "appendXML", PH7_MOD_PUBLIC, "string $data", "@bool",
		  vm_builtin_DOMDocumentFragment_appendXML },
		{ "append",          PH7_MOD_PUBLIC, "...$nodes", "void", vm_builtin_Dom_append },
		{ "prepend",         PH7_MOD_PUBLIC, "...$nodes", "void", vm_builtin_Dom_prepend },
		{ "replaceChildren", PH7_MOD_PUBLIC, "...$nodes", "void", vm_builtin_Dom_replaceChildren },
	};
	static const PH7_NativeMethodDef aTextMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC, "string $data = ''", "",
		  vm_builtin_DOMText_construct },
		/* php's 8.x rename and the name it renamed, one body. */
		{ "isWhitespaceInElementContent", PH7_MOD_PUBLIC, "", "@bool",
		  vm_builtin_DOMText_isWhitespace },
		{ "isElementContentWhitespace",   PH7_MOD_PUBLIC, "", "@bool",
		  vm_builtin_DOMText_isWhitespace },
		{ "splitText", PH7_MOD_PUBLIC, "int $offset", "", vm_builtin_DOMText_splitText },
	};
	static const PH7_NativeMethodDef aEntRefMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC, "string $name", "",
		  vm_builtin_DOMEntityReference_construct },
	};
	/* The DTD half declares no method of its own at all -- php's whole
	 * DOMDocumentType surface is properties over DOMNode's method list. */
	/* php's factory class: three ordinary instance methods and no state. */
	static const PH7_NativeMethodDef aImplMethod[] = {
		{ "hasFeature", PH7_MOD_PUBLIC, "string $feature, string $version", "@bool",
		  vm_builtin_DOMImplementation_hasFeature },
		{ "createDocumentType", PH7_MOD_PUBLIC,
		  "string $qualifiedName, string $publicId = '', string $systemId = ''", "",
		  vm_builtin_DOMImplementation_createDocumentType },
		{ "createDocument", PH7_MOD_PUBLIC,
		  "?string $namespace = null, string $qualifiedName = '', "
		  "?DOMDocumentType $doctype = null", "@DOMDocument",
		  vm_builtin_DOMImplementation_createDocument },
	};
	/* The comment and CDATA constructors -- the only method either class
	 * declares of its own; php's CDATA data is REQUIRED where the other two
	 * default. */
	static const PH7_NativeMethodDef aCommentMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC, "string $data = ''", "",
		  vm_builtin_DOMComment_construct },
	};
	static const PH7_NativeMethodDef aCdataMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC, "string $data", "",
		  vm_builtin_DOMCdataSection_construct },
	};
	/* DOMNodeList and DOMNamedNodeMap share a slot layout: what a live view is OF
	 * ($__owner), the document to wrap results against ($__doc), and -- for the
	 * two node-list kinds -- the tag name or the frozen snapshot. */
	static const PH7_NativePropDef aListProp[] = {
		/* php's one declared property on either class, and virtual there too. */
		DOM_VPROP("length","int"),
		{ DNL_KIND,      PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_INT,    0, 0, 0.0 }, 0 },
		{ DOM_DOC,       PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL,   0, 0, 0.0 }, 0 },
		{ DNL_OWNER,     PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL,   0, 0, 0.0 }, 0 },
		{ DNL_NAME,      PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_STRING, 0, "", 0.0 }, 0 },
		/* ...and, for the namespace-aware lookup, the URI beside the name. */
		{ DNL_URI,       PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_STRING, 0, "", 0.0 }, 0 },
		/* The cached node snapshot, missed by the 2 Aug hidden-slot sweep exactly as
		 * Closure's three were: php presents no property on either class this table
		 * declares (DOMNodeList, DOMNamedNodeMap), and `__snap` was on var_dump,
		 * (array), get_object_vars, foreach, json_encode and Reflection. */
		{ DNL_SNAP_SLOT, PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL,   0, 0, 0.0 }, 0 },
	};
	/* php 8.4's Dom\ChildNode and Dom\ParentNode: the standard's own two mixins,
	 * stated as php states them. Neither is the old DOMChildNode/DOMParentNode --
	 * those keep the 2004 names and the 2004 signatures, and php declares both
	 * pairs side by side. */
	static const PH7_NativeMethodDef aDomChildNodeIf[] = {
		{ "remove",      PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "void", 0 },
		{ "before",      PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "Dom\\Node|string ...$nodes", "void", 0 },
		{ "after",       PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "Dom\\Node|string ...$nodes", "void", 0 },
		{ "replaceWith", PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "Dom\\Node|string ...$nodes", "void", 0 },
	};
	static const PH7_NativeMethodDef aDomParentNodeIf[] = {
		{ "append",          PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "Dom\\Node|string ...$nodes", "void", 0 },
		{ "prepend",         PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "Dom\\Node|string ...$nodes", "void", 0 },
		{ "replaceChildren", PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "Dom\\Node|string ...$nodes", "void", 0 },
		{ "querySelector",   PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "string $selectors", "?Dom\\Element", 0 },
		{ "querySelectorAll",PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "string $selectors", "Dom\\NodeList", 0 },
	};
	/* The collection's four, in php's declaration order. `count` and `item` are
	 * DOMNodeList's bodies -- the count and the index walk are the same -- under
	 * the new API's own return types, which are not tentative the way the 2004
	 * class's `count(): int` still is. */
	static const PH7_NativeMethodDef aDomCollMethod[] = {
		{ "item",        PH7_MOD_PUBLIC, "int $index", "?Dom\\Element",
		  vm_builtin_DOMNodeList_item },
		{ "namedItem",   PH7_MOD_PUBLIC, "string $key", "?Dom\\Element",
		  vm_builtin_DomHTMLCollection_namedItem },
		{ "count",       PH7_MOD_PUBLIC, "", "int", vm_builtin_DOMNodeList_count },
		{ "getIterator", PH7_MOD_PUBLIC, "", "Iterator", vm_builtin_Dom_getIterator },
	};
	/* The namespaced list and the two namespaced maps, each in php's own
	 * declaration order -- which is not the 2004 classes': the node list puts
	 * `item` LAST and the maps put it first. Their `count(): int` is not
	 * tentative the way DOMNodeList::count() still is, and every node type
	 * they name is a `Dom\` one. */
	static const PH7_NativeMethodDef aDomNodeListMethod[] = {
		{ "count",       PH7_MOD_PUBLIC, "", "int", vm_builtin_DOMNodeList_count },
		{ "getIterator", PH7_MOD_PUBLIC, "", "Iterator", vm_builtin_Dom_getIterator },
		{ "item",        PH7_MOD_PUBLIC, "int $index", "?Dom\\Node",
		  vm_builtin_DOMNodeList_item },
	};
	static const PH7_NativeMethodDef aDomMapMethod[] = {
		{ "item",           PH7_MOD_PUBLIC, "int $index", "?Dom\\Attr",
		  vm_builtin_DomNamedNodeMap_item },
		{ "getNamedItem",   PH7_MOD_PUBLIC, "string $qualifiedName", "?Dom\\Attr",
		  vm_builtin_DOMNamedNodeMap_getNamedItem },
		{ "getNamedItemNS", PH7_MOD_PUBLIC, "?string $namespace, string $localName",
		  "?Dom\\Attr", vm_builtin_DOMNamedNodeMap_getNamedItemNS },
		{ "count",          PH7_MOD_PUBLIC, "", "int", vm_builtin_DOMNamedNodeMap_count },
		{ "getIterator",    PH7_MOD_PUBLIC, "", "Iterator", vm_builtin_Dom_getIterator },
	};
	/* The DTD half's map answers ENTITIES and NOTATIONS, so php's three readers
	 * carry a union return rather than the attribute one. */
	static const PH7_NativeMethodDef aDomDtdMapMethod[] = {
		{ "item",           PH7_MOD_PUBLIC, "int $index", "Dom\\Entity|Dom\\Notation|null",
		  vm_builtin_DomDtdNamedNodeMap_item },
		{ "getNamedItem",   PH7_MOD_PUBLIC, "string $qualifiedName",
		  "Dom\\Entity|Dom\\Notation|null", vm_builtin_DOMNamedNodeMap_getNamedItem },
		{ "getNamedItemNS", PH7_MOD_PUBLIC, "?string $namespace, string $localName",
		  "Dom\\Entity|Dom\\Notation|null", vm_builtin_DOMNamedNodeMap_getNamedItemNS },
		{ "count",          PH7_MOD_PUBLIC, "", "int", vm_builtin_DOMNamedNodeMap_count },
		{ "getIterator",    PH7_MOD_PUBLIC, "", "Iterator", vm_builtin_Dom_getIterator },
	};
	static const PH7_NativeMethodDef aListMethod[] = {
		{ "count",       PH7_MOD_PUBLIC, "", "@int", vm_builtin_DOMNodeList_count },
		{ "getIterator", PH7_MOD_PUBLIC, "", "Iterator", vm_builtin_Dom_getIterator },
		{ "item",        PH7_MOD_PUBLIC, "int $index", "", vm_builtin_DOMNodeList_item },
	};
	static const PH7_NativeMethodDef aMapMethod[] = {
		{ "getNamedItem", PH7_MOD_PUBLIC, "string $qualifiedName", "@?DOMNode",
		  vm_builtin_DOMNamedNodeMap_getNamedItem },
		{ "getNamedItemNS", PH7_MOD_PUBLIC, "?string $namespace, string $localName", "@?DOMNode",
		  vm_builtin_DOMNamedNodeMap_getNamedItemNS },
		{ "item",         PH7_MOD_PUBLIC, "int $index", "@?DOMNode", vm_builtin_DOMNamedNodeMap_item },
		{ "count",        PH7_MOD_PUBLIC, "", "@int", vm_builtin_DOMNamedNodeMap_count },
		{ "getIterator",  PH7_MOD_PUBLIC, "", "Iterator", vm_builtin_Dom_getIterator },
	};
	/* The declaration itself, the document it belongs to, and the element that
	 * MAKES it -- php's parentNode/parentElement. */
	static const PH7_NativePropDef aNsNodeProp[] = {
		/* php's ten, in its order: a namespace declaration is not a DOMNode there,
		 * so the class states its own subset rather than inheriting one. */
		DOM_VPROP("nodeName","string"),
		DOM_VPROP("nodeValue","?string"),
		DOM_VPROP("nodeType","int"),
		DOM_VPROP("prefix","string"),
		DOM_VPROP("localName","?string"),
		DOM_VPROP("namespaceURI","?string"),
		DOM_VPROP("isConnected","bool"),
		DOM_VPROP("ownerDocument","?DOMDocument"),
		DOM_VPROP("parentNode","?DOMNode"),
		DOM_VPROP("parentElement","?DOMElement"),
		{ DOM_RES,      PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
		{ DOM_DOC,      PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
		{ DOM_NS_OWNER, PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
	};
	static const PH7_NativeMethodDef aNsNodeMethod[] = {
		{ "__sleep",  PH7_MOD_PUBLIC, "", "array", vm_builtin_DOMNode_sleep },
		{ "__wakeup", PH7_MOD_PUBLIC, "", "void", vm_builtin_DOMNode_wakeup },
	};
#define XP_HIDDEN_SLOTS \
		{ XP_DOC,    PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 }, \
		{ XP_NSDEF,  PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_BOOL, 1, 0, 0.0 }, 0 }, \
		{ XP_NSREG,  PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 }, \
		{ XP_FNMODE, PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, \
		  { 0, 0, PH7_NATIVE_VAL_INT, XP_MODE_NONE, 0, 0.0 }, 0 }, \
		{ XP_FNREG,  PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 }, \
		{ XP_NSFN,   PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 }, \
		{ XP_DEPTH,  PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_INT, 0, 0, 0.0 }, 0 },
	static const PH7_NativePropDef aXPathProp[] = {
		/* php models both as VIRTUAL: `document` is read-only because its handler
		 * has no writer -- not because the slot is `readonly`, which is why php's
		 * isReadOnly() answers false and its modifiers are 513. The values live in
		 * the two hidden slots below. */
		DOM_VPROP("document","DOMDocument"),
		DOM_VPROP("registerNodeNamespaces","bool"),
		XP_HIDDEN_SLOTS
	};
	/* php's namespaced XPath declares the same two virtuals, over the same hidden
	 * slots; only the document's declared type moves with the tree. */
	static const PH7_NativePropDef aMXPathProp[] = {
		DOM_VPROP("document","Dom\\Document"),
		DOM_VPROP("registerNodeNamespaces","bool"),
		XP_HIDDEN_SLOTS
	};
	static const PH7_NativeMethodDef aXPathMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC, "DOMDocument $document, bool $registerNodeNS = true", "",
		  vm_builtin_DOMXPath_construct },
		{ "evaluate",    PH7_MOD_PUBLIC,
		  "string $expression, ?DOMNode $contextNode = null, bool $registerNodeNS = true", "@mixed",
		  vm_builtin_DOMXPath_evaluate },
		{ "query",       PH7_MOD_PUBLIC,
		  "string $expression, ?DOMNode $contextNode = null, bool $registerNodeNS = true", "@mixed",
		  vm_builtin_DOMXPath_query },
		{ "registerNamespace", PH7_MOD_PUBLIC, "string $prefix, string $namespace", "@bool",
		  vm_builtin_DOMXPath_registerNamespace },
		{ "registerPhpFunctions", PH7_MOD_PUBLIC, "array|string|null $restrict = null", "@void",
		  vm_builtin_DOMXPath_registerPhpFunctions },
		{ "registerPhpFunctionNS", PH7_MOD_PUBLIC,
		  "string $namespaceURI, string $name, callable $callable", "void",
		  vm_builtin_DOMXPath_registerPhpFunctionNS },
		{ "quote", PH7_MOD_PUBLIC|PH7_MOD_STATIC, "string $str", "string",
		  vm_builtin_DOMXPath_quote },
	};
	/* php 8.4's `Dom\XPath`: the same seven members over the same C bodies, and
	 * the differences are all in what the signatures SAY. The document and the
	 * context node are of the namespaced tree; query() promises a `Dom\NodeList`
	 * where the 2004 one may answer false, and evaluate()'s union has no false
	 * in it either -- so an evaluation that cannot happen raises there. */
	static const PH7_NativeMethodDef aMXPathMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC,
		  "Dom\\Document $document, bool $registerNodeNS = true", "",
		  vm_builtin_DOMXPath_construct },
		{ "evaluate",    PH7_MOD_PUBLIC,
		  "string $expression, ?Dom\\Node $contextNode = null, bool $registerNodeNS = true",
		  "Dom\\NodeList|string|float|bool|null", vm_builtin_DOMXPath_evaluate },
		{ "query",       PH7_MOD_PUBLIC,
		  "string $expression, ?Dom\\Node $contextNode = null, bool $registerNodeNS = true",
		  "Dom\\NodeList", vm_builtin_DOMXPath_query },
		{ "registerNamespace", PH7_MOD_PUBLIC, "string $prefix, string $namespace", "bool",
		  vm_builtin_DOMXPath_registerNamespace },
		{ "registerPhpFunctions", PH7_MOD_PUBLIC, "array|string|null $restrict = null", "void",
		  vm_builtin_DOMXPath_registerPhpFunctions },
		{ "registerPhpFunctionNS", PH7_MOD_PUBLIC,
		  "string $namespaceURI, string $name, callable $callable", "void",
		  vm_builtin_DOMXPath_registerPhpFunctionNS },
		{ "quote", PH7_MOD_PUBLIC|PH7_MOD_STATIC, "string $str", "string",
		  vm_builtin_DOMXPath_quote },
	};
	/* Bases before subclasses: PH7_InstallNativeClasses declares the whole table
	 * before touching a method, but PH7_ClassInherit still needs the parent to
	 * exist when the child's row is declared. */
	/* php refuses to serialize a NODE class, and its refusal is the soft kind: the
	 * deny handler sits behind the __serialize()/__sleep() lookup, so a subclass that
	 * declares either one is serialized normally and the sentence says so. DOMXPath's
	 * is the HARD kind — a subclass declaring __serialize() is refused there too — and
	 * DOMNodeList/DOMNamedNodeMap are not refused at all (`0:{}`), which is what they
	 * became once serialize() stopped emitting the hidden slot. Restating the flag on
	 * every row is rule 29: a native subclass does not inherit its parent's. */
	/* php's 8.0 insertion interfaces: three untyped-variadic void methods on
	 * the parent side (the child side is DOMChildNode below).  A class row
	 * declares its methods before the implement phase runs, so nothing is
	 * stubbed abstract. */
	static const PH7_NativeMethodDef aParentNodeIf[] = {
		{ "append",          PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "...$nodes", "void", 0 },
		{ "prepend",         PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "...$nodes", "void", 0 },
		{ "replaceChildren", PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "...$nodes", "void", 0 },
	};
	static const PH7_NativeMethodDef aChildNodeIf[] = {
		{ "remove",      PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "void", 0 },
		{ "before",      PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "...$nodes", "void", 0 },
		{ "after",       PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "...$nodes", "void", 0 },
		{ "replaceWith", PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "...$nodes", "void", 0 },
	};
	/* The remaining classes' OWN declarations, each php's list in php's order.
	 * They add no storage: every row is virtual, so these tables exist only to put
	 * the names on the class -- for Reflection, for property_exists(), and for the
	 * debug table above to walk. */
	static const PH7_NativePropDef aElemProp[] = {
		DOM_VPROP("tagName","string"),
		DOM_VPROP("className","string"),
		DOM_VPROP("id","string"),
		DOM_VPROP("schemaTypeInfo","mixed"),
		DOM_PARENT_VPROPS,
		DOM_CHILD_VPROPS
	};
	static const PH7_NativePropDef aAttrProp[] = {
		DOM_VPROP("name","string"),
		DOM_VPROP("specified","bool"),
		DOM_VPROP("value","string"),
		DOM_VPROP("ownerElement","?DOMElement"),
		DOM_VPROP("schemaTypeInfo","mixed")
	};
	static const PH7_NativePropDef aCharProp[] = {
		DOM_VPROP("data","string"),
		DOM_VPROP("length","int"),
		DOM_CHILD_VPROPS
	};
	static const PH7_NativePropDef aTextProp[] = {
		DOM_VPROP("wholeText","string")
	};
	static const PH7_NativePropDef aPiProp[] = {
		DOM_VPROP("target","string"),
		DOM_VPROP("data","string")
	};
	static const PH7_NativePropDef aFragProp[] = { DOM_PARENT_VPROPS };
	static const PH7_NativePropDef aDocTypeProp[] = {
		DOM_VPROP("name","string"),
		DOM_VPROP("entities","DOMNamedNodeMap"),
		DOM_VPROP("notations","DOMNamedNodeMap"),
		DOM_VPROP("publicId","string"),
		DOM_VPROP("systemId","string"),
		DOM_VPROP("internalSubset","?string")
	};
	static const PH7_NativePropDef aEntityProp[] = {
		DOM_VPROP("publicId","?string"),
		DOM_VPROP("systemId","?string"),
		DOM_VPROP("notationName","?string"),
		DOM_VPROP("actualEncoding","?string"),
		DOM_VPROP("encoding","?string"),
		DOM_VPROP("version","?string")
	};
	/* php's pair here are plain `string`, unlike DOMEntity's same-named `?string`. */
	static const PH7_NativePropDef aNotationProp[] = {
		DOM_VPROP("publicId","string"),
		DOM_VPROP("systemId","string")
	};
	/* php's DOMException REDECLARES Exception's `$code` as a PUBLIC untyped slot --
	 * which is why `(array)$e` and `get_object_vars($e)` show a plain `code` there
	 * where every other exception mangles it, and why Reflection reports it as
	 * DOMException's own with modifiers 1. The instance keeps the position the BASE
	 * declared it in, so var_dump still prints it third. */
	static const PH7_NativePropDef aExcProp[] = {
		{ "code", PH7_MOD_PUBLIC, { 0, 0, PH7_NATIVE_VAL_INT, 0, 0, 0.0 }, 0 }
	};
	/* php 8.4's node tree. Every property below is one php declares on that
	 * class and on no other -- the four DOMNode carries that `Dom\Node` does
	 * not (`attributes`, `prefix`, `localName`, `namespaceURI`) moved down onto
	 * the element and the attribute, which are the two that can answer them.
	 *
	 * php declares `children`, `classList` and `implementation` as real typed
	 * SLOTS rather than virtual ones; those three are not stated yet and are
	 * the tree's open residual, together with its methods. */
	static const PH7_NativePropDef aMNodeProp[] = {
		DOM_MNODE_VPROPS,
		{ DOM_RES,   PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
		{ DOM_DOC,   PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
		{ DOM_NODES, PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
	};
	/*
	 * php 8.4's twenty-two, in its own declaration order -- and they are the
	 * 2004 bodies, because the WALK is the same walk: what changed between the
	 * two trees is the types on the outside, not the libxml underneath.
	 *
	 * Four differences the rows have to carry, none of them cosmetic:
	 *
	 *  - Every return type is REAL here where DOMNode's is tentative (`@`), and
	 *    the three php never wrote down at all on the old class -- cloneNode,
	 *    insertBefore's family -- are written down on this one. So a subclass
	 *    that widens a return is a compile error under `Dom\` and merely a
	 *    deprecation under `DOM`.
	 *  - Four parameters gained a `?`: isSameNode, lookupPrefix and
	 *    isDefaultNamespace take null where the 2004 pair took a bare string,
	 *    which is the standard's own signature finally stated. The bodies were
	 *    already null-tolerant -- they read an absent argument as the empty
	 *    string and screen on that -- so no body changes.
	 *  - `insertBefore`'s $child lost its default. php requires TWO arguments
	 *    here and one there; passing one is an ArgumentCountError, not a null.
	 *  - `getRootNode` takes a non-nullable `array $options = []` where the old
	 *    one takes `?array = null`. The body ignores it in both trees, exactly
	 *    as php's does.
	 *
	 * Two of DOMNode's rows are ABSENT: `hasAttributes` moved to `Dom\Element`,
	 * where only an element can answer it, and `isSupported` -- DOM Level 1's
	 * feature test -- was not carried forward at all.
	 */
	static const PH7_NativeMethodDef aMNodeMethod[] = {
		{ "__construct", PH7_MOD_PRIVATE|PH7_MOD_FINAL, "", "", vm_builtin_DomNode_construct },
		{ "getRootNode", PH7_MOD_PUBLIC, "array $options = []", "Dom\\Node",
		  vm_builtin_DOMNode_getRootNode },
		{ "hasChildNodes", PH7_MOD_PUBLIC, "", "bool", vm_builtin_DOMNode_hasChildNodes },
		{ "normalize", PH7_MOD_PUBLIC, "", "void", vm_builtin_DOMDocument_normalizeDocument },
		{ "cloneNode", PH7_MOD_PUBLIC, "bool $deep = false", "Dom\\Node",
		  vm_builtin_DOMNode_cloneNode },
		{ "isEqualNode", PH7_MOD_PUBLIC, "?Dom\\Node $otherNode", "bool",
		  vm_builtin_DOMNode_isEqualNode },
		{ "isSameNode", PH7_MOD_PUBLIC, "?Dom\\Node $otherNode", "bool",
		  vm_builtin_DOMNode_isSameNode },
		{ "compareDocumentPosition", PH7_MOD_PUBLIC, "Dom\\Node $other", "int",
		  vm_builtin_DOMNode_compareDocumentPosition },
		{ "contains", PH7_MOD_PUBLIC, "?Dom\\Node $other", "bool",
		  vm_builtin_DOMNode_contains },
		{ "lookupPrefix", PH7_MOD_PUBLIC, "?string $namespace", "?string",
		  vm_builtin_DOMNode_lookupPrefix },
		{ "lookupNamespaceURI", PH7_MOD_PUBLIC, "?string $prefix", "?string",
		  vm_builtin_DOMNode_lookupNamespaceURI },
		{ "isDefaultNamespace", PH7_MOD_PUBLIC, "?string $namespace", "bool",
		  vm_builtin_DOMNode_isDefaultNamespace },
		/* `= !`: php declares $child with no default -- Reflection reports two
		 * required parameters, where DOMNode's reports one -- and then lets the
		 * call omit it anyway, so `$p->insertBefore($n)` appends under both
		 * names and a no-argument call says "expects at least 1". */
		{ "insertBefore", PH7_MOD_PUBLIC, "Dom\\Node $node, ?Dom\\Node $child = !", "Dom\\Node",
		  vm_builtin_DOMNode_insertBefore },
		{ "appendChild", PH7_MOD_PUBLIC, "Dom\\Node $node", "Dom\\Node",
		  vm_builtin_DOMNode_appendChild },
		{ "replaceChild", PH7_MOD_PUBLIC, "Dom\\Node $node, Dom\\Node $child", "Dom\\Node",
		  vm_builtin_DOMNode_replaceChild },
		{ "removeChild", PH7_MOD_PUBLIC, "Dom\\Node $child", "Dom\\Node",
		  vm_builtin_DOMNode_removeChild },
		{ "getLineNo", PH7_MOD_PUBLIC, "", "int", vm_builtin_DOMNode_getLineNo },
		{ "getNodePath", PH7_MOD_PUBLIC, "", "string", vm_builtin_DOMNode_getNodePath },
		{ "C14N", PH7_MOD_PUBLIC,
		  "bool $exclusive = false, bool $withComments = false, ?array $xpath = null, "
		  "?array $nsPrefixes = null", "string|false", vm_builtin_DOMNode_C14N },
		{ "C14NFile", PH7_MOD_PUBLIC,
		  "string $uri, bool $exclusive = false, bool $withComments = false, "
		  "?array $xpath = null, ?array $nsPrefixes = null", "int|false",
		  vm_builtin_DOMNode_C14NFile },
		{ "__sleep", PH7_MOD_PUBLIC, "", "array", vm_builtin_DOMNode_sleep },
		{ "__wakeup", PH7_MOD_PUBLIC, "", "void", vm_builtin_DOMNode_wakeup },
	};
	/* php's five, in its own declaration order -- the 2004 bodies again, because
	 * the CUT is the same cut. What the rows carry that DOMCharacterData's do not
	 * is a real return: the four writers are `void` where the old ones answer
	 * `true`, so `$t->appendData('x')` is null under this name and true under the
	 * other, and substringData's `string` is no longer tentative. */
	static const PH7_NativeMethodDef aMCharMethod[] = {
		{ "substringData", PH7_MOD_PUBLIC, "int $offset, int $count", "string",
		  vm_builtin_DOMCharacterData_substringData },
		{ "appendData",    PH7_MOD_PUBLIC, "string $data", "void",
		  vm_builtin_DOMCharacterData_appendData },
		{ "insertData",    PH7_MOD_PUBLIC, "int $offset, string $data", "void",
		  vm_builtin_DOMCharacterData_insertData },
		{ "deleteData",    PH7_MOD_PUBLIC, "int $offset, int $count", "void",
		  vm_builtin_DOMCharacterData_deleteData },
		{ "replaceData",   PH7_MOD_PUBLIC, "int $offset, int $count, string $data", "void",
		  vm_builtin_DOMCharacterData_replaceData },
		DOM_MCHILD_METHODS
	};
	/* `Dom\Element` carries BOTH mixins, child side first -- php's order, and
	 * the reverse of the order its `implements` clause names them in. */
	/* The attribute API, php's declaration order. It is the 2004 element's set
	 * of C bodies over the same libxml attributes; what the new tree changed is
	 * the SHAPE of four answers -- an absent attribute reads null rather than
	 * "" or false, and the two writes that handed back the node they touched
	 * are plain `void` here. Each body asks its receiver's family. */
	static const PH7_NativeMethodDef aMElemMethod[] = {
		{ "hasAttributes",    PH7_MOD_PUBLIC, "", "bool",
		  vm_builtin_DOMNode_hasAttributes },
		{ "getAttributeNames", PH7_MOD_PUBLIC, "", "array",
		  vm_builtin_DOMElement_getAttributeNames },
		{ "getAttribute",     PH7_MOD_PUBLIC, "string $qualifiedName", "?string",
		  vm_builtin_DOMElement_getAttribute },
		{ "getAttributeNS",   PH7_MOD_PUBLIC, "?string $namespace, string $localName",
		  "?string", vm_builtin_DOMElement_getAttributeNS },
		{ "setAttribute",     PH7_MOD_PUBLIC, "string $qualifiedName, string $value",
		  "void", vm_builtin_DOMElement_setAttribute },
		{ "setAttributeNS",   PH7_MOD_PUBLIC,
		  "?string $namespace, string $qualifiedName, string $value", "void",
		  vm_builtin_DOMElement_setAttributeNS },
		{ "removeAttribute",  PH7_MOD_PUBLIC, "string $qualifiedName", "void",
		  vm_builtin_DOMElement_removeAttribute },
		{ "removeAttributeNS", PH7_MOD_PUBLIC, "?string $namespace, string $localName",
		  "void", vm_builtin_DOMElement_removeAttributeNS },
		{ "toggleAttribute",  PH7_MOD_PUBLIC, "string $qualifiedName, ?bool $force = null",
		  "bool", vm_builtin_DOMElement_toggleAttribute },
		{ "hasAttribute",     PH7_MOD_PUBLIC, "string $qualifiedName", "bool",
		  vm_builtin_DOMElement_hasAttribute },
		{ "hasAttributeNS",   PH7_MOD_PUBLIC, "?string $namespace, string $localName",
		  "bool", vm_builtin_DOMElement_hasAttributeNS },
		{ "getAttributeNode", PH7_MOD_PUBLIC, "string $qualifiedName", "?Dom\\Attr",
		  vm_builtin_DOMElement_getAttributeNode },
		{ "getAttributeNodeNS", PH7_MOD_PUBLIC, "?string $namespace, string $localName",
		  "?Dom\\Attr", vm_builtin_DOMElement_getAttributeNodeNS },
		{ "setAttributeNode", PH7_MOD_PUBLIC, "Dom\\Attr $attr", "?Dom\\Attr",
		  vm_builtin_DOMElement_setAttributeNode },
		{ "setAttributeNodeNS", PH7_MOD_PUBLIC, "Dom\\Attr $attr", "?Dom\\Attr",
		  vm_builtin_DOMElement_setAttributeNodeNS },
		{ "removeAttributeNode", PH7_MOD_PUBLIC, "Dom\\Attr $attr", "Dom\\Attr",
		  vm_builtin_DOMElement_removeAttributeNode },
		/* The two live lookups, which the 2004 element has had all along: the
		 * body already picks the collection class off the document's family, so
		 * the same C answers a DOMNodeList there and a `Dom\HTMLCollection`
		 * here. What the row states is the TYPE -- php's namespaced tree is
		 * fully typed where the 2004 one is tentative, so no `@`. */
		{ "getElementsByTagName", PH7_MOD_PUBLIC, "string $qualifiedName",
		  "Dom\\HTMLCollection", vm_builtin_Dom_getElementsByTagName },
		{ "getElementsByTagNameNS", PH7_MOD_PUBLIC,
		  "?string $namespace, string $localName", "Dom\\HTMLCollection",
		  vm_builtin_Dom_getElementsByTagNameNS },
		{ "getElementsByClassName", PH7_MOD_PUBLIC, "string $classNames",
		  "Dom\\HTMLCollection", vm_builtin_Dom_getElementsByClassName },
		/* The two adjacent-insertion doors, declared HERE -- between the live
		 * lookups and the three id-attribute setters -- where the 2004 element
		 * declares its pair LAST, after the whole mixin block. What the
		 * namespaced tree changes is the position argument: `$where` is the
		 * enum rather than a word, so a misspelling is a TypeError at the call
		 * instead of the door's Syntax refusal, and the four positions are the
		 * only ones nameable. The third one, `insertAdjacentHTML`, is beside
		 * them under its own body: it PARSES a chunk where these two adopt a
		 * node the caller already owns, which is why its refusals are not
		 * theirs. */
		{ "insertAdjacentElement", PH7_MOD_PUBLIC,
		  "Dom\\AdjacentPosition $where, Dom\\Element $element", "?Dom\\Element",
		  vm_builtin_Dom_Element_insertAdjacentElement },
		{ "insertAdjacentText", PH7_MOD_PUBLIC,
		  "Dom\\AdjacentPosition $where, string $data", "void",
		  vm_builtin_Dom_Element_insertAdjacentText },
		{ "insertAdjacentHTML", PH7_MOD_PUBLIC,
		  "Dom\\AdjacentPosition $where, string $string", "void",
		  vm_builtin_Dom_Element_insertAdjacentHTML },
		{ "setIdAttribute",   PH7_MOD_PUBLIC, "string $qualifiedName, bool $isId", "void",
		  vm_builtin_DOMElement_setIdAttribute },
		{ "setIdAttributeNS", PH7_MOD_PUBLIC,
		  "?string $namespace, string $qualifiedName, bool $isId", "void",
		  vm_builtin_DOMElement_setIdAttributeNS },
		{ "setIdAttributeNode", PH7_MOD_PUBLIC, "Dom\\Attr $attr, bool $isId", "void",
		  vm_builtin_DOMElement_setIdAttributeNode },
		DOM_MCHILD_METHODS,
		DOM_MPARENT_METHODS,
		DOM_MSELECT_METHODS,
		/* `closest` and `matches` are the ELEMENT's alone -- neither document
		 * nor fragment declares them, because both ask a question about the
		 * context node itself and only an element is one. */
		{ "closest",          PH7_MOD_PUBLIC, "string $selectors", "?Dom\\Element",
		  vm_builtin_Dom_closest },
		{ "matches",          PH7_MOD_PUBLIC, "string $selectors", "bool",
		  vm_builtin_Dom_matches },
		/* php declares these three LAST on this class, behind both mixins --
		 * positions the sorted sweeps could not have told us. */
		{ "getInScopeNamespaces", PH7_MOD_PUBLIC, "", "array",
		  vm_builtin_Dom_getInScopeNamespaces },
		{ "getDescendantNamespaces", PH7_MOD_PUBLIC, "", "array",
		  vm_builtin_Dom_getDescendantNamespaces },
		{ "rename", PH7_MOD_PUBLIC, "?string $namespaceURI, string $qualifiedName", "void",
		  vm_builtin_Dom_rename }
	};
	static const PH7_NativeMethodDef aMDocTypeMethod[] = {
		DOM_MCHILD_METHODS
	};
	/* php declares appendXml FIRST on this class, ahead of the ParentNode
	 * mixin it inherits through the interface. */
	static const PH7_NativeMethodDef aMFragMethod[] = {
		{ "appendXml", PH7_MOD_PUBLIC, "string $data", "bool",
		  vm_builtin_Dom_DocumentFragment_appendXml },
		DOM_MPARENT_METHODS,
		DOM_MSELECT_METHODS
	};
	/* On the ABSTRACT document, not on its two final subclasses: php declares
	 * them once and both documents inherit the one declaration.
	 *
	 * The factory, in php's own declaration order, is the 2004 bodies under the
	 * new API's signatures -- the node a factory builds is wrapped by family
	 * already (DomWrapClassName reads the document's own flag), so
	 * `$doc->createElement('x')` answers a `Dom\Element` here and a DOMElement
	 * there without the bodies knowing. What the signatures change is real:
	 * `createElement` has no `$value` second parameter at all, so the entity
	 * parse the 2004 one carries is unreachable from this tree, and
	 * `createProcessingInstruction`'s `$data` is REQUIRED, which is what makes
	 * the empty-versus-absent distinction observable on every call.
	 * `createAttributeNS` is the one that is NOT a shared body: php's
	 * namespaced one is a different factory rather than a retyped one, and the
	 * one function carries both under DomThisModern. */
	static const PH7_NativeMethodDef aMDocMethod[] = {
		/* php declares the two lookups BEFORE the factory on this tree, where
		 * the 2004 document declares them after it. */
		{ "getElementsByTagName", PH7_MOD_PUBLIC, "string $qualifiedName",
		  "Dom\\HTMLCollection", vm_builtin_Dom_getElementsByTagName },
		{ "getElementsByTagNameNS", PH7_MOD_PUBLIC,
		  "?string $namespace, string $localName", "Dom\\HTMLCollection",
		  vm_builtin_Dom_getElementsByTagNameNS },
		{ "getElementsByClassName", PH7_MOD_PUBLIC, "string $classNames",
		  "Dom\\HTMLCollection", vm_builtin_Dom_getElementsByClassName },
		{ "createElement",        PH7_MOD_PUBLIC, "string $localName", "Dom\\Element",
		  vm_builtin_DOMDocument_createElement },
		{ "createElementNS",      PH7_MOD_PUBLIC,
		  "?string $namespace, string $qualifiedName", "Dom\\Element",
		  vm_builtin_DOMDocument_createElementNS },
		{ "createDocumentFragment", PH7_MOD_PUBLIC, "", "Dom\\DocumentFragment",
		  vm_builtin_DOMDocument_createFragment },
		{ "createTextNode",       PH7_MOD_PUBLIC, "string $data", "Dom\\Text",
		  vm_builtin_DOMDocument_createTextNode },
		{ "createCDATASection",   PH7_MOD_PUBLIC, "string $data", "Dom\\CDATASection",
		  vm_builtin_DOMDocument_createCDATASection },
		{ "createComment",        PH7_MOD_PUBLIC, "string $data", "Dom\\Comment",
		  vm_builtin_DOMDocument_createComment },
		{ "createProcessingInstruction", PH7_MOD_PUBLIC, "string $target, string $data",
		  "Dom\\ProcessingInstruction", vm_builtin_DOMDocument_createPI },
		/* php's stub declares the imported node NULLABLE and its body then
		 * refuses a null, so the marker stands the engine's screen aside and the
		 * body raises that TypeError itself. */
		{ "importNode",           PH7_MOD_PUBLIC, "~?Dom\\Node $node, bool $deep = false",
		  "Dom\\Node", vm_builtin_Dom_importNode },
		{ "adoptNode",            PH7_MOD_PUBLIC, "Dom\\Node $node", "Dom\\Node",
		  vm_builtin_Dom_adoptNode },
		{ "createAttribute",      PH7_MOD_PUBLIC, "string $localName", "Dom\\Attr",
		  vm_builtin_DOMDocument_createAttribute },
		{ "createAttributeNS",    PH7_MOD_PUBLIC,
		  "?string $namespace, string $qualifiedName", "Dom\\Attr",
		  vm_builtin_DOMDocument_createAttributeNS },
		{ "getElementById",       PH7_MOD_PUBLIC, "string $elementId", "?Dom\\Element",
		  vm_builtin_DOMDocument_getElementById },
		/* php declares the wrap table's door BETWEEN the lookup above and the
		 * schema four below, and answers every one of its refusals under this
		 * abstract class's name rather than the final document's. */
		{ "registerNodeClass",    PH7_MOD_PUBLIC,
		  "string $baseClass, ?string $extendedClass", "void",
		  vm_builtin_DomDocument_registerNodeClass },
		/* The schema four, declared HERE and not on either final document: the
		 * name they answer under is this abstract class's. php states the option
		 * word on the schema pair alone, exactly as it does on the 2004 tree. */
		{ "schemaValidate",       PH7_MOD_PUBLIC, "string $filename, int $flags = 0", "bool",
		  vm_builtin_DomDocument_schemaValidate },
		{ "schemaValidateSource", PH7_MOD_PUBLIC, "string $source, int $flags = 0", "bool",
		  vm_builtin_DomDocument_schemaValidateSource },
		{ "relaxNgValidate",      PH7_MOD_PUBLIC, "string $filename", "bool",
		  vm_builtin_DomDocument_relaxNgValidate },
		{ "relaxNgValidateSource", PH7_MOD_PUBLIC, "string $source", "bool",
		  vm_builtin_DomDocument_relaxNgValidateSource },
		DOM_MPARENT_METHODS,
		/* php declares this one AFTER the parent-node trio, which is the only
		 * place in either tree where a factory follows an inherited interface's
		 * methods -- the crossing was added later than the rest. */
		{ "importLegacyNode",     PH7_MOD_PUBLIC, "DOMNode $node, bool $deep = false",
		  "Dom\\Node", vm_builtin_Dom_importLegacyNode },
		DOM_MSELECT_METHODS
	};
	/* php's return here is `Dom\Text` and not `Dom\Text|false`, which is what
	 * makes the past-end offset an Index Size Error rather than a false. A
	 * `Dom\CDATASection` splits into a `Dom\Text` exactly as the 2004 pair do. */
	static const PH7_NativeMethodDef aMTextMethod[] = {
		{ "splitText", PH7_MOD_PUBLIC, "int $offset", "Dom\\Text",
		  vm_builtin_DOMText_splitText },
	};
	static const PH7_NativePropDef aMCharProp[] = {
		DOM_MCHILD_VPROPS,
		DOM_VPROP("data","string"),
		DOM_VPROP("length","int")
	};
	/* php's namespaced attribute declares exactly two, in this order. `isId` is
	 * the 2004 body unchanged -- the ID flag is libxml's and the tree asking
	 * makes no difference to it. */
	static const PH7_NativeMethodDef aMAttrMethod[] = {
		{ "isId",   PH7_MOD_PUBLIC, "", "bool", vm_builtin_DOMAttr_isId },
		{ "rename", PH7_MOD_PUBLIC, "?string $namespaceURI, string $qualifiedName", "void",
		  vm_builtin_Dom_rename }
	};
	static const PH7_NativePropDef aMAttrProp[] = {
		DOM_VPROP("namespaceURI","?string"),
		DOM_VPROP("prefix","?string"),
		DOM_VPROP("localName","string"),
		DOM_VPROP("name","string"),
		DOM_VPROP("value","string"),
		DOM_VPROP("ownerElement","?Dom\\Element"),
		DOM_VPROP("specified","bool")
	};
	static const PH7_NativePropDef aMElemProp[] = {
		DOM_VPROP("namespaceURI","?string"),
		DOM_VPROP("prefix","?string"),
		DOM_VPROP("localName","string"),
		DOM_VPROP("tagName","string"),
		DOM_MPARENT_VPROPS,
		DOM_MCHILD_VPROPS,
		DOM_VPROP("id","string"),
		DOM_VPROP("className","string"),
		DOM_LPROP("classList","Dom\\TokenList"),
		DOM_VPROP("attributes","Dom\\NamedNodeMap"),
		DOM_VPROP("innerHTML","string"),
		DOM_VPROP("outerHTML","string"),
		DOM_VPROP("substitutedNodeValue","string"),
		/* The parked token list's ADDRESS, borrowed; see DomTokListOf. Hidden,
		 * so it is on no dump, no cast, no walk and no Reflection listing. */
		{ DOM_TLIST, PH7_MOD_PUBLIC|PH7_MOD_HIDDEN,
		  { 0, 0, PH7_NATIVE_VAL_INT, 0, 0, 0.0 }, 0 }
	};
	/* php's list declares the two virtual names and holds nothing else; the
	 * element it is OF is this engine's own slot, and a reference. */
	static const PH7_NativePropDef aTokProp[] = {
		DOM_VPROP("length","int"),
		DOM_VPROP("value","string"),
		{ DNL_OWNER, PH7_MOD_PUBLIC|PH7_MOD_HIDDEN,
		  { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 }
	};
	/* php's declaration order, and its own types. The constructor is PRIVATE
	 * and does nothing: `new Dom\TokenList()` is the engine's own
	 * `Call to private ...::__construct()` Error, which is not a body's
	 * refusal and needs none. */
	static const PH7_NativeMethodDef aTokMethod[] = {
		{ "__construct", PH7_MOD_PRIVATE, "", "", 0 },
		{ "item",        PH7_MOD_PUBLIC, "int $index", "?string",
		  vm_builtin_DomTokenList_item },
		{ "contains",    PH7_MOD_PUBLIC, "string $token", "bool",
		  vm_builtin_DomTokenList_contains },
		{ "add",         PH7_MOD_PUBLIC, "string ...$tokens", "void",
		  vm_builtin_DomTokenList_add },
		{ "remove",      PH7_MOD_PUBLIC, "string ...$tokens", "void",
		  vm_builtin_DomTokenList_remove },
		{ "toggle",      PH7_MOD_PUBLIC, "string $token, ?bool $force = null", "bool",
		  vm_builtin_DomTokenList_toggle },
		{ "replace",     PH7_MOD_PUBLIC, "string $token, string $newToken", "bool",
		  vm_builtin_DomTokenList_replace },
		{ "supports",    PH7_MOD_PUBLIC, "string $token", "bool",
		  vm_builtin_DomTokenList_supports },
		{ "count",       PH7_MOD_PUBLIC, "", "int", vm_builtin_DomTokenList_count },
		{ "getIterator", PH7_MOD_PUBLIC, "", "Iterator", vm_builtin_Dom_getIterator },
	};
	static const PH7_NativePropDef aMTextProp[] = { DOM_VPROP("wholeText","string") };
	static const PH7_NativePropDef aMPiProp[] = { DOM_VPROP("target","string") };
	static const PH7_NativePropDef aMFragProp[] = { DOM_MPARENT_VPROPS };
	static const PH7_NativePropDef aMDocTypeProp[] = {
		DOM_VPROP("name","string"),
		DOM_VPROP("entities","Dom\\DtdNamedNodeMap"),
		DOM_VPROP("notations","Dom\\DtdNamedNodeMap"),
		DOM_VPROP("publicId","string"),
		DOM_VPROP("systemId","string"),
		DOM_VPROP("internalSubset","?string")
	};
	/* Three where DOMEntity states six: the new class drops the pair libxml
	 * cannot answer for an entity and the XML-declaration echo beside them. */
	static const PH7_NativePropDef aMEntityProp[] = {
		DOM_VPROP("publicId","?string"),
		DOM_VPROP("systemId","?string"),
		DOM_VPROP("notationName","?string")
	};
	static const PH7_NativePropDef aMNotationProp[] = {
		DOM_VPROP("publicId","string"),
		DOM_VPROP("systemId","string")
	};
	/* The abstract document. Its flag word is DOMDocument's -- the parse
	 * directives are still directives here, and DOM_F_MODERN rides in it. */
	/* php 8.4's factory class. TWO doors, not the 2004 three: `hasFeature()` is
	 * gone, and every argument that defaulted there is required here. */
	/* php's namespace RECORD, which only the two element walks mint: a readonly
	 * final class whose constructor is private, so `new Dom\\NamespaceInfo` is
	 * the same refusal every node class states and a write to any field is
	 * "Cannot modify readonly property". Unlike `BcMath\\Number`'s, these three
	 * are real slots and not virtual -- php's Reflection prints no `virtual` on
	 * them, and the C walk fills them in at `new`. */
	static const PH7_NativeMethodDef aMNsInfoMethod[] = {
		{ "__construct", PH7_MOD_PRIVATE, "", "", vm_builtin_DomNode_construct },
	};
	static const PH7_NativePropDef aMNsInfoProp[] = {
		/* No default on any of the three -- php's stub states none, and a stated
		 * `= NULL` is a default Reflection PRINTS. The walk fills all three at
		 * `new`, writing a real null where there is nothing to say. */
		{ "prefix", PH7_MOD_PUBLIC|PH7_MOD_PROT_SET|PH7_MOD_READONLY,
		  { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "?string" },
		{ "namespaceURI", PH7_MOD_PUBLIC|PH7_MOD_PROT_SET|PH7_MOD_READONLY,
		  { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "?string" },
		{ "element", PH7_MOD_PUBLIC|PH7_MOD_PROT_SET|PH7_MOD_READONLY,
		  { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "Dom\\Element" },
	};
	static const PH7_NativeMethodDef aMImplMethod[] = {
		{ "createDocumentType", PH7_MOD_PUBLIC,
		  "string $qualifiedName, string $publicId, string $systemId",
		  "Dom\\DocumentType", vm_builtin_Dom_Implementation_createDocumentType },
		{ "createDocument", PH7_MOD_PUBLIC,
		  "?string $namespace, string $qualifiedName, "
		  "?Dom\\DocumentType $doctype = null", "Dom\\XMLDocument",
		  vm_builtin_Dom_Implementation_createDocument },
		/* php's HTML5 producer, an instance method like the two above it --
		 * `Dom\\Implementation::createHTMLDocument('x')` called statically is the
		 * engine's own "cannot be called statically" Error, not ours. */
		{ "createHTMLDocument", PH7_MOD_PUBLIC, "?string $title = null",
		  "Dom\\HTMLDocument", vm_builtin_Dom_Implementation_createHTMLDocument },
	};
	static const PH7_NativePropDef aMDocProp[] = {
		DOM_MPARENT_VPROPS,
		DOM_LPROP("implementation","Dom\\Implementation"),
		DOM_VPROP("URL","string"),
		DOM_VPROP("documentURI","string"),
		DOM_VPROP("characterSet","string"),
		DOM_VPROP("charset","string"),
		DOM_VPROP("inputEncoding","string"),
		DOM_VPROP("doctype","?Dom\\DocumentType"),
		DOM_VPROP("documentElement","?Dom\\Element"),
		DOM_VPROP("body","?Dom\\HTMLElement"),
		DOM_VPROP("head","?Dom\\HTMLElement"),
		DOM_VPROP("title","string"),
		{ DOM_DFLAGS, PH7_MOD_PUBLIC|PH7_MOD_HIDDEN,
		  { 0, 0, PH7_NATIVE_VAL_INT, DOM_F_DEFAULT, 0, 0.0 }, 0 },
		{ DOM_NODES,  PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
		{ DOM_NCLS,   PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
		{ DOM_IMPL,   PH7_MOD_PUBLIC|PH7_MOD_HIDDEN, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
	};
	static const PH7_NativePropDef aMXmlDocProp[] = {
		DOM_VPROP("xmlEncoding","string"),
		DOM_VPROP("xmlStandalone","bool"),
		DOM_VPROP("xmlVersion","string"),
		DOM_VPROP("formatOutput","bool")
	};
	/* The HTML document's own doors. php declares the two XML writers on each
	 * final document rather than on the abstract one, so they are named here
	 * too -- and `createEmpty` takes only an ENCODING, where the XML document's
	 * takes a version before it. */
	static const PH7_NativeMethodDef aMHtmlDocMethod[] = {
		{ "createEmpty", PH7_MOD_PUBLIC|PH7_MOD_STATIC, "string $encoding = 'UTF-8'",
		  "Dom\\HTMLDocument", vm_builtin_DomHTMLDocument_createEmpty },
		{ "createFromFile", PH7_MOD_PUBLIC|PH7_MOD_STATIC,
		  "string $path, int $options = 0, ?string $overrideEncoding = null",
		  "Dom\\HTMLDocument", vm_builtin_DomHTMLDocument_createFromFile },
		{ "createFromString", PH7_MOD_PUBLIC|PH7_MOD_STATIC,
		  "string $source, int $options = 0, ?string $overrideEncoding = null",
		  "Dom\\HTMLDocument", vm_builtin_DomHTMLDocument_createFromString },
		{ "saveXml", PH7_MOD_PUBLIC, "?Dom\\Node $node = null, int $options = 0",
		  "string|false", vm_builtin_DomHTMLDocument_saveXml },
		{ "saveXmlFile", PH7_MOD_PUBLIC, "string $filename, int $options = 0",
		  "int|false", vm_builtin_DomHTMLDocument_saveXmlFile },
		{ "saveHtml", PH7_MOD_PUBLIC, "?Dom\\Node $node = null", "string",
		  vm_builtin_DomHTMLDocument_saveHtml },
		{ "saveHtmlFile", PH7_MOD_PUBLIC, "string $filename", "int|false",
		  vm_builtin_DomHTMLDocument_saveHtmlFile },
	};
	/* The three static producers, which are the whole door into the tree. */
	static const PH7_NativeMethodDef aMXmlDocMethod[] = {
		{ "createEmpty", PH7_MOD_PUBLIC|PH7_MOD_STATIC,
		  "string $version = '1.0', string $encoding = 'UTF-8'", "Dom\\XMLDocument",
		  vm_builtin_DomXMLDocument_createEmpty },
		{ "createFromFile", PH7_MOD_PUBLIC|PH7_MOD_STATIC,
		  "string $path, int $options = 0, ?string $overrideEncoding = null",
		  "Dom\\XMLDocument", vm_builtin_DomXMLDocument_createFromFile },
		{ "createFromString", PH7_MOD_PUBLIC|PH7_MOD_STATIC,
		  "string $source, int $options = 0, ?string $overrideEncoding = null",
		  "Dom\\XMLDocument", vm_builtin_DomXMLDocument_createFromString },
		/* The entity reference is the XML document's alone -- php declares it
		 * here and not on the abstract document above, because an HTML document
		 * has no entity declarations to refer to. */
		{ "createEntityReference", PH7_MOD_PUBLIC, "string $name", "Dom\\EntityReference",
		  vm_builtin_DOMDocument_createEntityRef },
		/* The DTD pass and the XInclude pass, both the XML document's alone --
		 * an HTML document has neither a DTD to be valid against nor an
		 * `xi:include` grammar. php's XInclude count is a plain `int` here where
		 * the 2004 one is `int|false`. */
		{ "validate",  PH7_MOD_PUBLIC, "", "bool", vm_builtin_DomXMLDocument_validate },
		{ "xinclude",  PH7_MOD_PUBLIC, "int $options = 0", "int",
		  vm_builtin_DomXMLDocument_xinclude },
		/* The writers. php declares them on each final document rather than on
		 * the abstract one above, so the name they answer under is the final
		 * class's -- and the HTML document states two more beside these. */
		{ "saveXml", PH7_MOD_PUBLIC, "?Dom\\Node $node = null, int $options = 0",
		  "string|false", vm_builtin_DomXMLDocument_saveXml },
		{ "saveXmlFile", PH7_MOD_PUBLIC, "string $filename, int $options = 0",
		  "int|false", vm_builtin_DomXMLDocument_saveXmlFile },
	};
	/* php registers `Dom\\DOMException` as a second key over `DOMException`
	 * IMMEDIATELY after the class itself, and its listing is registration order
	 * -- so the alias has to go in between, and the table is split here to leave
	 * it room. Everything above it is the four interfaces (invisible to
	 * `get_declared_classes()`, and every implementor is below) plus the one
	 * class the alias names. */
	static const PH7_NativeClassSpec aHeadSpec[] = {
		{ "DOMParentNode", 0, 0, PH7_CLASS_INTERFACE,
		  aParentNodeIf, SX_ARRAYSIZE(aParentNodeIf), 0, 0, 0, 0, 0, 0, 0 },
		{ "Dom\\ParentNode", 0, 0, PH7_CLASS_INTERFACE,
		  aDomParentNodeIf, SX_ARRAYSIZE(aDomParentNodeIf), 0, 0, 0, 0, 0, 0, 0 },
		{ "DOMChildNode", 0, 0, PH7_CLASS_INTERFACE,
		  aChildNodeIf, SX_ARRAYSIZE(aChildNodeIf), 0, 0, 0, 0, 0, 0, 0 },
		/* php 8.4's namespaced API. Its two interfaces carry no property. */
		{ "Dom\\ChildNode", 0, 0, PH7_CLASS_INTERFACE,
		  aDomChildNodeIf, SX_ARRAYSIZE(aDomChildNodeIf), 0, 0, 0, 0, 0, 0, 0 },
		{ "DOMException", "Exception", 0, PH7_CLASS_FINAL, 0, 0, 0, 0,
		  aExcProp, SX_ARRAYSIZE(aExcProp), 0, 0, 0 },
	};
	static const PH7_NativeClassSpec aSpec[] = {
		{ "DOMImplementation", 0, 0, 0,
		  aImplMethod, SX_ARRAYSIZE(aImplMethod), 0, 0, 0, 0, 0, 0, 0 },
		{ "Dom\\Implementation", 0, 0, PH7_CLASS_NOCLONE,
		  aMImplMethod, SX_ARRAYSIZE(aMImplMethod), 0, 0, 0, 0, 0, 0, 0 },
		{ "DOMNode", 0, 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  aNodeMethod, SX_ARRAYSIZE(aNodeMethod), aNodeConst, SX_ARRAYSIZE(aNodeConst),
		  aNodeProp, SX_ARRAYSIZE(aNodeProp), 0, 0, DomPresent },
		/* The namespaced NODE tree. php's shapes, which are not the 2004 ones:
		 * the PI is a CharacterData, the fragment is a ParentNode and not a
		 * ChildNode, `Dom\Document` is ABSTRACT with two final documents under
		 * it, and no row here has a DOM* class anywhere in its chain. */
		{ "Dom\\Node", 0, 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  aMNodeMethod, SX_ARRAYSIZE(aMNodeMethod), aNodeConst, SX_ARRAYSIZE(aNodeConst),
		  aMNodeProp, SX_ARRAYSIZE(aMNodeProp), 0, 0, DomPresent },
		/* php's own: a class of its OWN, with no parent at all -- a namespace
		 * declaration is not a DOMNode there, and `$ns instanceof DOMNode` is
		 * false. Its refusal to serialize is the same soft kind the node
		 * classes carry. */
		{ "DOMNameSpaceNode", 0, 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  aNsNodeMethod, SX_ARRAYSIZE(aNsNodeMethod), 0, 0,
		  aNsNodeProp, SX_ARRAYSIZE(aNsNodeProp), 0, 0, DomPresent },
		{ "Dom\\NamespaceInfo", 0, 0, PH7_CLASS_FINAL|PH7_CLASS_READONLY,
		  aMNsInfoMethod, SX_ARRAYSIZE(aMNsInfoMethod), 0, 0,
		  aMNsInfoProp, SX_ARRAYSIZE(aMNsInfoProp), 0, 0, 0 },
		{ "DOMDocumentFragment", "DOMNode", "DOMParentNode", PH7_CLASS_NOSERIALIZE_SUBOK,
		  aFragMethod, SX_ARRAYSIZE(aFragMethod), 0, 0, aFragProp, SX_ARRAYSIZE(aFragProp),
		  0, 0, DomPresent },
		{ "Dom\\DocumentFragment", "Dom\\Node", "Dom\\ParentNode",
		  PH7_CLASS_NOSERIALIZE_SUBOK,
		  aMFragMethod, SX_ARRAYSIZE(aMFragMethod), 0, 0,
		  aMFragProp, SX_ARRAYSIZE(aMFragProp), 0, 0, DomPresent },
		{ "Dom\\Document", "Dom\\Node", "Dom\\ParentNode",
		  PH7_CLASS_ABSTRACT|PH7_CLASS_NOSERIALIZE_SUBOK,
		  aMDocMethod, SX_ARRAYSIZE(aMDocMethod), 0, 0,
		  aMDocProp, SX_ARRAYSIZE(aMDocProp), DomDocRelease, 0, DomPresent },
		{ "DOMDocument", "DOMNode", "DOMParentNode", PH7_CLASS_NOSERIALIZE_SUBOK,
		  aDocMethod, SX_ARRAYSIZE(aDocMethod), 0, 0, aDocProp, SX_ARRAYSIZE(aDocProp),
		  DomDocRelease, 0, DomPresent },
		{ "Dom\\HTMLDocument", "Dom\\Document", "Dom\\ParentNode",
		  PH7_CLASS_FINAL|PH7_CLASS_NOSERIALIZE_SUBOK,
		  aMHtmlDocMethod, SX_ARRAYSIZE(aMHtmlDocMethod), 0, 0, 0, 0,
		  DomDocRelease, 0, DomPresent },
		{ "Dom\\XMLDocument", "Dom\\Document", "Dom\\ParentNode",
		  PH7_CLASS_FINAL|PH7_CLASS_NOSERIALIZE_SUBOK,
		  aMXmlDocMethod, SX_ARRAYSIZE(aMXmlDocMethod), 0, 0,
		  aMXmlDocProp, SX_ARRAYSIZE(aMXmlDocProp), DomDocRelease, 0, DomPresent },
		/* php's own two: IteratorAggregate (NOT Iterator -- the chunk had the
		 * list carry its own cursor) and Countable. */
		{ "DOMNodeList", 0, "IteratorAggregate,Countable", PH7_CLASS_NOCLONE,
		  aListMethod, SX_ARRAYSIZE(aListMethod), 0, 0, aListProp, SX_ARRAYSIZE(aListProp),
		  0, &sDomListIterVtab, DomPresent },
		/* And its three siblings. Each is php's own class, unrelated to the
		 * 2004 one it shadows -- `Dom\NodeList` is not a DOMNodeList and the two
		 * trees never meet -- but the live view underneath is the same, so all
		 * four wear DOMNodeList's slot layout and its iterator. php serializes a
		 * bare one (`O:12:"Dom\NodeList":0:{}`) and refuses to clone it, which is
		 * NOCLONE alone. */
		{ "Dom\\NodeList", 0, "IteratorAggregate,Countable", PH7_CLASS_NOCLONE,
		  aDomNodeListMethod, SX_ARRAYSIZE(aDomNodeListMethod), 0, 0,
		  aListProp, SX_ARRAYSIZE(aListProp), 0, &sDomListIterVtab, DomPresent },
		{ "DOMNamedNodeMap", 0, "IteratorAggregate,Countable", PH7_CLASS_NOCLONE,
		  aMapMethod, SX_ARRAYSIZE(aMapMethod), 0, 0, aListProp, SX_ARRAYSIZE(aListProp),
		  0, &sDomMapIterVtab, DomPresent },
		{ "Dom\\NamedNodeMap", 0, "IteratorAggregate,Countable", PH7_CLASS_NOCLONE,
		  aDomMapMethod, SX_ARRAYSIZE(aDomMapMethod), 0, 0,
		  aListProp, SX_ARRAYSIZE(aListProp), 0, &sDomMapIterVtab, DomPresent },
		{ "Dom\\DtdNamedNodeMap", 0, "IteratorAggregate,Countable", PH7_CLASS_NOCLONE,
		  aDomDtdMapMethod, SX_ARRAYSIZE(aDomDtdMapMethod), 0, 0,
		  aListProp, SX_ARRAYSIZE(aListProp), 0, &sDomMapIterVtab, DomPresent },
		{ "Dom\\HTMLCollection", 0, "IteratorAggregate,Countable", PH7_CLASS_NOCLONE,
		  aDomCollMethod, SX_ARRAYSIZE(aDomCollMethod), 0, 0,
		  aListProp, SX_ARRAYSIZE(aListProp), DomCollRelease, &sDomListIterVtab,
		  DomPresent },
		{ "DOMCharacterData", "DOMNode", "DOMChildNode", PH7_CLASS_NOSERIALIZE_SUBOK,
		  aCharMethod, SX_ARRAYSIZE(aCharMethod), 0, 0, aCharProp, SX_ARRAYSIZE(aCharProp),
		  0, 0, DomPresent },
		{ "Dom\\CharacterData", "Dom\\Node", "Dom\\ChildNode", PH7_CLASS_NOSERIALIZE_SUBOK,
		  aMCharMethod, SX_ARRAYSIZE(aMCharMethod), 0, 0,
		  aMCharProp, SX_ARRAYSIZE(aMCharProp), 0, 0, DomPresent },
		{ "DOMAttr", "DOMNode", 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  aAttrMethod, SX_ARRAYSIZE(aAttrMethod), 0, 0, aAttrProp, SX_ARRAYSIZE(aAttrProp),
		  0, 0, DomPresent },
		{ "Dom\\Attr", "Dom\\Node", 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  aMAttrMethod, SX_ARRAYSIZE(aMAttrMethod), 0, 0,
		  aMAttrProp, SX_ARRAYSIZE(aMAttrProp), 0, 0, DomPresent },
		{ "DOMElement", "DOMNode", "DOMParentNode,DOMChildNode", PH7_CLASS_NOSERIALIZE_SUBOK,
		  aElemMethod, SX_ARRAYSIZE(aElemMethod), 0, 0, aElemProp, SX_ARRAYSIZE(aElemProp),
		  0, 0, DomPresent },
		{ "Dom\\Element", "Dom\\Node", "Dom\\ParentNode,Dom\\ChildNode",
		  PH7_CLASS_NOSERIALIZE_SUBOK,
		  aMElemMethod, SX_ARRAYSIZE(aMElemMethod), 0, 0,
		  aMElemProp, SX_ARRAYSIZE(aMElemProp), 0, 0, DomPresent },
		/* php's HTML element states nothing of its own; it is the class an HTML
		 * document's elements wear, and the difference is the family. */
		{ "Dom\\HTMLElement", "Dom\\Element", "Dom\\ChildNode,Dom\\ParentNode",
		  PH7_CLASS_NOSERIALIZE_SUBOK, 0, 0, 0, 0, 0, 0, 0, 0, DomPresent },
		{ "DOMText", "DOMCharacterData", 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  aTextMethod, SX_ARRAYSIZE(aTextMethod), 0, 0, aTextProp, SX_ARRAYSIZE(aTextProp),
		  0, 0, DomPresent },
		{ "Dom\\Text", "Dom\\CharacterData", 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  aMTextMethod, SX_ARRAYSIZE(aMTextMethod), 0, 0,
		  aMTextProp, SX_ARRAYSIZE(aMTextProp), 0, 0, DomPresent },
		{ "DOMComment", "DOMCharacterData", 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  aCommentMethod, SX_ARRAYSIZE(aCommentMethod), 0, 0, 0, 0, 0, 0, DomPresent },
		{ "Dom\\Comment", "Dom\\CharacterData", 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  0, 0, 0, 0, 0, 0, 0, 0, DomPresent },
		{ "DOMCdataSection", "DOMText", 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  aCdataMethod, SX_ARRAYSIZE(aCdataMethod), 0, 0, 0, 0, 0, 0, DomPresent },
		{ "Dom\\CDATASection", "Dom\\Text", 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  0, 0, 0, 0, 0, 0, 0, 0, DomPresent },
		/* The DTD trio state no method of their own -- every name php declares on
		 * them is a property, and the class's handler answers it. */
		{ "DOMDocumentType", "DOMNode", 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  0, 0, 0, 0, aDocTypeProp,
		  SX_ARRAYSIZE(aDocTypeProp), 0, 0, DomPresent },
		{ "Dom\\DocumentType", "Dom\\Node", "Dom\\ChildNode", PH7_CLASS_NOSERIALIZE_SUBOK,
		  aMDocTypeMethod, SX_ARRAYSIZE(aMDocTypeMethod), 0, 0,
		  aMDocTypeProp, SX_ARRAYSIZE(aMDocTypeProp), 0, 0, DomPresent },
		{ "DOMNotation", "DOMNode", 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  0, 0, 0, 0, aNotationProp,
		  SX_ARRAYSIZE(aNotationProp), 0, 0, DomPresent },
		{ "Dom\\Notation", "Dom\\Node", 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  0, 0, 0, 0, aMNotationProp, SX_ARRAYSIZE(aMNotationProp), 0, 0, DomPresent },
		{ "DOMEntity", "DOMNode", 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  0, 0, 0, 0, aEntityProp,
		  SX_ARRAYSIZE(aEntityProp), 0, 0, DomPresent },
		{ "Dom\\Entity", "Dom\\Node", 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  0, 0, 0, 0, aMEntityProp, SX_ARRAYSIZE(aMEntityProp), 0, 0, DomPresent },
		{ "DOMEntityReference", "DOMNode", 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  aEntRefMethod, SX_ARRAYSIZE(aEntRefMethod), 0, 0, 0, 0, 0, 0, DomPresent },
		{ "Dom\\EntityReference", "Dom\\Node", 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  0, 0, 0, 0, 0, 0, 0, 0, DomPresent },
		/* php declares the PI under DOMNode (its `data` is its own property, not
		 * DOMCharacterData's), the fragment and the entity reference plainly. */
		{ "DOMProcessingInstruction", "DOMNode", 0, PH7_CLASS_NOSERIALIZE_SUBOK,
		  aPiMethod, SX_ARRAYSIZE(aPiMethod), 0, 0, aPiProp, SX_ARRAYSIZE(aPiProp),
		  0, 0, DomPresent },
		{ "Dom\\ProcessingInstruction", "Dom\\CharacterData", 0,
		  PH7_CLASS_NOSERIALIZE_SUBOK,
		  0, 0, 0, 0, aMPiProp, SX_ARRAYSIZE(aMPiProp), 0, 0, DomPresent },
		{ "DOMXPath", 0, 0, PH7_CLASS_NOSERIALIZE|PH7_CLASS_NOCLONE,
		  aXPathMethod, SX_ARRAYSIZE(aXPathMethod), 0, 0, aXPathProp, SX_ARRAYSIZE(aXPathProp),
		  0, 0, DomPresent },
		/* php 8.4's evaluator over the namespaced tree. FINAL where the 2004 one
		 * may be extended, and the same two refusals: `Serialization of
		 * 'Dom\XPath' is not allowed`, and an uncloneable object. */
		{ "Dom\\XPath", 0, 0,
		  PH7_CLASS_FINAL|PH7_CLASS_NOSERIALIZE|PH7_CLASS_NOCLONE,
		  aMXPathMethod, SX_ARRAYSIZE(aMXPathMethod), 0, 0,
		  aMXPathProp, SX_ARRAYSIZE(aMXPathProp), 0, 0, DomPresent },
		/* php's list is FINAL, refuses to clone, and refuses to serialize with
		 * the HARD refusal -- `serialize()` of one is an Exception, where the
		 * node classes' is the soft deny handler a subclass can lift. It has no
		 * subclass to lift it: nothing can extend it. */
		{ "Dom\\TokenList", 0, "IteratorAggregate,Countable",
		  PH7_CLASS_FINAL|PH7_CLASS_NOCLONE|PH7_CLASS_NOSERIALIZE,
		  aTokMethod, SX_ARRAYSIZE(aTokMethod), 0, 0,
		  aTokProp, SX_ARRAYSIZE(aTokProp), DomTokRelease, &sDomTokIterVtab, DomPresent },
	};
	/*
	 * php 8.4's `Dom\AdjacentPosition` -- the four insertion points
	 * `Dom\Element::insertAdjacentElement()` and its two siblings name.
	 *
	 * It is STRING-backed, and the backing values are the HTML standard's
	 * lowercase spellings and not the case names: `from('beforebegin')` is
	 * the case and `from('BeforeBegin')` is a ValueError. A program that
	 * spells the position by hand is reading the standard, not the enum, so
	 * getting that pairing wrong would fail exactly the call the enum exists
	 * to type.
	 *
	 * It is installed FIRST because php's listing is registration order and
	 * the enum is this extension's first name in it.
	 *
	 * The case table is `static` because the installer keeps a POINTER to
	 * each backing literal for the life of the class. A stack array is safe
	 * only for a PURE enum, which carries no literal at all -- which is why
	 * the engine's other two native enums build theirs on the stack.
	 */
	static const PH7_NativeEnumCase aAdjacent[] = {
		{ "BeforeBegin", { 0, 0, PH7_NATIVE_VAL_STRING, 0, "beforebegin", 0.0 } },
		{ "AfterBegin",  { 0, 0, PH7_NATIVE_VAL_STRING, 0, "afterbegin",  0.0 } },
		{ "BeforeEnd",   { 0, 0, PH7_NATIVE_VAL_STRING, 0, "beforeend",   0.0 } },
		{ "AfterEnd",    { 0, 0, PH7_NATIVE_VAL_STRING, 0, "afterend",    0.0 } }
	};
	sxi32 rc = PH7_InstallNativeEnum(&(*pVm),"Dom\\AdjacentPosition",MEMOBJ_STRING,
		aAdjacent,SX_ARRAYSIZE(aAdjacent),0,0);
	if( rc == SXRET_OK ){
		rc = PH7_InstallNativeClasses(&(*pVm),aHeadSpec,SX_ARRAYSIZE(aHeadSpec));
	}
	/*
	 * `Dom\DOMException` is php's 2004 DOMException under a second name, not
	 * a class of its own: `get_class()` on one caught as `Dom\DOMException`
	 * answers `DOMException`, and `catch (DOMException)` catches what the
	 * namespaced surface throws. So it is an ALIAS -- a second key over the
	 * same class -- and php's own listing shows the key folded, which is the
	 * spelling entered here, immediately after its target.
	 */
	if( rc == SXRET_OK ){
		static const char zAlias[] = "dom\\domexception";
		ph7_class *pExc = PH7_VmExtractClass(&(*pVm),"DOMException",
			sizeof("DOMException")-1,FALSE,0);
		if( pExc && SyHashGet(&pVm->hClass,(const void *)zAlias,
			sizeof(zAlias)-1) == 0 ){
			SyHashInsert(&pVm->hClass,(const void *)zAlias,sizeof(zAlias)-1,pExc);
		}
	}
	if( rc == SXRET_OK ){
		rc = PH7_InstallNativeClasses(&(*pVm),aSpec,SX_ARRAYSIZE(aSpec));
	}
	if( rc == SXRET_OK ){
		/* The clone hook (ph7_class::xClone, php's clone_obj): stated on every
		 * node class -- rule 29, a hook is per-row and never inherited between
		 * native rows -- and assigned HERE because PH7_NativeClassSpec carries
		 * no field for it. The document's copies the whole document; a user
		 * subclass reaches the nearest ancestor's hook through the engine's
		 * chain walk, php's handler inheritance. */
		static const char * const azNodeClone[] = {
			"DOMNode", "DOMElement", "DOMAttr", "DOMCharacterData", "DOMText",
			"DOMComment", "DOMCdataSection", "DOMProcessingInstruction",
			"DOMDocumentFragment", "DOMEntityReference", "DOMDocumentType",
			/* And the namespaced tree's own, for the same two reasons: a hook is
			 * per-row and never inherited between native rows, and every node
			 * here holds an entry in a document's identity cache that its
			 * teardown has to take back out. */
			"Dom\\Node", "Dom\\Element", "Dom\\HTMLElement", "Dom\\Attr",
			"Dom\\CharacterData", "Dom\\Text", "Dom\\CDATASection",
			"Dom\\Comment", "Dom\\ProcessingInstruction",
			"Dom\\DocumentFragment", "Dom\\EntityReference",
			"Dom\\DocumentType", "Dom\\Entity", "Dom\\Notation"
		};
		sxu32 n;
		ph7_class *pClass;
		for( n = 0 ; n < SX_ARRAYSIZE(azNodeClone) ; ++n ){
			pClass = PH7_VmExtractClass(&(*pVm),azNodeClone[n],
				(sxu32)SyStrlen(azNodeClone[n]),FALSE,0);
			if( pClass ){
				pClass->xClone = DomInstanceClone;
			}
		}
		pClass = PH7_VmExtractClass(&(*pVm),"DOMDocument",sizeof("DOMDocument")-1,FALSE,0);
		if( pClass ){
			pClass->xClone = DomInstanceCloneDoc;
		}
		/* php's two final namespaced documents copy the whole document the same
		 * way; the abstract one between them can never be an instance. */
		pClass = PH7_VmExtractClass(&(*pVm),"Dom\\XMLDocument",
			sizeof("Dom\\XMLDocument")-1,FALSE,0);
		if( pClass ){
			pClass->xClone = DomInstanceCloneDoc;
		}
		pClass = PH7_VmExtractClass(&(*pVm),"Dom\\HTMLDocument",
			sizeof("Dom\\HTMLDocument")-1,FALSE,0);
		if( pClass ){
			pClass->xClone = DomInstanceCloneDoc;
		}
		/* And the teardown hook (ph7_class::xRelease), on the same rows for the
		 * same reason: the document's identity cache borrows its wrappers, so
		 * each node class has to take its own entry back out and free the
		 * libxml node it was the last holder of. DOMDocument keeps its own,
		 * which forgets the tree's back-pointer instead; DOMNameSpaceNode is
		 * not a node class here (it is not a DOMNode in php either) and its
		 * handle is the document's, shared. */
		for( n = 0 ; n < SX_ARRAYSIZE(azNodeClone) ; ++n ){
			pClass = PH7_VmExtractClass(&(*pVm),azNodeClone[n],
				(sxu32)SyStrlen(azNodeClone[n]),FALSE,0);
			if( pClass ){
				pClass->xRelease = DomNodeRelease;
			}
		}
		/* The dimension handlers (ph7_class::xDim, php's read_dimension /
		 * has_dimension), assigned here for the same reason the clone hook is:
		 * PH7_NativeClassSpec carries no field for them, and php's own two
		 * classes wear them without declaring ArrayAccess. */
		pClass = PH7_VmExtractClass(&(*pVm),"DOMNodeList",sizeof("DOMNodeList")-1,FALSE,0);
		if( pClass ){
			pClass->xDim = DomListDim;
		}
		pClass = PH7_VmExtractClass(&(*pVm),"DOMNamedNodeMap",sizeof("DOMNamedNodeMap")-1,FALSE,0);
		if( pClass ){
			pClass->xDim = DomMapDim;
		}
		/* php gave the namespaced four handlers of THEIR own, and the offset
		 * rules differ from the 2004 pair's in both directions -- see
		 * DomModernDim. `Dom\HTMLCollection` had none at all and answered the
		 * engine's `Cannot use object of type ... as array` to a subscript php
		 * reads. */
		{
			static const struct { const char *zName; void (*xDim)(ph7_vm *,
				ph7_class_instance *,PH7_NativeDimCtx *); } aModernDim[] = {
				{ "Dom\\NodeList",         DomModernListDim },
				{ "Dom\\HTMLCollection",   DomModernCollDim },
				{ "Dom\\NamedNodeMap",     DomModernMapDim  },
				{ "Dom\\DtdNamedNodeMap",  DomModernMapDim  }
			};
			for( n = 0 ; n < SX_ARRAYSIZE(aModernDim) ; ++n ){
				pClass = PH7_VmExtractClass(&(*pVm),aModernDim[n].zName,
					(sxu32)SyStrlen(aModernDim[n].zName),FALSE,0);
				if( pClass ){
					pClass->xDim = aModernDim[n].xDim;
				}
			}
		}
		/* The property handlers (ph7_class::xProp, php's read_property /
		 * has_property / write_property), assigned for the same reason. One per
		 * ROOT: the engine walks the base chain for the hook exactly as php's
		 * handlers are inherited, and the hook then picks the per-class table off
		 * aDomProp[] -- so a subclass of DOMElement reaches DOMElement's. */
		{
			static const char * const azPropRoot[] = {
				"DOMNode", "DOMNodeList", "DOMNamedNodeMap", "DOMNameSpaceNode", "DOMXPath",
				"Dom\\XPath", "Dom\\HTMLCollection", "Dom\\TokenList",
				"Dom\\NodeList", "Dom\\NamedNodeMap", "Dom\\DtdNamedNodeMap",
				/* The namespaced tree's root. It is a root and not a branch of
				 * DOMNode's: the two trees never meet, so the chain walk from a
				 * `Dom\\Element` reaches nothing the 2004 one installed. */
				"Dom\\Node"
			};
			for( n = 0 ; n < SX_ARRAYSIZE(azPropRoot) ; ++n ){
				PH7_NativeClassInstallPropHook(&(*pVm),azPropRoot[n],DomPropHook);
			}
		}
		/* ...and both trees' node roots check that a method has a node to work on */
		PH7_NativeClassInstallGateHook(&(*pVm),"DOMNode",DomUninitializedGate);
		PH7_NativeClassInstallGateHook(&(*pVm),"Dom\\Node",DomUninitializedGate);
	}
	return rc;
}

#else
/* Ensure non-empty translation unit when libxml is disabled (MSVC C4206) */
typedef int vm_dom_unused;
#endif /* PH7_ENABLE_LIBXML */

/**
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifdef PH7_ENABLE_LIBXML
#include "ph7int.h"
#include <libxml/tree.h>
#include <libxml/valid.h>

/* Defined beside the DOM's own namespace bookkeeping: a binding the ENGINE
 * minted to name something, which no attribute map lists. */
PH7_PRIVATE void PH7_DomNsMarkUnspelt(xmlNsPtr pNs);
PH7_PRIVATE xmlNsPtr PH7_DomNsForParsedAttr(xmlNodePtr pAttr,const char *zUri,const char *zPrefix);

/*
 * The named character references, as php's own `get_html_translation_table()`
 * spells them for the HTML 4.01 document type: 253 names, sorted so a lookup
 * is a binary search.  libxml has this table too, behind `htmlEntityLookup`,
 * but that name is deprecated in 2.13 and the /WX build refuses it -- and a
 * table that moves with the linked libxml version is the wrong thing for a
 * parser whose answers are supposed to be php's.
 */
static const struct { const char *zName; sxu32 cp; } aHtml5Ent[] = {
	{"#039",0x0027},{"AElig",0x00C6},{"Aacute",0x00C1},{"Acirc",0x00C2},
	{"Agrave",0x00C0},{"Alpha",0x0391},{"Aring",0x00C5},{"Atilde",0x00C3},
	{"Auml",0x00C4},{"Beta",0x0392},{"Ccedil",0x00C7},{"Chi",0x03A7},
	{"Dagger",0x2021},{"Delta",0x0394},{"ETH",0x00D0},{"Eacute",0x00C9},
	{"Ecirc",0x00CA},{"Egrave",0x00C8},{"Epsilon",0x0395},{"Eta",0x0397},
	{"Euml",0x00CB},{"Gamma",0x0393},{"Iacute",0x00CD},{"Icirc",0x00CE},
	{"Igrave",0x00CC},{"Iota",0x0399},{"Iuml",0x00CF},{"Kappa",0x039A},
	{"Lambda",0x039B},{"Mu",0x039C},{"Ntilde",0x00D1},{"Nu",0x039D},
	{"OElig",0x0152},{"Oacute",0x00D3},{"Ocirc",0x00D4},{"Ograve",0x00D2},
	{"Omega",0x03A9},{"Omicron",0x039F},{"Oslash",0x00D8},{"Otilde",0x00D5},
	{"Ouml",0x00D6},{"Phi",0x03A6},{"Pi",0x03A0},{"Prime",0x2033},
	{"Psi",0x03A8},{"Rho",0x03A1},{"Scaron",0x0160},{"Sigma",0x03A3},
	{"THORN",0x00DE},{"Tau",0x03A4},{"Theta",0x0398},{"Uacute",0x00DA},
	{"Ucirc",0x00DB},{"Ugrave",0x00D9},{"Upsilon",0x03A5},{"Uuml",0x00DC},
	{"Xi",0x039E},{"Yacute",0x00DD},{"Yuml",0x0178},{"Zeta",0x0396},
	{"aacute",0x00E1},{"acirc",0x00E2},{"acute",0x00B4},{"aelig",0x00E6},
	{"agrave",0x00E0},{"alefsym",0x2135},{"alpha",0x03B1},{"amp",0x0026},
	{"and",0x2227},{"ang",0x2220},{"aring",0x00E5},{"asymp",0x2248},
	{"atilde",0x00E3},{"auml",0x00E4},{"bdquo",0x201E},{"beta",0x03B2},
	{"brvbar",0x00A6},{"bull",0x2022},{"cap",0x2229},{"ccedil",0x00E7},
	{"cedil",0x00B8},{"cent",0x00A2},{"chi",0x03C7},{"circ",0x02C6},
	{"clubs",0x2663},{"cong",0x2245},{"copy",0x00A9},{"crarr",0x21B5},
	{"cup",0x222A},{"curren",0x00A4},{"dArr",0x21D3},{"dagger",0x2020},
	{"darr",0x2193},{"deg",0x00B0},{"delta",0x03B4},{"diams",0x2666},
	{"divide",0x00F7},{"eacute",0x00E9},{"ecirc",0x00EA},{"egrave",0x00E8},
	{"empty",0x2205},{"emsp",0x2003},{"ensp",0x2002},{"epsilon",0x03B5},
	{"equiv",0x2261},{"eta",0x03B7},{"eth",0x00F0},{"euml",0x00EB},
	{"euro",0x20AC},{"exist",0x2203},{"fnof",0x0192},{"forall",0x2200},
	{"frac12",0x00BD},{"frac14",0x00BC},{"frac34",0x00BE},{"frasl",0x2044},
	{"gamma",0x03B3},{"ge",0x2265},{"gt",0x003E},{"hArr",0x21D4},
	{"harr",0x2194},{"hearts",0x2665},{"hellip",0x2026},{"iacute",0x00ED},
	{"icirc",0x00EE},{"iexcl",0x00A1},{"igrave",0x00EC},{"image",0x2111},
	{"infin",0x221E},{"int",0x222B},{"iota",0x03B9},{"iquest",0x00BF},
	{"isin",0x2208},{"iuml",0x00EF},{"kappa",0x03BA},{"lArr",0x21D0},
	{"lambda",0x03BB},{"lang",0x2329},{"laquo",0x00AB},{"larr",0x2190},
	{"lceil",0x2308},{"ldquo",0x201C},{"le",0x2264},{"lfloor",0x230A},
	{"lowast",0x2217},{"loz",0x25CA},{"lrm",0x200E},{"lsaquo",0x2039},
	{"lsquo",0x2018},{"lt",0x003C},{"macr",0x00AF},{"mdash",0x2014},
	{"micro",0x00B5},{"middot",0x00B7},{"minus",0x2212},{"mu",0x03BC},
	{"nabla",0x2207},{"nbsp",0x00A0},{"ndash",0x2013},{"ne",0x2260},
	{"ni",0x220B},{"not",0x00AC},{"notin",0x2209},{"nsub",0x2284},
	{"ntilde",0x00F1},{"nu",0x03BD},{"oacute",0x00F3},{"ocirc",0x00F4},
	{"oelig",0x0153},{"ograve",0x00F2},{"oline",0x203E},{"omega",0x03C9},
	{"omicron",0x03BF},{"oplus",0x2295},{"or",0x2228},{"ordf",0x00AA},
	{"ordm",0x00BA},{"oslash",0x00F8},{"otilde",0x00F5},{"otimes",0x2297},
	{"ouml",0x00F6},{"para",0x00B6},{"part",0x2202},{"permil",0x2030},
	{"perp",0x22A5},{"phi",0x03C6},{"pi",0x03C0},{"piv",0x03D6},
	{"plusmn",0x00B1},{"pound",0x00A3},{"prime",0x2032},{"prod",0x220F},
	{"prop",0x221D},{"psi",0x03C8},{"quot",0x0022},{"rArr",0x21D2},
	{"radic",0x221A},{"rang",0x232A},{"raquo",0x00BB},{"rarr",0x2192},
	{"rceil",0x2309},{"rdquo",0x201D},{"real",0x211C},{"reg",0x00AE},
	{"rfloor",0x230B},{"rho",0x03C1},{"rlm",0x200F},{"rsaquo",0x203A},
	{"rsquo",0x2019},{"sbquo",0x201A},{"scaron",0x0161},{"sdot",0x22C5},
	{"sect",0x00A7},{"shy",0x00AD},{"sigma",0x03C3},{"sigmaf",0x03C2},
	{"sim",0x223C},{"spades",0x2660},{"sub",0x2282},{"sube",0x2286},
	{"sum",0x2211},{"sup",0x2283},{"sup1",0x00B9},{"sup2",0x00B2},
	{"sup3",0x00B3},{"supe",0x2287},{"szlig",0x00DF},{"tau",0x03C4},
	{"there4",0x2234},{"theta",0x03B8},{"thetasym",0x03D1},{"thinsp",0x2009},
	{"thorn",0x00FE},{"tilde",0x02DC},{"times",0x00D7},{"trade",0x2122},
	{"uArr",0x21D1},{"uacute",0x00FA},{"uarr",0x2191},{"ucirc",0x00FB},
	{"ugrave",0x00F9},{"uml",0x00A8},{"upsih",0x03D2},{"upsilon",0x03C5},
	{"uuml",0x00FC},{"weierp",0x2118},{"xi",0x03BE},{"yacute",0x00FD},
	{"yen",0x00A5},{"yuml",0x00FF},{"zeta",0x03B6},{"zwj",0x200D},
	{"zwnj",0x200C},
};
/* An ordering comparator over two NUL-terminated names; sx has none, and
 * SyStrncmp needs a length that would have to come from somewhere. */
static int Html5StrCmp(const char *zLeft,const char *zRight)
{
	while( *zLeft != 0 && *zLeft == *zRight ){
		zLeft++;
		zRight++;
	}
	return (int)(unsigned char)*zLeft - (int)(unsigned char)*zRight;
}
static sxu32 Html5EntLookup(const char *zName)
{
	int iLo = 0,iHi = (int)SX_ARRAYSIZE(aHtml5Ent) - 1;
	while( iLo <= iHi ){
		int iMid = (iLo + iHi) / 2;
		int iCmp = Html5StrCmp(aHtml5Ent[iMid].zName,zName);
		if( iCmp == 0 ){
			return aHtml5Ent[iMid].cp;
		}
		if( iCmp < 0 ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return 0;
}

/*
 * The HTML5 tokenizer and tree constructor behind `Dom\HTMLDocument`'s two
 * parsing producers.
 *
 * php 8.4 parses HTML for the namespaced tree through lexbor, and the shape it
 * answers is NOT libxml's `htmlReadMemory`: libxml mints no `<head>` for a
 * document that states none and no `<tbody>` around a bare `<tr>`, where the
 * HTML5 tree construction algorithm mints both.  Nothing in libxml can be asked
 * for that shape, so the algorithm is written here, over libxml's tree as the
 * output type -- the same tree every other door of this family already reads.
 *
 * What the file owes the rest of the engine is one entry point, PH7_Html5Parse:
 * source bytes in, an xmlDocPtr out, and every diagnostic handed back through a
 * callback so the two doors can name themselves in it.  It never touches a
 * ph7_context, which is what keeps the algorithm testable against the one thing
 * that decides it -- the tree a document produces.
 *
 * The tokenizer is the spec's states reachable from an HTML (never foreign)
 * insertion point: data, the tag and attribute states, comments, doctype, and
 * the two text-only variants (RCDATA for `<title>`/`<textarea>`, RAWTEXT for
 * `<style>`, `<script>` and their kin) that the tree constructor arms by name.
 * Character references resolve through the name table at the top of this file,
 * plus the numeric forms and their C1 replacement table.
 *
 * The tree constructor runs the insertion modes down to `in body` and then
 * reads the OPEN ELEMENT STACK rather than carrying separate table modes: the
 * only thing `in table` and its three children decide is which implied element
 * a `<tr>` or a `<td>` needs above it, and the stack already says.
 */

#define HTML5_NS "http://www.w3.org/1999/xhtml"
/*
 * The two namespaces a `<svg>` or a `<math>` start tag switches the tree into,
 * and the two an adjusted attribute name is moved into.  A foreign element is
 * namespaced whatever the document's options say: `HTML_NO_DEFAULT_NS` speaks
 * about the HTML declaration alone, because an SVG subtree that lost its
 * namespace would stop being SVG rather than stop being decorated.
 */
#define HTML5_SVG_NS   "http://www.w3.org/2000/svg"
#define HTML5_MATH_NS  "http://www.w3.org/1998/Math/MathML"
#define HTML5_XLINK_NS "http://www.w3.org/1999/xlink"
#define HTML5_XMLNS_NS "http://www.w3.org/2000/xmlns/"
#define HTML5_XML_NS   "http://www.w3.org/XML/1998/namespace"
/* ...as the three answers to "which rules does this element parse under". */
#define HTML5_NSK_HTML 0
#define HTML5_NSK_SVG  1
#define HTML5_NSK_MATH 2

/* Parse flags; the door maps php's option bits onto these. */
#define HTML5_NOIMPLIED    0x01   /* LIBXML_HTML_NOIMPLIED */
#define HTML5_NO_DEF_NS    0x02   /* Dom\HTML_NO_DEFAULT_NS */

/* Token kinds */
#define HTML5_TOK_EOF      0
#define HTML5_TOK_TEXT     1
#define HTML5_TOK_START    2
#define HTML5_TOK_END      3
#define HTML5_TOK_COMMENT  4
#define HTML5_TOK_DOCTYPE  5

/*
 * Insertion modes.  The table modes past IN_BODY are decided by the open
 * stack, but the three frameset ones cannot be: a frameset document has no
 * body at all, and what it accepts is a closed list rather than a question
 * about what is open.
 */
#define HTML5_M_INITIAL      0
#define HTML5_M_BEFORE_HTML  1
#define HTML5_M_BEFORE_HEAD  2
#define HTML5_M_IN_HEAD      3
#define HTML5_M_AFTER_HEAD   4
#define HTML5_M_IN_BODY      5
#define HTML5_M_AFTER_BODY   6
#define HTML5_M_IN_FRAMESET  7
#define HTML5_M_AFTER_FRAMESET 8
#define HTML5_M_AFTER_AFTER_FRAMESET 9
#define HTML5_M_AFTER_AFTER_BODY 12
#define HTML5_M_IN_TEMPLATE  10
/*
 * `in head noscript` cannot be answered from the open stack either: what it
 * accepts is a closed list, and everything else CLOSES the noscript and is
 * re-run one mode out.
 */
#define HTML5_M_IN_HEAD_NOSCRIPT 11

/* Text-only element flavours the tree constructor arms the tokenizer with. */
#define HTML5_TEXT_NONE    0
#define HTML5_TEXT_RCDATA  1
#define HTML5_TEXT_RAW     2
/*
 * `<plaintext>` has no end tag at all: the state it switches the tokenizer
 * into is never left, so every remaining byte of the document is its text.
 */
#define HTML5_TEXT_PLAIN   3

typedef struct html5_attr html5_attr;
struct html5_attr {
	sxu32 nNameOfs;  /* offset into sAttrBuf of the NUL-terminated name  */
	sxu32 nValOfs;   /* offset into sAttrBuf of the NUL-terminated value */
};

typedef struct html5_parser html5_parser;
struct html5_parser {
	const unsigned char *zIn;      /* normalized source (CRLF and CR folded) */
	sxu32 nIn;
	sxu32 iPos;
	sxu32 iLine;                   /* 1-based, of the NEXT byte */
	sxu32 iCol;                    /* 1-based, of the NEXT byte */
	SyMemBackend *pAlloc;
	xmlDocPtr pDoc;
	xmlNsPtr pNs;                  /* the XHTML declaration of the current root */
	int iFlags;
	int iMode;
	int iText;                     /* armed text flavour for the next token   */
	SySet sOpen;                   /* xmlNodePtr, the open element stack      */
	SySet sFmt;                    /* xmlNodePtr, the active formatting list;
	                                * a 0 entry is the spec's MARKER          */
	SySet sTmpl;                   /* int, the insertion mode each open
	                                * `<template>` will be handed back        */
	xmlNodePtr pHead;
	xmlNodePtr pHtml;
	/* the current token */
	int iTok;
	SyBlob sName;                  /* tag or doctype name, folded, NUL-ended  */
	SyBlob sBuf;                   /* text or comment data                    */
	SyBlob sPubId;                 /* the doctype's public identifier         */
	SyBlob sSysId;                 /* ... and its system identifier           */
	int bDocSys;                   /* was a system identifier spelled at all? */
	int bForceQuirks;              /* THIS doctype's force-quirks flag        */
	int bQuirks;                   /* the DOCUMENT is in quirks mode          */
	SyBlob sAttrBuf;
	SySet sAttr;
	int bSelfClose;
	int bTextTok;                  /* the token is an armed element's TEXT     */
	int bFoster;                   /* this token's content leaves the table    */
	int bFramesetOk;               /* may a `<frameset>` still replace the body */
	int bHtmlRules;  /* this token skips the namespace question exactly once */
	int bCloseP;     /* a `</p>` minted a `<p>`; close it once the token is done */
	sxu32 iTokLine,iTokCol,iTokCol2;  /* the NAME's span, which is what php prints */
	sxu32 iNodeLine;               /* where the current TOKEN starts: the line a
	                                * node built from it answers getLineNo() with */
	sxu32 iTxtLine,iTxtCol,iTxtCol2;  /* a data-state TEXT token's span */
	int bTxtLt;      /* ...and whether it ended at a `<` rather than the input's end */
	/* The fragment parsing algorithm's CONTEXT element (innerHTML/outerHTML):
	 * a detached stand-in pushed above the root, which every question about
	 * the current node sees -- the table, select and foreign rules read the
	 * stack here -- and no walk by NAME does, because the spec's stack holds
	 * the root alone. It is never popped; what it collects is the result. */
	xmlNodePtr pFloor;
	int iCtxText;
	/* The spec's form element pointer: the last `<form>` inserted outside a
	 * template, which a second `<form>` defers to and `</form>` closes --
	 * by identity, wherever it now sits on the stack. */
	xmlNodePtr pForm;
	/* LIBXML_HTML_NOIMPLIED, php's way: the tree is built in full and the
	 * html, head and body the SOURCE did not write are taken out afterwards
	 * (Html5NoImpliedPost). Which were written is lexbor's own record: an
	 * `<html>` met in before html, a `<head>` in before head, a `<body>` in
	 * after head. */
	int bNoImplied;
	int bExplHtml,bExplHead,bExplBody;    /* the context's tokenizer state: text to the END of input */
	void (*xErr)(void *,const char *,const char *,sxu32,sxu32,sxu32);
	void *pErrUser;
};

/*
 * The elements that never take children, so a start tag is the whole element
 * and an end tag for one is ignored.
 */
static const char * const azHtml5Void[] = {
	"area","base","basefont","bgsound","br","col","embed","frame","hr","img",
	"input","keygen","link","meta","param","source","track","wbr"
};
/* `<title>` and `<textarea>` take character references but no markup. */
static const char * const azHtml5Rcdata[] = { "textarea","title" };
/*
 * These take neither: everything to the matching end tag is one text node.
 * `<noscript>` is NOT here.  It is RAWTEXT only where the scripting flag is
 * set, and this parser -- like php's -- parses with scripting DISABLED, so a
 * `<noscript>` holds markup: in the body an ordinary element, in the head the
 * insertion mode of its own below.
 */
static const char * const azHtml5Raw[] = {
	"iframe","noembed","noframes","script","style","xmp"
};
/*
 * The head elements `in head noscript` keeps INSIDE the noscript.  It is not
 * azHtml5Head: a `<base>`, `<script>`, `<template>` or `<title>` written there
 * is the mode's anything-else branch, so it closes the noscript and lands in
 * the head beside it.
 */
static const char * const azHtml5HeadNoscript[] = {
	"basefont","bgsound","link","meta","noframes","style"
};
/*
 * A start tag that closes an open `<p>`.  This is the spec's list verbatim: it
 * is the one piece of `in body` that cannot be derived from the stack, because
 * it is a property of the tag being opened rather than of what is open.
 *
 * `table` is the one row with a condition on it -- it closes a `<p>` only when
 * the document is NOT in quirks mode -- and it is the only thing quirks mode
 * decides in this parser.  Swept: of the whole list, `table` under
 * `<body><p>a<NAME>` is the only name whose answer moves with the doctype.
 */
static const char * const azHtml5ClosesP[] = {
	"address","article","aside","blockquote","center","details","dialog","dir",
	"div","dl","fieldset","figcaption","figure","footer","form","h1","h2","h3",
	"h4","h5","h6","header","hgroup","hr","li","main","menu","nav","ol","p",
	"plaintext","pre","search","section","summary","table","ul","xmp"
};
/*
 * A doctype that puts the document in QUIRKS mode.  The three lists below are
 * matched against the identifiers LOWERCASED, because every comparison the
 * question makes is ASCII case-insensitive -- `-//w3c//dtd html 4.01
 * transitional//en` is the same answer as the spelling with capitals, and the
 * IBM system identifier answers under `HTTP://WWW.IBM.COM/...` too.
 *
 * `azHtml5QuirksPubPfx` is matched as a PREFIX, so a public identifier that
 * carries a trailing `//EN` still answers; the other two are matched whole.
 * Swept out of php rather than read off the spec: all 55 prefixes were asked
 * with and without a system identifier, in both cases, and the near misses
 * (`-//IETF//DTD HTML 4.0//EN`, `-//W3C//DTD HTML 3.3//EN`, a leading space)
 * were asked too, to prove the list is not merely a substring test.
 */
static const char * const azHtml5QuirksPubPfx[] = {
	"+//silmaril//dtd html pro v0r11 19970101//",
	"-//as//dtd html 3.0 aswedit + extensions//",
	"-//advasoft ltd//dtd html 3.0 aswedit + extensions//",
	"-//ietf//dtd html 2.0 level 1//",
	"-//ietf//dtd html 2.0 level 2//",
	"-//ietf//dtd html 2.0 strict level 1//",
	"-//ietf//dtd html 2.0 strict level 2//",
	"-//ietf//dtd html 2.0 strict//",
	"-//ietf//dtd html 2.0//",
	"-//ietf//dtd html 2.1e//",
	"-//ietf//dtd html 3.0//",
	"-//ietf//dtd html 3.2 final//",
	"-//ietf//dtd html 3.2//",
	"-//ietf//dtd html 3//",
	"-//ietf//dtd html level 0//",
	"-//ietf//dtd html level 1//",
	"-//ietf//dtd html level 2//",
	"-//ietf//dtd html level 3//",
	"-//ietf//dtd html strict level 0//",
	"-//ietf//dtd html strict level 1//",
	"-//ietf//dtd html strict level 2//",
	"-//ietf//dtd html strict level 3//",
	"-//ietf//dtd html strict//",
	"-//ietf//dtd html//",
	"-//metrius//dtd metrius presentational//",
	"-//microsoft//dtd internet explorer 2.0 html strict//",
	"-//microsoft//dtd internet explorer 2.0 html//",
	"-//microsoft//dtd internet explorer 2.0 tables//",
	"-//microsoft//dtd internet explorer 3.0 html strict//",
	"-//microsoft//dtd internet explorer 3.0 html//",
	"-//microsoft//dtd internet explorer 3.0 tables//",
	"-//netscape comm. corp.//dtd html//",
	"-//netscape comm. corp.//dtd strict html//",
	"-//o'reilly and associates//dtd html 2.0//",
	"-//o'reilly and associates//dtd html extended 1.0//",
	"-//o'reilly and associates//dtd html extended relaxed 1.0//",
	"-//sq//dtd html 2.0 hotmetal + extensions//",
	"-//softquad software//dtd hotmetal pro 6.0::19990601::extensions to html 4.0//",
	"-//softquad//dtd hotmetal pro 4.0::19971010::extensions to html 4.0//",
	"-//spyglass//dtd html 2.0 extended//",
	"-//sun microsystems corp.//dtd hotjava html//",
	"-//sun microsystems corp.//dtd hotjava strict html//",
	"-//w3c//dtd html 3 1995-03-24//",
	"-//w3c//dtd html 3.2 draft//",
	"-//w3c//dtd html 3.2 final//",
	"-//w3c//dtd html 3.2//",
	"-//w3c//dtd html 3.2s draft//",
	"-//w3c//dtd html 4.0 frameset//",
	"-//w3c//dtd html 4.0 transitional//",
	"-//w3c//dtd html experimental 19960712//",
	"-//w3c//dtd html experimental 970421//",
	"-//w3c//dtd w3 html//",
	"-//w3o//dtd w3 html 3.0//",
	"-//webtechs//dtd mozilla html 2.0//",
	"-//webtechs//dtd mozilla html//"
};
/* The public identifiers that answer only when spelled WHOLE. */
static const char * const azHtml5QuirksPubEq[] = {
	"-//w3o//dtd w3 html strict 3.0//en//",
	"-/w3c/dtd html 4.0 transitional/en",
	"html"
};
/*
 * The two prefixes that answer only when NO system identifier was spelled.
 * Spelling one turns them into the spec's LIMITED quirks, which is not quirks
 * for the one question this parser asks -- so nothing here has to name it.
 */
static const char * const azHtml5QuirksPubNoSys[] = {
	"-//w3c//dtd html 4.01 frameset//",
	"-//w3c//dtd html 4.01 transitional//"
};
/* The one system identifier that answers by itself. */
#define HTML5_QUIRKS_SYS \
	"http://www.ibm.com/data/dtd/v11/ibmxhtml1-transitional.dtd"

/*
 * The start tags that make a later `<frameset>` unwritable -- the spec's
 * frameset-ok flag, swept out of php rather than read off the list, because
 * the two disagree in one place: php clears the flag for `<input type=HIDDEN>`
 * where the spec asks for an ASCII case-INSENSITIVE match, so the comparison
 * below is the byte one php makes.  `<body>` is here too, but only its
 * explicit spelling clears the flag, so it is handled where a body is opened
 * rather than by name.
 */
static const char * const azHtml5NoFrameset[] = {
	"applet","area","br","button","dd","dt","embed","hr","iframe","image",
	"img","keygen","li","listing","marquee","object","plaintext","pre",
	"select","table","textarea","wbr","xmp"
};
/* The elements the head collects, wherever in the source they are spelled. */
static const char * const azHtml5Head[] = {
	"base","basefont","bgsound","link","meta","noframes","script","style",
	"template","title"
};
/*
 * The formatting elements: the ones an end tag does not simply close, because
 * a document that leaves one open across a close has it REOPENED after it.
 */
static const char * const azHtml5Fmt[] = {
	"a","b","big","code","em","font","i","nobr","s","small","strike","strong",
	"tt","u"
};
/*
 * The `special` category.  Only two questions ask it: which open element is
 * the `furthest block` an adoption moves out of, and which start tags skip the
 * reconstruction (everything here but the handful listed in Html5Reconstructs).
 */
static const char * const azHtml5Special[] = {
	"address","applet","area","article","aside","base","basefont","bgsound",
	"blockquote","body","br","button","caption","center","col","colgroup","dd",
	"details","dir","div","dl","dt","embed","fieldset","figcaption","figure",
	"footer","form","frame","frameset","h1","h2","h3","h4","h5","h6","head",
	"header","hgroup","hr","html","iframe","img","input","keygen","li","link",
	"listing","main","marquee","menu","meta","nav","noembed","noframes",
	"noscript","object","ol","p","param","plaintext","pre","script","search",
	"section","select","source","style","summary","table","tbody","td",
	"template","textarea","tfoot","th","thead","title","tr","track","ul","wbr",
	"xmp"
};
/* The elements "generate implied end tags" closes. */
static const char * const azHtml5ImpliedEnd[] = {
	"dd","dt","li","optgroup","option","p","rb","rp","rt","rtc"
};
/* The elements a scope question stops at -- a select among them, as php's
 * parser has it: what is open outside a select is not in scope inside it. */
static const char * const azHtml5Scope[] = {
	"applet","caption","html","marquee","object","select","table","td","template","th"
};
/*
 * The elements whose contents are their own formatting world: opening one
 * parks a MARKER on the list, and popping it clears back past that marker, so
 * a `<b>` left open outside is not reopened inside -- nor the other way.
 */
static const char * const azHtml5FmtMark[] = {
	"applet","caption","marquee","object","td","th"
};
/*
 * The special elements whose start tag reconstructs anyway.  Everything NOT
 * special reconstructs; these are the exceptions on the other side, and the
 * rest of the special list (the block containers, the head elements and the
 * table internals) does not.
 */
static const char * const azHtml5ReconSpecial[] = {
	"applet","area","br","button","embed","img","input","keygen","marquee",
	"object","select","wbr","xmp"
};
/*
 * The start tags a table's own insertion modes handle.  Everything else
 * spelled while a table, a row group or a row is the current node is content
 * the table cannot hold, and is FOSTER PARENTED -- moved out to just before
 * the table rather than left inside it.  `<form>` and a hidden `<input>` are
 * on this list too but are asked for by name: `<input>` only qualifies when
 * its `type` says `hidden`.
 */
static const char * const azHtml5TableOwn[] = {
	"caption","col","colgroup","script","style","table","tbody","td","template",
	"tfoot","th","thead","tr"
};
/*
 * The table furniture, written where no table is open.  Each of these names
 * belongs to a table's own insertion mode, and `in body` -- which is where one
 * arrives when the source forgot the `<table>`, or put the tag inside a
 * `<select>` or a `<p>` -- DROPS it and carries on, so the text after it lands
 * in whatever was already open rather than inside an element nothing can nest.
 *
 * `head` and `frame` are the same refusal and are answered on their own, because
 * they are dropped whether or not a table is open.
 */
static const char * const azHtml5NoTable[] = {
	"caption","col","colgroup","tbody","td","tfoot","th","thead","tr"
};

/* sx has no NUL-terminated comparator; every name here is one. */
/*
 * SyBlobNullAppend terminates a blob without counting the NUL, which is what
 * every reader of one wants -- but the attribute buffer packs name after value
 * after name and reads each back by offset, so its separators have to be real
 * bytes or the next append lands on top of them.
 */
static void Html5EndStr(SyBlob *pBlob)
{
	char zNul = 0;
	SyBlobAppend(pBlob,&zNul,1);
}
static int Html5Eq(const char *zLeft,const char *zRight)
{
	sxu32 n = SyStrlen(zLeft);
	return n == SyStrlen(zRight) && SyMemcmp(zLeft,zRight,n) == 0;
}
static int Html5NameIn(const char * const *apList,int nList,const char *zName)
{
	int i;
	for( i = 0 ; i < nList ; ++i ){
		if( Html5Eq(apList[i],zName) ){
			return 1;
		}
	}
	return 0;
}
#define HTML5_IN(L,z) Html5NameIn((L),(int)SX_ARRAYSIZE(L),(z))

/* ------------------------------------------------------------------ *
 * The tokenizer
 * ------------------------------------------------------------------ */

/* The tokenizer asks the tree exactly one question -- see the CDATA branch. */
static xmlNodePtr Html5Top(html5_parser *p);
static int Html5NsKind(xmlNodePtr pEl);

static int Html5Peek(html5_parser *p,sxu32 nAhead)
{
	return (p->iPos + nAhead < p->nIn) ? p->zIn[p->iPos + nAhead] : -1;
}
static int Html5Read(html5_parser *p)
{
	int c;
	if( p->iPos >= p->nIn ){
		return -1;
	}
	c = p->zIn[p->iPos++];
	if( c == '\n' ){
		p->iLine++;
		p->iCol = 1;
	}else{
		p->iCol++;
	}
	return c;
}
/* A fragment context that runs one of the table modes (see Html5FloorMode). */
static int Html5FloorIsTable(const char *zFloor)
{
	return zFloor && (Html5Eq(zFloor,"table") || Html5Eq(zFloor,"tbody")
		|| Html5Eq(zFloor,"thead") || Html5Eq(zFloor,"tfoot") || Html5Eq(zFloor,"tr"));
}
static int Html5IsSpace(int c)
{
	return c == ' ' || c == '\n' || c == '\t' || c == '\f' || c == '\r';
}
/*
 * The tree constructor's whitespace is not the tokenizer's.  A run reaching a
 * mode that IGNORES whitespace -- or that keeps only the leading whitespace of
 * a run and hands the rest one mode out -- stops at a form feed, which php
 * reads as content there: `<head>\f<title>` closes the head where
 * `<head> <title>` does not, and a `\f` before `<html>` is body text rather
 * than nothing.  It is whitespace again wherever a run is KEPT rather than
 * dropped, which is why the frameset modes and the table's foster question
 * still ask `Html5IsSpace`.
 */
static int Html5IsIgnSpace(int c)
{
	return c != '\f' && Html5IsSpace(c);
}
static int Html5Lower(int c)
{
	return (c >= 'A' && c <= 'Z') ? c + 32 : c;
}
/* Does the source at the cursor spell `zWord`, case-insensitively? */
static int Html5LookWord(html5_parser *p,const char *zWord)
{
	sxu32 i;
	for( i = 0 ; zWord[i] != 0 ; ++i ){
		int c = Html5Peek(p,i);
		if( c < 0 || Html5Lower(c) != Html5Lower((unsigned char)zWord[i]) ){
			return 0;
		}
	}
	return 1;
}
static void Html5Skip(html5_parser *p,sxu32 n)
{
	while( n-- > 0 ){
		Html5Read(p);
	}
}
static void Html5Err(html5_parser *p,const char *zKind,const char *zName,
	sxu32 iLine,sxu32 iCol,sxu32 iCol2)
{
	if( p->bNoImplied && iLine == 1
	 && Html5Eq(zName,"unexpected-token-in-initial-mode") ){
		/* php mimics libxml's silence about a missing doctype here */
		return;
	}
	if( p->xErr ){
		p->xErr(p->pErrUser,zKind,zName,iLine,iCol,iCol2);
	}
}
/* Append one code point as UTF-8. */
static void Html5PutUtf8(SyBlob *pOut,unsigned int c)
{
	unsigned char zBuf[4];
	int n = 0;
	if( c < 0x80 ){
		zBuf[n++] = (unsigned char)c;
	}else if( c < 0x800 ){
		zBuf[n++] = (unsigned char)(0xC0 | (c >> 6));
		zBuf[n++] = (unsigned char)(0x80 | (c & 0x3F));
	}else if( c < 0x10000 ){
		zBuf[n++] = (unsigned char)(0xE0 | (c >> 12));
		zBuf[n++] = (unsigned char)(0x80 | ((c >> 6) & 0x3F));
		zBuf[n++] = (unsigned char)(0x80 | (c & 0x3F));
	}else{
		zBuf[n++] = (unsigned char)(0xF0 | (c >> 18));
		zBuf[n++] = (unsigned char)(0x80 | ((c >> 12) & 0x3F));
		zBuf[n++] = (unsigned char)(0x80 | ((c >> 6) & 0x3F));
		zBuf[n++] = (unsigned char)(0x80 | (c & 0x3F));
	}
	SyBlobAppend(pOut,(const void *)zBuf,(sxu32)n);
}
/*
 * One source byte into a name, an attribute, a comment or a text-state run.
 * Every state but the data one REPLACES a NUL rather than passing it on: the
 * byte terminates a C string, so a tag name or a comment that kept one would
 * be truncated at it rather than carry it, and php's answer everywhere here
 * is the replacement character.
 */
static void Html5PutByte(SyBlob *pOut,int c)
{
	char zc = (char)c;
	if( zc != 0 ){
		SyBlobAppend(pOut,&zc,1);
	}else{
		Html5PutUtf8(pOut,0xFFFD);
	}
}
/*
 * The numeric reference's replacement table: the C1 block is not what the
 * bytes say it is, and every other refused value is the replacement character.
 */
static unsigned int Html5NumRepl(unsigned int c)
{
	static const unsigned int aC1[32] = {
		0x20AC,0x0081,0x201A,0x0192,0x201E,0x2026,0x2020,0x2021,
		0x02C6,0x2030,0x0160,0x2039,0x0152,0x008D,0x017D,0x008F,
		0x0090,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,
		0x02DC,0x2122,0x0161,0x203A,0x0153,0x009D,0x017E,0x0178
	};
	if( c >= 0x80 && c <= 0x9F ){
		return aC1[c - 0x80];
	}
	if( c == 0 || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF) ){
		return 0xFFFD;
	}
	return c;
}
/*
 * A character reference at the cursor, which has NOT yet consumed the `&`.
 * Anything that does not resolve is the literal text it was spelled with,
 * which is why the whole thing is written as "copy on failure".
 */
static void Html5CharRef(html5_parser *p,SyBlob *pOut,int bAttr)
{
	sxu32 iSave = p->iPos;
	sxu32 iLine = p->iLine,iCol = p->iCol;
	int c;
	Html5Read(p);  /* the '&' */
	c = Html5Peek(p,0);
	if( c == '#' ){
		unsigned int iVal = 0;
		int nDig = 0,bHex = 0;
		Html5Read(p);
		c = Html5Peek(p,0);
		if( c == 'x' || c == 'X' ){
			bHex = 1;
			Html5Read(p);
		}
		for(;;){
			c = Html5Peek(p,0);
			if( c < 0 ){
				break;
			}
			if( c >= '0' && c <= '9' ){
				iVal = iVal * (bHex ? 16 : 10) + (unsigned int)(c - '0');
			}else if( bHex && Html5Lower(c) >= 'a' && Html5Lower(c) <= 'f' ){
				iVal = iVal * 16 + (unsigned int)(Html5Lower(c) - 'a' + 10);
			}else{
				break;
			}
			if( iVal > 0x10FFFF ){
				iVal = 0x110000;   /* clamped; the table answers FFFD for it */
			}
			nDig++;
			Html5Read(p);
		}
		if( nDig < 1 ){
			p->iPos = iSave;
			p->iLine = iLine;
			p->iCol = iCol;
			Html5Read(p);
			SyBlobAppend(pOut,"&",1);
			return;
		}
		if( Html5Peek(p,0) == ';' ){
			Html5Read(p);
		}
		Html5PutUtf8(pOut,Html5NumRepl(iVal));
		return;
	}
	/*
	 * A named reference.  libxml's table is the HTML4 name set and is keyed by
	 * the bare name, so the longest run of name characters is looked up whole:
	 * the spec's longest-match walk over a 2231-name table is not reachable
	 * from here, and a name this table does not hold stays literal text.
	 */
	{
		char zName[32];
		int n = 0;
		sxu32 cEnt;
		for(;;){
			c = Html5Peek(p,(sxu32)n);
			if( c < 0 || n >= (int)sizeof(zName) - 1 ){
				break;
			}
			if( !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
			   || (c >= '0' && c <= '9')) ){
				break;
			}
			zName[n++] = (char)c;
		}
		zName[n] = 0;
		c = Html5Peek(p,(sxu32)n);
		/*
		 * In an attribute a reference that states no `;` and is followed by a
		 * name character or `=` is NOT one: that rule is what keeps a query
		 * string's `?a=1&copy=2` from becoming a copyright sign.
		 */
		if( n > 0 && (c == ';' || (!bAttr && c != '=')) ){
			cEnt = Html5EntLookup(zName);
			if( cEnt == 0 && c == ';' ){
				Html5Err(p,"tokenizer","unknown-named-character-reference",
					iLine,iCol + (sxu32)n + 1,iCol + (sxu32)n + 1);
			}
			if( cEnt ){
				Html5Skip(p,(sxu32)n);
				if( Html5Peek(p,0) == ';' ){
					Html5Read(p);
				}
				Html5PutUtf8(pOut,(unsigned int)cEnt);
				return;
			}
		}
	}
	SyBlobAppend(pOut,"&",1);
}
/* The attribute states, entered with the cursor on the first name character. */
static void Html5ReadAttrs(html5_parser *p)
{
	for(;;){
		html5_attr sAttr;
		int c;
		while( Html5IsSpace(Html5Peek(p,0)) ){
			Html5Read(p);
		}
		c = Html5Peek(p,0);
		if( c < 0 || c == '>' ){
			break;
		}
		if( c == '/' ){
			Html5Read(p);
			if( Html5Peek(p,0) == '>' ){
				p->bSelfClose = 1;
			}
			continue;
		}
		sAttr.nNameOfs = SyBlobLength(&p->sAttrBuf);
		for(;;){
			c = Html5Peek(p,0);
			if( c < 0 || Html5IsSpace(c) || c == '>' || c == '=' || c == '/' ){
				break;
			}
			Html5PutByte(&p->sAttrBuf,Html5Lower(Html5Read(p)));
		}
		Html5EndStr(&p->sAttrBuf);
		while( Html5IsSpace(Html5Peek(p,0)) ){
			Html5Read(p);
		}
		sAttr.nValOfs = SyBlobLength(&p->sAttrBuf);
		if( Html5Peek(p,0) == '=' ){
			int qc;
			Html5Read(p);
			while( Html5IsSpace(Html5Peek(p,0)) ){
				Html5Read(p);
			}
			qc = Html5Peek(p,0);
			if( qc == '"' || qc == '\'' ){
				Html5Read(p);
				for(;;){
					c = Html5Peek(p,0);
					if( c < 0 || c == qc ){
						if( c == qc ){
							Html5Read(p);
						}
						break;
					}
					if( c == '&' ){
						Html5CharRef(p,&p->sAttrBuf,TRUE);
					}else{
						Html5PutByte(&p->sAttrBuf,Html5Read(p));
					}
				}
			}else{
				for(;;){
					c = Html5Peek(p,0);
					if( c < 0 || Html5IsSpace(c) || c == '>' ){
						break;
					}
					if( c == '&' ){
						Html5CharRef(p,&p->sAttrBuf,TRUE);
					}else{
						Html5PutByte(&p->sAttrBuf,Html5Read(p));
					}
				}
			}
		}
		Html5EndStr(&p->sAttrBuf);
		SySetPut(&p->sAttr,(const void *)&sAttr);
	}
	if( Html5Peek(p,0) == '>' ){
		Html5Read(p);
	}
}
/* The comment states: everything to `-->`, or to the end of the source. */
/*
 * One quoted doctype identifier.  Answers 0 when the source ENDED it rather
 * than closed it -- either at end of input or at a `>`, both of which the spec
 * calls abrupt and both of which set the force-quirks flag.  What was read
 * before the abrupt end is KEPT: php answers `<!DOCTYPE html PUBLIC "abc>def`
 * with the public identifier `abc` and the rest of the line as content, so
 * neither the bytes nor the `>` may be given back.
 */
static int Html5ReadDoctypeId(html5_parser *p,SyBlob *pOut,int cQuote)
{
	for(;;){
		int c = Html5Peek(p,0);
		if( c < 0 ){
			return 0;
		}
		if( c == '>' ){
			Html5Read(p);
			return 0;
		}
		if( c == cQuote ){
			Html5Read(p);
			return 1;
		}
		Html5PutByte(pOut,Html5Read(p));
	}
}
/* Everything to the doctype's `>`, kept by nobody. */
static void Html5BogusDoctype(html5_parser *p)
{
	for(;;){
		int c = Html5Peek(p,0);
		if( c < 0 ){
			return;
		}
		Html5Read(p);
		if( c == '>' ){
			return;
		}
	}
}
/*
 * Past the system identifier.  Junk here is a parse error and nothing more:
 * php answers `<!DOCTYPE HTML SYSTEM "b" extra>` with the system identifier
 * intact and the document NOT in quirks mode.
 */
static void Html5AfterDoctypeSysId(html5_parser *p)
{
	for(;;){
		int c = Html5Peek(p,0);
		if( c < 0 ){
			p->bForceQuirks = 1;
			return;
		}
		if( c == '>' ){
			Html5Read(p);
			return;
		}
		if( !Html5IsSpace(c) ){
			Html5BogusDoctype(p);
			return;
		}
		Html5Read(p);
	}
}
/*
 * The doctype's public and system identifiers, read from just past its name.
 * php keeps both on the node -- `$doctype->publicId` and `->systemId` answer
 * them -- and asks the pair one further question of its own: whether the
 * document is in QUIRKS mode, which is the one thing that decides whether a
 * `<table>` closes an open `<p>`.  Neither may be dropped.
 *
 * The force-quirks flag is set exactly where the spec sets it, and the one
 * place that is easy to get wrong is the bogus tail: reached from after the
 * SYSTEM identifier it sets nothing, reached from anywhere earlier it sets the
 * flag.  php agrees -- `PUBLIC "a" junk` is quirks and `SYSTEM "b" extra` is
 * not -- so the two exits below are deliberately not shared.
 */
static void Html5ReadDoctypeIds(html5_parser *p)
{
	int c,bPublic;
	for(;;){
		c = Html5Peek(p,0);
		if( c < 0 ){
			p->bForceQuirks = 1;
			return;
		}
		if( c == '>' ){
			Html5Read(p);
			return;
		}
		if( !Html5IsSpace(c) ){
			break;
		}
		Html5Read(p);
	}
	if( Html5LookWord(p,"PUBLIC") ){
		bPublic = 1;
		Html5Skip(p,6);
	}else if( Html5LookWord(p,"SYSTEM") ){
		bPublic = 0;
		Html5Skip(p,6);
	}else{
		/* A word that is neither keyword: the rest is bogus and quirks. */
		p->bForceQuirks = 1;
		Html5BogusDoctype(p);
		return;
	}
	/*
	 * The keyword and its identifier need no whitespace between them: php
	 * reads `PUBLIC"a""b"` as the pair, a parse error that changes nothing
	 * else -- in particular it does NOT force quirks.
	 */
	while( Html5IsSpace(Html5Peek(p,0)) ){
		Html5Read(p);
	}
	c = Html5Peek(p,0);
	if( c != '"' && c != '\'' ){
		/* No identifier where one was promised. */
		p->bForceQuirks = 1;
		if( c == '>' ){
			Html5Read(p);
		}else if( c >= 0 ){
			Html5BogusDoctype(p);
		}
		return;
	}
	Html5Read(p);
	if( !Html5ReadDoctypeId(p,bPublic ? &p->sPubId : &p->sSysId,c) ){
		p->bForceQuirks = 1;
		p->bDocSys = !bPublic;
		return;
	}
	if( !bPublic ){
		p->bDocSys = 1;
		Html5AfterDoctypeSysId(p);
		return;
	}
	/*
	 * Between the two identifiers.  A quote reached with no whitespace before
	 * it is again only a parse error; anything else that is not the close is
	 * bogus AND quirks, which is where this path differs from the one after a
	 * system identifier.
	 */
	for(;;){
		c = Html5Peek(p,0);
		if( c < 0 ){
			p->bForceQuirks = 1;
			return;
		}
		if( c == '>' ){
			Html5Read(p);
			return;
		}
		if( !Html5IsSpace(c) ){
			break;
		}
		Html5Read(p);
	}
	if( c != '"' && c != '\'' ){
		p->bForceQuirks = 1;
		Html5BogusDoctype(p);
		return;
	}
	Html5Read(p);
	if( !Html5ReadDoctypeId(p,&p->sSysId,c) ){
		p->bForceQuirks = 1;
		p->bDocSys = 1;
		return;
	}
	p->bDocSys = 1;
	Html5AfterDoctypeSysId(p);
}
static void Html5ReadComment(html5_parser *p)
{
	for(;;){
		int c = Html5Peek(p,0);
		if( c < 0 ){
			break;
		}
		if( c == '-' && Html5Peek(p,1) == '-' && Html5Peek(p,2) == '>' ){
			Html5Skip(p,3);
			break;
		}
		Html5PutByte(&p->sBuf,Html5Read(p));
	}
	p->iTok = HTML5_TOK_COMMENT;
}
/* A bogus comment: everything to the next `>` is the comment's data. */
static void Html5BogusComment(html5_parser *p)
{
	for(;;){
		int c = Html5Peek(p,0);
		if( c < 0 ){
			break;
		}
		if( c == '>' ){
			Html5Read(p);
			break;
		}
		Html5PutByte(&p->sBuf,Html5Read(p));
	}
	p->iTok = HTML5_TOK_COMMENT;
}
/*
 * The text-only tokenizer the tree constructor arms by name: one text token
 * running to the matching end tag, which is then the next token -- or, when
 * zEnd is 0, to end of file, because `<plaintext>` has no end tag.
 *
 * Unlike the data state, these states do not DROP a NUL: the spec replaces it
 * with U+FFFD here, and the byte is observable in the text node that results.
 */
static void Html5ReadText(html5_parser *p,const char *zEnd,int bRcdata)
{
	for(;;){
		int c = Html5Peek(p,0);
		if( c < 0 ){
			break;
		}
		if( zEnd && c == '<' && Html5Peek(p,1) == '/' ){
			sxu32 n = (sxu32)SyStrlen(zEnd);
			sxu32 i;
			int bMatch = 1;
			for( i = 0 ; i < n ; ++i ){
				int d = Html5Peek(p,2 + i);
				if( d < 0 || Html5Lower(d) != (int)(unsigned char)zEnd[i] ){
					bMatch = 0;
					break;
				}
			}
			if( bMatch ){
				int d = Html5Peek(p,2 + n);
				if( d < 0 || d == '>' || d == '/' || Html5IsSpace(d) ){
					break;
				}
			}
		}
		if( bRcdata && c == '&' ){
			Html5CharRef(p,&p->sBuf,FALSE);
			continue;
		}
		Html5PutByte(&p->sBuf,Html5Read(p));
	}
	p->iTok = HTML5_TOK_TEXT;
}
/*
 * One token.  The tree constructor drives this and may arm p->iText first,
 * which takes the text-only path above instead of the data state.
 */
static void Html5NextToken(html5_parser *p)
{
	int c;
	p->iNodeLine = p->iLine;
	p->iTok = HTML5_TOK_EOF;
	p->bSelfClose = 0;
	p->bTextTok = 0;
	SyBlobReset(&p->sBuf);
	SyBlobReset(&p->sAttrBuf);
	SySetReset(&p->sAttr);
	if( p->iCtxText != HTML5_TEXT_NONE ){
		/* A fragment parsed for a `<title>`, a `<style>`, a `<plaintext>`...
		 * starts in that element's text state, and no start tag was ever
		 * emitted for an end tag to be the APPROPRIATE one: the whole input
		 * is the one text token, its `</title>` included. */
		int bRc = p->iCtxText == HTML5_TEXT_RCDATA;
		p->iCtxText = HTML5_TEXT_NONE;
		Html5ReadText(p,0,bRc);
		if( SyBlobLength(&p->sBuf) > 0 ){
			p->bTextTok = 1;
			return;
		}
	}
	if( p->iText != HTML5_TEXT_NONE ){
		char zEnd[32];
		int nEnd = (int)SyBlobLength(&p->sName);
		int bRc = p->iText == HTML5_TEXT_RCDATA;
		int bPlain = p->iText == HTML5_TEXT_PLAIN;
		if( nEnd > (int)sizeof(zEnd) - 1 ){
			nEnd = (int)sizeof(zEnd) - 1;
		}
		SyMemcpy(SyBlobData(&p->sName),zEnd,(sxu32)nEnd);
		zEnd[nEnd] = 0;
		p->iText = HTML5_TEXT_NONE;
		if( bPlain || SyBlobLength(&p->sName) > 0 ){
			Html5ReadText(p,bPlain ? 0 : zEnd,bRc);
			if( SyBlobLength(&p->sBuf) > 0 ){
				p->bTextTok = 1;
				return;
			}
		}
	}
	SyBlobReset(&p->sName);
	c = Html5Peek(p,0);
	if( c < 0 ){
		return;
	}
	if( c != '<' ){
		/* The data state: text to the next `<`, references resolved. A NUL
		 * stays in the token: the tree builder drops it in HTML content and
		 * replaces it in foreign content (Html5NulText). */
		sxu32 iStart = p->iPos;
		p->iTxtLine = p->iLine;
		p->iTxtCol = p->iCol;
		for(;;){
			c = Html5Peek(p,0);
			if( c < 0 || c == '<' ){
				break;
			}
			if( c == '&' ){
				Html5CharRef(p,&p->sBuf,FALSE);
				continue;
			}
			{
				sxu32 iLine = p->iLine,iCol = p->iCol;
				char zc = (char)Html5Read(p);
				if( zc == 0 ){
					Html5Err(p,"tokenizer","unexpected-null-character",
						iLine,iCol,iCol);
				}
				SyBlobAppend(&p->sBuf,&zc,1);
			}
		}
		/* lexbor reports a text span as a byte range from where it starts,
		 * across any newline in it. */
		p->iTxtCol2 = p->iTxtCol + (p->iPos > iStart ? p->iPos - iStart - 1 : 0);
		p->bTxtLt = Html5Peek(p,0) == '<';
		p->iTok = HTML5_TOK_TEXT;
		return;
	}
	c = Html5Peek(p,1);
	if( c == '!' ){
		Html5Skip(p,2);
		if( Html5Peek(p,0) == '-' && Html5Peek(p,1) == '-' ){
			Html5Skip(p,2);
			Html5ReadComment(p);
			return;
		}
		/*
		 * `<![CDATA[` is a bogus COMMENT in HTML and a run of character data
		 * in foreign content -- the one question the tokenizer has to ask the
		 * tree, because the same bytes mean two different things depending on
		 * what is open.  The run is raw: no character reference is resolved
		 * inside it.
		 */
		if( Html5NsKind(Html5Top(p)) != HTML5_NSK_HTML
		 && Html5Peek(p,0) == '[' && Html5Peek(p,1) == 'C'
		 && Html5Peek(p,2) == 'D' && Html5Peek(p,3) == 'A'
		 && Html5Peek(p,4) == 'T' && Html5Peek(p,5) == 'A'
		 && Html5Peek(p,6) == '[' ){
			Html5Skip(p,7);
			for(;;){
				int d = Html5Peek(p,0);
				char zc;
				if( d < 0 ){
					break;
				}
				if( d == ']' && Html5Peek(p,1) == ']' && Html5Peek(p,2) == '>' ){
					Html5Skip(p,3);
					break;
				}
				zc = (char)Html5Read(p);
				SyBlobAppend(&p->sBuf,&zc,1);
			}
			p->iTok = HTML5_TOK_TEXT;
			return;
		}
		if( Html5LookWord(p,"DOCTYPE") ){
			Html5Skip(p,7);
			SyBlobReset(&p->sPubId);
			SyBlobReset(&p->sSysId);
			p->bDocSys = 0;
			p->bForceQuirks = 0;
			while( Html5IsSpace(Html5Peek(p,0)) ){
				Html5Read(p);
			}
			for(;;){
				int d = Html5Peek(p,0);
				if( d < 0 || Html5IsSpace(d) || d == '>' ){
					break;
				}
				Html5PutByte(&p->sName,Html5Lower(Html5Read(p)));
			}
			SyBlobNullAppend(&p->sName);
			Html5ReadDoctypeIds(p);
			SyBlobNullAppend(&p->sPubId);
			SyBlobNullAppend(&p->sSysId);
			p->iTok = HTML5_TOK_DOCTYPE;
			return;
		}
		Html5Err(p,"tokenizer","incorrectly-opened-comment",
			p->iLine,p->iCol,p->iCol);
		Html5BogusComment(p);
		return;
	}
	if( c == '?' ){
		Html5Read(p);
		Html5Err(p,"tokenizer","unexpected-question-mark-instead-of-tag-name",
			p->iLine,p->iCol,p->iCol);
		Html5BogusComment(p);
		return;
	}
	if( c == '/' ){
		int d = Html5Peek(p,2);
		if( d < 0 ){
			/* `</` at the end of the source is literal text. */
			SyBlobAppend(&p->sBuf,"</",2);
			Html5Skip(p,2);
			p->iTok = HTML5_TOK_TEXT;
			return;
		}
		if( !((d >= 'a' && d <= 'z') || (d >= 'A' && d <= 'Z')) ){
			Html5Skip(p,2);
			Html5BogusComment(p);
			return;
		}
		Html5Skip(p,2);
		p->iTok = HTML5_TOK_END;
	}else if( (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ){
		Html5Read(p);
		p->iTok = HTML5_TOK_START;
	}else{
		/* `<` that opens nothing is the character it is. */
		Html5Read(p);
		SyBlobAppend(&p->sBuf,"<",1);
		p->iTok = HTML5_TOK_TEXT;
		return;
	}
	p->iTokLine = p->iLine;
	p->iTokCol = p->iCol;
	for(;;){
		int d = Html5Peek(p,0);
		if( d < 0 || Html5IsSpace(d) || d == '>' || d == '/' ){
			break;
		}
		Html5PutByte(&p->sName,Html5Lower(Html5Read(p)));
	}
	p->iTokCol2 = p->iCol > p->iTokCol ? p->iCol - 1 : p->iTokCol;
	SyBlobNullAppend(&p->sName);
	Html5ReadAttrs(p);
}

/* ------------------------------------------------------------------ *
 * The tree constructor
 * ------------------------------------------------------------------ */

static const char * Html5TokName(html5_parser *p)
{
	return SyBlobLength(&p->sName) > 0 ? (const char *)SyBlobData(&p->sName) : "";
}
static xmlNodePtr Html5Top(html5_parser *p)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	sxu32 n = SySetUsed(&p->sOpen);
	return n > 0 ? apStack[n - 1] : 0;
}
/* Where a node goes: the innermost open element, or the document itself. */
static xmlNodePtr Html5Target(html5_parser *p)
{
	xmlNodePtr pTop = Html5Top(p);
	return pTop ? pTop : (xmlNodePtr)p->pDoc;
}
static void Html5Push(html5_parser *p,xmlNodePtr pNode)
{
	SySetPut(&p->sOpen,(const void *)&pNode);
}
static void Html5FmtClearToMarker(html5_parser *p);
static void Html5Pop(html5_parser *p)
{
	xmlNodePtr pTop = Html5Top(p);
	if( pTop && pTop == p->pFloor ){
		return;
	}
	SySetPop(&p->sOpen);
	if( pTop && HTML5_IN(azHtml5FmtMark,(const char *)pTop->name) ){
		Html5FmtClearToMarker(p);
	}
}
/* Where `pEl` sits in the open stack, counted from the root, or -1. */
static int Html5StackIndex(html5_parser *p,xmlNodePtr pEl)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int i,n = (int)SySetUsed(&p->sOpen);
	for( i = 0 ; i < n ; ++i ){
		if( apStack[i] == pEl ){
			return i;
		}
	}
	return -1;
}
/*
 * The adoption moves entries about in the middle of both lists, which is the
 * one thing SySet has no verb for; its slots are contiguous, so a shift is the
 * whole of it.
 */
static void Html5SetRemoveAt(SySet *pSet,int i)
{
	xmlNodePtr *ap = (xmlNodePtr *)SySetBasePtr(pSet);
	int n = (int)SySetUsed(pSet);
	if( i < 0 || i >= n ){
		return;
	}
	for( ; i + 1 < n ; ++i ){
		ap[i] = ap[i + 1];
	}
	pSet->nUsed = (sxu32)(n - 1);
}
static void Html5SetInsertAt(SySet *pSet,int i,xmlNodePtr pEl)
{
	xmlNodePtr *ap;
	int j,n;
	SySetPut(pSet,(const void *)&pEl);       /* grow by one, then shift */
	ap = (xmlNodePtr *)SySetBasePtr(pSet);
	n = (int)SySetUsed(pSet);
	if( i < 0 ){
		i = 0;
	}
	if( i > n - 1 ){
		return;
	}
	for( j = n - 1 ; j > i ; --j ){
		ap[j] = ap[j - 1];
	}
	ap[i] = pEl;
}
/* Is `zName` open?  Answers the depth from the top, or -1. */
static int Html5OpenDepth(html5_parser *p,const char *zName)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	sxu32 n = SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		if( apStack[n] == p->pFloor ){
			break;
		}
		if( Html5Eq((const char *)apStack[n]->name,zName) ){
			return (int)(SySetUsed(&p->sOpen) - 1 - n);
		}
	}
	return -1;
}
/* Pop everything down to and including the innermost `zName`, if it is open. */
static void Html5PopTo(html5_parser *p,const char *zName)
{
	int iDepth = Html5OpenDepth(p,zName);
	if( iDepth < 0 ){
		return;
	}
	while( iDepth-- >= 0 ){
		Html5Pop(p);
	}
}
/*
 * The declaration for `zHref` that `pEl` should carry: the innermost one
 * already in scope above it, or a fresh one minted on the element itself.  A
 * foreign subtree therefore states its namespace once, on the `<svg>` or
 * `<math>` that opened it, and every descendant points at that same one.
 */
static xmlNsPtr Html5NsGet(html5_parser *p,xmlNodePtr pEl,const char *zHref,
	const char *zPrefix)
{
	xmlNsPtr pNs = xmlSearchNsByHref(p->pDoc,pEl,(const xmlChar *)zHref);
	if( pNs == 0 ){
		pNs = xmlNewNs(pEl,(const xmlChar *)zHref,(const xmlChar *)zPrefix);
		/* The source did not write this one -- the tree construction rules
		 * did, because an element or an attribute has to be in SOME namespace.
		 * php spells such a binding nowhere: it is on no attribute map, and a
		 * serializer that needs a declaration mints its own. */
		PH7_DomNsMarkUnspelt(pNs);
	}
	return pNs;
}
/*
 * Is one of the table's own insertion modes running?  The question is about
 * the CURRENT node rather than about a table being open anywhere: content
 * inside a `<td>` -- or inside an element already fostered out -- nests
 * normally, and only what lands directly in a table, a row group or a row is
 * misplaced.
 */
static int Html5InTableCtx(html5_parser *p)
{
	xmlNodePtr pTop = Html5Top(p);
	const char *z;
	if( pTop == 0 ){
		return 0;
	}
	z = (const char *)pTop->name;
	return Html5Eq(z,"table") || Html5Eq(z,"tbody") || Html5Eq(z,"thead")
		|| Html5Eq(z,"tfoot") || Html5Eq(z,"tr");
}
/*
 * Is a table open ANYWHERE on the stack?  Html5InTableCtx asks only about the
 * top, which is the right question for fostering and the wrong one here: inside
 * a `<td>` the top is the cell, and a stray `<td>` written there opens the next
 * cell rather than being dropped.
 */
static int Html5TableOpen(html5_parser *p)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	sxu32 n = SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		/*
		 * A template is a table context of its own: the spec answers a `<tr>`
		 * or a `<td>` written inside one by pushing `in table body` or `in
		 * row` whether or not a real table is anywhere, so the row survives
		 * and is not dropped as a table-only tag written outside a table.
		 */
		if( Html5Eq((const char *)apStack[n]->name,"template") ){
			return 1;
		}
		if( Html5Eq((const char *)apStack[n]->name,"table") ){
			return 1;
		}
		if( apStack[n] == p->pFloor ){
			/* A fragment parsed for a table, a row group or a row is in that
			 * table's modes with nothing of it on the stack. */
			return Html5NsKind(p->pFloor) == HTML5_NSK_HTML
				&& Html5FloorIsTable((const char *)p->pFloor->name);
		}
	}
	return 0;
}
/*
 * The node the fostered content goes immediately before: the innermost open
 * table.  A table with no parent has nowhere earlier to put anything, so the
 * caller falls back to an ordinary insertion -- the spec reaches for the
 * element under the table on the stack, which under NOIMPLIED may not exist.
 */
static xmlNodePtr Html5FosterBefore(html5_parser *p)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	sxu32 n = SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		if( Html5Eq((const char *)apStack[n]->name,"template") ){
			return 0;
		}
		if( Html5Eq((const char *)apStack[n]->name,"table") ){
			return apStack[n]->parent ? apStack[n] : 0;
		}
	}
	return 0;
}
/* Does fostering reach the fragment context before any real table or template? */
static int Html5FosterToFloor(html5_parser *p)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	sxu32 n = SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		if( apStack[n] == p->pFloor ){
			return 1;
		}
		if( Html5Eq((const char *)apStack[n]->name,"template")
		 || Html5Eq((const char *)apStack[n]->name,"table") ){
			return 0;
		}
	}
	return 0;
}
/*
 * Attach `pNode` where this token's content belongs.  Fostering needs BOTH
 * halves: the token has to be one the table modes hand to `in body`, and the
 * place it would land has to still be the table itself -- a second formatting
 * clone in one reconstruction nests inside the first, which is no longer a
 * table.
 *
 * Both insertion paths owe the same invariant -- no two adjacent text nodes --
 * and only the ordinary one gets it for free.  xmlAddChild merges a text node
 * into the parent's last child; xmlAddPrevSibling merges only when the node it
 * inserts BEFORE is itself text, because it compares `cur->name` against
 * `cur->prev->name`.  The foster target is always the open TABLE element, so
 * that test never fires here and every run fostered out past a table landed as
 * its own node: `<table>a<td>b</td>c</table>` left `a` and `c` side by side
 * where the spec -- which merges on the insertion POSITION, appending to the
 * node immediately before it when that node is text -- leaves `ac`.  The text
 * already sitting before the table is the same position, so `<div>d<table>a`
 * merges into `d` rather than opening a second node beside it.
 */
static void Html5Attach(html5_parser *p,xmlNodePtr pNode)
{
	xmlNodePtr pBefore = 0;
	if( pNode == 0 ){
		return;
	}
	if( p->bFoster && Html5InTableCtx(p) ){
		pBefore = Html5FosterBefore(p);
		if( pBefore == 0 && p->pFloor && Html5FosterToFloor(p) ){
			/* No table on the spec's stack: the foster parent is its root,
			 * whose children the stand-in collects. */
			xmlAddChild(p->pFloor,pNode);
			return;
		}
	}
	if( pBefore ){
		if( pNode->type == XML_TEXT_NODE && pBefore->prev
		 && pBefore->prev->type == XML_TEXT_NODE ){
			/* libxml's own merge, which is what xmlAddPrevSibling runs when it
			 * does decide to merge -- so the dict-allocated content case is
			 * handled the way every other text append in this tree handles it. */
			xmlNodeAddContent(pBefore->prev,pNode->content);
			xmlFreeNode(pNode);
			return;
		}
		xmlAddPrevSibling(pBefore,pNode);
	}else{
		xmlAddChild(Html5Target(p),pNode);
	}
}
/*
 * The line a node records, as php's lexbor bridge stores it: lexbor's token
 * line, which counts the newlines BEFORE the token (so the first line is 0),
 * and 0 for an element no token of its own built -- an implied html, head,
 * body or tbody.  libxml keeps an unsigned short, so a line past it is capped:
 * a TEXT node keeps the real one in psvi, where xmlGetLineNo() looks for it,
 * and a capped element answers through its first child, as libxml's own
 * big-line rule does.
 */
static void Html5SetLine(xmlNodePtr pNode,sxu32 iLine)
{
	if( pNode == 0 ){
		return;
	}
	iLine = iLine > 0 ? iLine - 1 : 0;
	if( iLine >= 65535 ){
		pNode->line = 65535;
		if( pNode->type == XML_TEXT_NODE ){
			pNode->psvi = (void *)(ptrdiff_t)iLine;
		}
	}else{
		pNode->line = (unsigned short)iLine;
	}
}
static xmlNodePtr Html5NewElemNs(html5_parser *p,const char *zName,const char *zHref)
{
	xmlNodePtr pParent = Html5Target(p);
	xmlNodePtr pEl = xmlNewDocNode(p->pDoc,0,(const xmlChar *)zName,0);
	if( pEl == 0 ){
		return 0;
	}
	if( p->iTok == HTML5_TOK_START
	 && (xmlStrcasecmp((const xmlChar *)zName,(const xmlChar *)Html5TokName(p)) == 0
	  || (Html5Eq(zName,"img") && Html5Eq(Html5TokName(p),"image"))) ){
		/* built for the start tag being processed: that token's line */
		Html5SetLine(pEl,p->iNodeLine);
	}
	if( zHref ){
		/* Attached first: the declaration in scope is only findable from a
		 * node that is already under the element that states it. */
		Html5Attach(p,pEl);
		xmlSetNs(pEl,Html5NsGet(p,pEl,zHref,0));
		return pEl;
	}
	if( (p->iFlags & HTML5_NO_DEF_NS) == 0 ){
		/*
		 * The declaration belongs to the root of the tree being built, so a
		 * document with one root states it once.  Under NOIMPLIED there can be
		 * several roots and each states its own -- there is no node above them
		 * that could hold one for all.
		 */
		if( pParent == (xmlNodePtr)p->pDoc || p->pNs == 0 ){
			p->pNs = xmlNewNs(pEl,(const xmlChar *)HTML5_NS,0);
			PH7_DomNsMarkUnspelt(p->pNs);
		}
		xmlSetNs(pEl,p->pNs);
	}
	Html5Attach(p,pEl);
	return pEl;
}
static xmlNodePtr Html5NewElem(html5_parser *p,const char *zName)
{
	return Html5NewElemNs(p,zName,0);
}
static void Html5AddAttrs(html5_parser *p,xmlNodePtr pEl)
{
	html5_attr *aAttr = (html5_attr *)SySetBasePtr(&p->sAttr);
	const char *zBuf = (const char *)SyBlobData(&p->sAttrBuf);
	sxu32 i,n = SySetUsed(&p->sAttr);
	for( i = 0 ; i < n ; ++i ){
		const char *zName = zBuf + aAttr[i].nNameOfs;
		const char *zVal = zBuf + aAttr[i].nValOfs;
		if( zName[0] == 0 ){
			continue;
		}
		/* A repeated attribute is the FIRST one; the rest are dropped. */
		if( xmlHasProp(pEl,(const xmlChar *)zName) ){
			continue;
		}
		xmlNewProp(pEl,(const xmlChar *)zName,(const xmlChar *)zVal);
	}
}
/*
 * A detached copy of a formatting element: same name, same attributes, no
 * children.  Both the reconstruction and the adoption mint one, because the
 * spec builds them from the TOKEN the original was created for and the token
 * is long gone by then -- the element it built is the only record of it.
 */
static xmlNodePtr Html5CloneFmt(html5_parser *p,xmlNodePtr pSrc)
{
	xmlNodePtr pEl = xmlNewDocNode(p->pDoc,0,pSrc->name,0);
	xmlAttrPtr pAttr;
	if( pEl == 0 ){
		return 0;
	}
	/* (no line: lexbor builds the copy from no token of its own, and php's
	 * getLineNo() answers 0 for it) */
	if( (p->iFlags & HTML5_NO_DEF_NS) == 0 && p->pNs ){
		xmlSetNs(pEl,p->pNs);
	}
	for( pAttr = pSrc->properties ; pAttr ; pAttr = pAttr->next ){
		xmlChar *zVal = xmlNodeListGetString(p->pDoc,pAttr->children,1);
		xmlNewProp(pEl,pAttr->name,zVal ? zVal : (const xmlChar *)"");
		if( zVal ){
			xmlFree(zVal);
		}
	}
	return pEl;
}
/* ------------------------------------------------------------------ *
 * The list of active formatting elements
 * ------------------------------------------------------------------ */

static int Html5FmtIndex(html5_parser *p,xmlNodePtr pEl)
{
	xmlNodePtr *apFmt = (xmlNodePtr *)SySetBasePtr(&p->sFmt);
	int i,n = (int)SySetUsed(&p->sFmt);
	for( i = 0 ; i < n ; ++i ){
		if( apFmt[i] == pEl ){
			return i;
		}
	}
	return -1;
}
static void Html5FmtRemove(html5_parser *p,xmlNodePtr pEl)
{
	Html5SetRemoveAt(&p->sFmt,Html5FmtIndex(p,pEl));
}
static void Html5FmtMarker(html5_parser *p)
{
	xmlNodePtr pNull = 0;
	SySetPut(&p->sFmt,(const void *)&pNull);
}
static void Html5FmtClearToMarker(html5_parser *p)
{
	xmlNodePtr *apFmt = (xmlNodePtr *)SySetBasePtr(&p->sFmt);
	int n = (int)SySetUsed(&p->sFmt);
	while( n-- > 0 ){
		if( apFmt[n] == 0 ){
			break;
		}
	}
	if( n >= 0 ){
		p->sFmt.nUsed = (sxu32)n;      /* the marker goes with them */
	}
}
/* The innermost entry named `zName` after the last marker, or 0. */
static xmlNodePtr Html5FmtLast(html5_parser *p,const char *zName)
{
	xmlNodePtr *apFmt = (xmlNodePtr *)SySetBasePtr(&p->sFmt);
	int n = (int)SySetUsed(&p->sFmt);
	while( n-- > 0 ){
		if( apFmt[n] == 0 ){
			break;
		}
		if( Html5Eq((const char *)apFmt[n]->name,zName) ){
			return apFmt[n];
		}
	}
	return 0;
}
/* Same name and same attributes -- the Noah's Ark clause asks both. */
static int Html5SameFmt(xmlNodePtr pLeft,xmlNodePtr pRight)
{
	xmlAttrPtr pA,pB;
	int nLeft = 0,nRight = 0;
	if( !Html5Eq((const char *)pLeft->name,(const char *)pRight->name) ){
		return 0;
	}
	for( pA = pLeft->properties ; pA ; pA = pA->next ){
		nLeft++;
	}
	for( pB = pRight->properties ; pB ; pB = pB->next ){
		nRight++;
	}
	if( nLeft != nRight ){
		return 0;
	}
	for( pA = pLeft->properties ; pA ; pA = pA->next ){
		xmlChar *zL,*zR;
		int bSame;
		if( xmlHasProp(pRight,pA->name) == 0 ){
			return 0;
		}
		zL = xmlNodeListGetString(pLeft->doc,pA->children,1);
		zR = xmlGetProp(pRight,pA->name);
		bSame = zL && zR && Html5Eq((const char *)zL,(const char *)zR);
		if( zL ){
			xmlFree(zL);
		}
		if( zR ){
			xmlFree(zR);
		}
		if( !bSame ){
			return 0;
		}
	}
	return 1;
}
/*
 * Push a formatting element, under the Noah's Ark clause: three entries that
 * agree on name and attributes are the most the list may hold after its last
 * marker, and a fourth evicts the outermost of them.
 */
static void Html5FmtPush(html5_parser *p,xmlNodePtr pEl)
{
	xmlNodePtr *apFmt = (xmlNodePtr *)SySetBasePtr(&p->sFmt);
	int i,n = (int)SySetUsed(&p->sFmt);
	int nSame = 0,iFirst = -1;
	for( i = n - 1 ; i >= 0 ; --i ){
		if( apFmt[i] == 0 ){
			break;
		}
		if( Html5SameFmt(apFmt[i],pEl) ){
			nSame++;
			iFirst = i;
		}
	}
	if( nSame >= 3 && iFirst >= 0 ){
		Html5SetRemoveAt(&p->sFmt,iFirst);
	}
	SySetPut(&p->sFmt,(const void *)&pEl);
}
/*
 * Reconstruct: every entry after the last one that is still open is reopened,
 * innermost last, as a fresh element in the current position.  This is what
 * puts the `<i>` back around the text after `<b><i>x</b>y`.
 */
static void Html5Reconstruct(html5_parser *p)
{
	xmlNodePtr *apFmt = (xmlNodePtr *)SySetBasePtr(&p->sFmt);
	int i,n = (int)SySetUsed(&p->sFmt);
	if( n < 1 ){
		return;
	}
	i = n - 1;
	if( apFmt[i] == 0 || Html5StackIndex(p,apFmt[i]) >= 0 ){
		return;
	}
	while( i > 0 ){
		i--;
		if( apFmt[i] == 0 || Html5StackIndex(p,apFmt[i]) >= 0 ){
			i++;
			break;
		}
	}
	for( ; i < n ; ++i ){
		xmlNodePtr pNew = Html5CloneFmt(p,apFmt[i]);
		if( pNew == 0 ){
			break;
		}
		Html5Attach(p,pNew);
		Html5Push(p,pNew);
		apFmt[i] = pNew;
	}
}
/* Is `pEl` open with no scope marker between it and the current node? */
static int Html5InScope(html5_parser *p,xmlNodePtr pEl)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		if( apStack[n] == p->pFloor ){
			return 0;
		}
		if( apStack[n] == pEl ){
			return 1;
		}
		if( HTML5_IN(azHtml5Scope,(const char *)apStack[n]->name) ){
			return 0;
		}
	}
	return 0;
}
/*
 * The adoption agency algorithm.  Answers 0 when the name is not on the list
 * at all, which is the caller's cue to treat the end tag as any other.
 *
 * The outer loop is not a formality: one pass moves ONE block out of the
 * formatting element, and a `<b><div><i>x</b>` needs two -- the first to lift
 * the `<div>` out and the second to retire the copy the first left behind.
 */
static int Html5Adoption(html5_parser *p,const char *zName)
{
	xmlNodePtr pTop = Html5Top(p);
	int iOuter;
	if( pTop && Html5Eq((const char *)pTop->name,zName)
	 && Html5FmtIndex(p,pTop) < 0 ){
		Html5Pop(p);
		return 1;
	}
	for( iOuter = 0 ; iOuter < 8 ; ++iOuter ){
		xmlNodePtr *apStack;
		xmlNodePtr pFmt,pFurthest = 0,pAncestor,pNode,pLast,pNew,pChild;
		int iFmtStack,iBookmark,iInner,iNode,i,n;
		pFmt = Html5FmtLast(p,zName);
		if( pFmt == 0 ){
			return 0;
		}
		iFmtStack = Html5StackIndex(p,pFmt);
		if( iFmtStack < 0 ){
			Html5FmtRemove(p,pFmt);
			return 1;
		}
		if( !Html5InScope(p,pFmt) ){
			return 1;
		}
		apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
		n = (int)SySetUsed(&p->sOpen);
		for( i = iFmtStack + 1 ; i < n ; ++i ){
			if( HTML5_IN(azHtml5Special,(const char *)apStack[i]->name) ){
				pFurthest = apStack[i];
				break;
			}
		}
		if( pFurthest == 0 ){
			/* Nothing block-level is caught inside it: just close it. */
			while( (int)SySetUsed(&p->sOpen) > iFmtStack ){
				Html5Pop(p);
			}
			Html5FmtRemove(p,pFmt);
			return 1;
		}
		pAncestor = iFmtStack > 0 ? apStack[iFmtStack - 1] : 0;
		iBookmark = Html5FmtIndex(p,pFmt);
		pLast = pFurthest;
		iNode = Html5StackIndex(p,pFurthest);
		for( iInner = 1 ; ; ++iInner ){
			if( --iNode < 0 ){
				break;
			}
			pNode = ((xmlNodePtr *)SySetBasePtr(&p->sOpen))[iNode];
			if( pNode == pFmt ){
				break;
			}
			if( iInner > 3 ){
				Html5FmtRemove(p,pNode);
			}
			if( Html5FmtIndex(p,pNode) < 0 ){
				Html5SetRemoveAt(&p->sOpen,iNode);
				continue;
			}
			pNew = Html5CloneFmt(p,pNode);
			if( pNew == 0 ){
				break;
			}
			((xmlNodePtr *)SySetBasePtr(&p->sFmt))[Html5FmtIndex(p,pNode)] = pNew;
			((xmlNodePtr *)SySetBasePtr(&p->sOpen))[iNode] = pNew;
			if( pLast == pFurthest ){
				iBookmark = Html5FmtIndex(p,pNew) + 1;
			}
			xmlUnlinkNode(pLast);
			xmlAddChild(pNew,pLast);
			pLast = pNew;
		}
		xmlUnlinkNode(pLast);
		xmlAddChild(pAncestor ? pAncestor : (xmlNodePtr)p->pDoc,pLast);
		pNew = Html5CloneFmt(p,pFmt);
		if( pNew == 0 ){
			return 1;
		}
		pChild = pFurthest->children;
		while( pChild ){
			xmlNodePtr pNext = pChild->next;
			xmlUnlinkNode(pChild);
			xmlAddChild(pNew,pChild);
			pChild = pNext;
		}
		xmlAddChild(pFurthest,pNew);
		i = Html5FmtIndex(p,pFmt);
		if( i >= 0 ){
			Html5SetRemoveAt(&p->sFmt,i);
			if( iBookmark > i ){
				iBookmark--;
			}
		}
		Html5SetInsertAt(&p->sFmt,iBookmark,pNew);
		i = Html5StackIndex(p,pFmt);
		if( i >= 0 ){
			Html5SetRemoveAt(&p->sOpen,i);
		}
		Html5SetInsertAt(&p->sOpen,Html5StackIndex(p,pFurthest) + 1,pNew);
	}
	return 1;
}
/* Does a start tag of this name reconstruct before it is inserted? */
static int Html5Reconstructs(const char *zName)
{
	return !HTML5_IN(azHtml5Special,zName)
		|| HTML5_IN(azHtml5ReconSpecial,zName);
}
/*
 * The spec's `any other end tag`, which is where a formatting name lands when
 * the list does not hold it: walk out from the current node, close the first
 * element of that name, and STOP at the first special one -- a `</b>` spelled
 * inside a `<td>` whose `<b>` is outside it closes nothing at all.
 */
static void Html5EndTagOther(html5_parser *p,const char *zName)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		if( apStack[n] == p->pFloor ){
			return;
		}
		if( Html5Eq((const char *)apStack[n]->name,zName) ){
			while( (int)SySetUsed(&p->sOpen) > n ){
				Html5Pop(p);
			}
			return;
		}
		if( HTML5_IN(azHtml5Special,(const char *)apStack[n]->name) ){
			return;
		}
	}
}
/*
 * Is an element of this name open, with no scope marker above it?  `bButton`
 * asks the spec's BUTTON scope instead, which is the same walk with `<button>`
 * added to what stops it.  Only the `<p>` questions ask that one, and the two
 * answers differ in exactly one shape: a `<p>` with a `<button>` open inside
 * it is out of reach, so `<p><button><div>` leaves the div in the button
 * rather than closing the paragraph, and a `</p>` there closes nothing and
 * mints instead.
 */
static int Html5NameInScopeEx(html5_parser *p,const char *zName,int bButton)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		const char *zOpen = (const char *)apStack[n]->name;
		if( apStack[n] == p->pFloor ){
			return 0;
		}
		if( Html5Eq(zOpen,zName) ){
			return 1;
		}
		if( HTML5_IN(azHtml5Scope,zOpen)
		 || (bButton && Html5Eq(zOpen,"button")) ){
			return 0;
		}
	}
	return 0;
}
/*
 * Is a table open for a `<table>` start tag to close? That is the table
 * modes' rule, run while the select php's parser fosters out of a table is the
 * current node -- the mode is still the table's -- so the select does not hide
 * the table; a cell, a caption or a template still does (their content runs
 * the body rules, where a table nests).
 */
static int Html5TableToClose(html5_parser *p)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		const char *zOpen = (const char *)apStack[n]->name;
		if( apStack[n] == p->pFloor ){
			return 0;
		}
		if( Html5Eq(zOpen,"table") ){
			return 1;
		}
		if( HTML5_IN(azHtml5Scope,zOpen) && !Html5Eq(zOpen,"select") ){
			return 0;
		}
	}
	return 0;
}
static int Html5NameInScope(html5_parser *p,const char *zName)
{
	return Html5NameInScopeEx(p,zName,FALSE);
}
/* The current start tag's value for `zName`, or a NULL when it has none. */
static const char * Html5TokAttr(html5_parser *p,const char *zName)
{
	html5_attr *aAttr = (html5_attr *)SySetBasePtr(&p->sAttr);
	const char *zBuf = (const char *)SyBlobData(&p->sAttrBuf);
	sxu32 i,n = SySetUsed(&p->sAttr);
	for( i = 0 ; i < n ; ++i ){
		if( Html5Eq(zBuf + aAttr[i].nNameOfs,zName) ){
			return zBuf + aAttr[i].nValOfs;
		}
	}
	return 0;
}
/*
 * Does a table's own insertion mode handle this start tag, so that it stays
 * inside the table?  `<input>` is the one answered by an attribute: a hidden
 * one is table furniture, any other is content and leaves.
 */
static int Html5TableOwns(html5_parser *p,const char *zName)
{
	if( Html5Eq(zName,"input") ){
		const char *zType = Html5TokAttr(p,"type");
		return zType && Html5Eq(zType,"hidden");
	}
	return Html5Eq(zName,"form") || HTML5_IN(azHtml5TableOwn,zName);
}
/* Insert the current start tag, pushing it unless it takes no children. */
static xmlNodePtr Html5InsertStart(html5_parser *p)
{
	const char *zName = Html5TokName(p);
	xmlNodePtr pEl = Html5NewElem(p,zName);
	if( pEl == 0 ){
		return 0;
	}
	Html5AddAttrs(p,pEl);
	if( HTML5_IN(azHtml5Void,zName) ){
		return pEl;
	}
	Html5Push(p,pEl);
	if( HTML5_IN(azHtml5Rcdata,zName) ){
		p->iText = HTML5_TEXT_RCDATA;
	}else if( HTML5_IN(azHtml5Raw,zName) ){
		p->iText = HTML5_TEXT_RAW;
	}else if( Html5Eq(zName,"plaintext") ){
		p->iText = HTML5_TEXT_PLAIN;
	}
	return pEl;
}
/*
 * A `<template>` is the one element whose content is parsed in a mode of its
 * own.  Every mode that can meet the start tag hands it here: the element is
 * inserted where the current mode would put it, the mode that was running is
 * PARKED, and the parser switches to `in template` until the matching end tag
 * hands the parked mode back.  Templates nest, so the parked modes are a
 * stack rather than one slot -- without it a `<template>` written in the head
 * fell through `in head`'s "anything else", which pops and re-runs the token
 * in `after head`, minting a second `<body>` INSIDE the head to hold content
 * that belongs in the template.
 */
static void Html5TemplateStart(html5_parser *p)
{
	int iSave = p->iMode;
	Html5InsertStart(p);
	Html5FmtMarker(p);
	p->bFramesetOk = 0;
	SySetPut(&p->sTmpl,(const void *)&iSave);
	p->iMode = HTML5_M_IN_TEMPLATE;
}
/*
 * The matching end tag, and the only way out short of the end of the document.
 * An end tag with no template open is dropped where a bare `Html5EndTag` would
 * have popped whatever else was open -- `</template>` written in a head with no
 * template closed the HEAD and sent the rest of it into the body.
 */
static void Html5TemplateEnd(html5_parser *p)
{
	int *aMode;
	sxu32 n;
	if( Html5OpenDepth(p,"template") < 0 ){
		return;
	}
	Html5PopTo(p,"template");
	Html5FmtClearToMarker(p);
	n = SySetUsed(&p->sTmpl);
	aMode = (int *)SySetBasePtr(&p->sTmpl);
	if( n > 0 ){
		p->iMode = aMode[n - 1];
		SySetPop(&p->sTmpl);
	}else{
		p->iMode = HTML5_M_IN_BODY;
	}
}
static void Html5InsertText(html5_parser *p)
{
	sxu32 n = SyBlobLength(&p->sBuf);
	if( n < 1 ){
		return;
	}
	/*
	 * Html5Attach merges a text node into a preceding text sibling on BOTH of
	 * its paths, which is exactly the spec's rule, so the tree never carries
	 * two adjacent ones.
	 */
	{
		xmlNodePtr pText = xmlNewDocTextLen(p->pDoc,
			(const xmlChar *)SyBlobData(&p->sBuf),(int)n);
		/* Text the table modes take is lexbor's PENDING table text, inserted
		 * when the NEXT token arrives and stamped with that token's line --
		 * which is where this token ended, the `<` the tokenizer stopped at. */
		Html5SetLine(pText,Html5InTableCtx(p) ? p->iLine : p->iNodeLine);
		Html5Attach(p,pText);
	}
}
/*
 * The frameset modes keep the whitespace of a character run and drop the rest
 * of it, so a run that is a mixture is inserted with its other bytes removed
 * rather than kept whole or dropped whole.
 */
static void Html5InsertSpaceOnly(html5_parser *p)
{
	const unsigned char *z = (const unsigned char *)SyBlobData(&p->sBuf);
	sxu32 i,n = SyBlobLength(&p->sBuf),nKeep = 0;
	unsigned char *zKeep = (unsigned char *)SyBlobData(&p->sBuf);
	for( i = 0 ; i < n ; ++i ){
		if( Html5IsSpace(z[i]) ){
			zKeep[nKeep++] = z[i];
		}
	}
	p->sBuf.nByte = nKeep;
	Html5InsertText(p);
}
static int Html5TextIsSpace(html5_parser *p)
{
	const unsigned char *z = (const unsigned char *)SyBlobData(&p->sBuf);
	sxu32 i,n = SyBlobLength(&p->sBuf);
	for( i = 0 ; i < n ; ++i ){
		if( !Html5IsSpace(z[i]) ){
			return 0;
		}
	}
	return 1;
}
/* The same question a mode that DROPS whitespace asks -- a form feed is not. */
static int Html5TextIsIgnSpace(html5_parser *p)
{
	const unsigned char *z = (const unsigned char *)SyBlobData(&p->sBuf);
	sxu32 i,n = SyBlobLength(&p->sBuf);
	for( i = 0 ; i < n ; ++i ){
		if( !Html5IsIgnSpace(z[i]) ){
			return 0;
		}
	}
	return 1;
}
/* Drop the leading whitespace of a text token, keeping the rest. */
static void Html5TrimLeadingSpace(html5_parser *p)
{
	unsigned char *z = (unsigned char *)SyBlobData(&p->sBuf);
	sxu32 i = 0,n = SyBlobLength(&p->sBuf);
	if( n < 1 ){
		return;
	}
	while( i < n && Html5IsIgnSpace(z[i]) ){
		i++;
	}
	if( i > 0 ){
		sxu32 j;
		for( j = 0 ; j < n - i ; ++j ){
			z[j] = z[j + i];
		}
		p->sBuf.nByte = n - i;
	}
}
/*
 * The head modes KEEP that whitespace rather than dropping it: the leading run
 * is inserted where a run of nothing but whitespace would have gone, and only
 * the rest is handed to the mode this token is about to walk into.  `before
 * html` and `before head` ignore it instead, so they still trim without
 * inserting -- which is why this is a second helper and not a flag on the
 * first.
 */
static void Html5SplitLeadingSpace(html5_parser *p)
{
	const unsigned char *z = (const unsigned char *)SyBlobData(&p->sBuf);
	sxu32 i = 0,n = SyBlobLength(&p->sBuf);
	while( i < n && Html5IsIgnSpace(z[i]) ){
		i++;
	}
	if( i > 0 ){
		p->sBuf.nByte = i;
		Html5InsertText(p);
		p->sBuf.nByte = n;
	}
	Html5TrimLeadingSpace(p);
}
static void Html5InsertComment(html5_parser *p,xmlNodePtr pParent)
{
	xmlNodePtr pC;
	SyBlobNullAppend(&p->sBuf);
	pC = xmlNewDocComment(p->pDoc,(const xmlChar *)SyBlobData(&p->sBuf));
	if( pC ){
		Html5SetLine(pC,p->iNodeLine);
		xmlAddChild(pParent,pC);
	}
}
/* ------------------------------------------------------------------ *
 * Foreign content: the SVG and MathML subtrees
 * ------------------------------------------------------------------ */

/*
 * Inside a `<svg>` or a `<math>` the tokenizer still lowercases every name it
 * reads, because it has no idea what tree it is feeding.  These two tables are
 * the spec's repair: the SVG names whose real spelling is mixed-case, and the
 * SVG attributes likewise.  A name that is in neither keeps the lowercased
 * spelling -- an unknown `<unknownThing>` is an `unknownthing` there too.
 */
typedef struct html5_fix html5_fix;
struct html5_fix { const char *zLow; const char *zFix; };
static const html5_fix aHtml5SvgTag[] = {
	{"altglyph","altGlyph"},{"altglyphdef","altGlyphDef"},
	{"altglyphitem","altGlyphItem"},{"animatecolor","animateColor"},
	{"animatemotion","animateMotion"},{"animatetransform","animateTransform"},
	{"clippath","clipPath"},{"feblend","feBlend"},
	{"fecolormatrix","feColorMatrix"},
	{"fecomponenttransfer","feComponentTransfer"},
	{"fecomposite","feComposite"},{"feconvolvematrix","feConvolveMatrix"},
	{"fediffuselighting","feDiffuseLighting"},
	{"fedisplacementmap","feDisplacementMap"},
	{"fedistantlight","feDistantLight"},{"fedropshadow","feDropShadow"},
	{"feflood","feFlood"},{"fefunca","feFuncA"},{"fefuncb","feFuncB"},
	{"fefuncg","feFuncG"},{"fefuncr","feFuncR"},
	{"fegaussianblur","feGaussianBlur"},{"feimage","feImage"},
	{"femerge","feMerge"},{"femergenode","feMergeNode"},
	{"femorphology","feMorphology"},{"feoffset","feOffset"},
	{"fepointlight","fePointLight"},
	{"fespecularlighting","feSpecularLighting"},
	{"fespotlight","feSpotLight"},{"fetile","feTile"},
	{"feturbulence","feTurbulence"},{"foreignobject","foreignObject"},
	{"glyphref","glyphRef"},{"lineargradient","linearGradient"},
	{"radialgradient","radialGradient"},{"textpath","textPath"}
};
static const html5_fix aHtml5SvgAttr[] = {
	{"attributename","attributeName"},{"attributetype","attributeType"},
	{"basefrequency","baseFrequency"},{"baseprofile","baseProfile"},
	{"calcmode","calcMode"},{"clippathunits","clipPathUnits"},
	{"diffuseconstant","diffuseConstant"},{"edgemode","edgeMode"},
	{"filterunits","filterUnits"},{"glyphref","glyphRef"},
	{"gradienttransform","gradientTransform"},{"gradientunits","gradientUnits"},
	{"kernelmatrix","kernelMatrix"},{"kernelunitlength","kernelUnitLength"},
	{"keypoints","keyPoints"},{"keysplines","keySplines"},
	{"keytimes","keyTimes"},{"lengthadjust","lengthAdjust"},
	{"limitingconeangle","limitingConeAngle"},{"markerheight","markerHeight"},
	{"markerunits","markerUnits"},{"markerwidth","markerWidth"},
	{"maskcontentunits","maskContentUnits"},{"maskunits","maskUnits"},
	{"numoctaves","numOctaves"},{"pathlength","pathLength"},
	{"patterncontentunits","patternContentUnits"},
	{"patterntransform","patternTransform"},{"patternunits","patternUnits"},
	{"pointsatx","pointsAtX"},{"pointsaty","pointsAtY"},
	{"pointsatz","pointsAtZ"},{"preservealpha","preserveAlpha"},
	{"preserveaspectratio","preserveAspectRatio"},
	{"primitiveunits","primitiveUnits"},{"refx","refX"},{"refy","refY"},
	{"repeatcount","repeatCount"},{"repeatdur","repeatDur"},
	{"requiredextensions","requiredExtensions"},
	{"requiredfeatures","requiredFeatures"},
	{"specularconstant","specularConstant"},
	{"specularexponent","specularExponent"},{"spreadmethod","spreadMethod"},
	{"startoffset","startOffset"},{"stddeviation","stdDeviation"},
	{"stitchtiles","stitchTiles"},{"surfacescale","surfaceScale"},
	{"systemlanguage","systemLanguage"},{"tablevalues","tableValues"},
	{"targetx","targetX"},{"targety","targetY"},{"textlength","textLength"},
	{"viewbox","viewBox"},{"viewtarget","viewTarget"},
	{"xchannelselector","xChannelSelector"},
	{"ychannelselector","yChannelSelector"},{"zoomandpan","zoomAndPan"}
};
/*
 * The HTML start tags that give up on the foreign subtree entirely: they are
 * so much more likely to be a page that forgot to close its `<svg>` than SVG
 * content that the spec pops back out to HTML and reprocesses the tag there.
 * `<font>` joins them only when it carries one of the three attributes that
 * make it the HTML one.
 */
static const char * const azHtml5Breakout[] = {
	"b","big","blockquote","body","br","center","code","dd","div","dl","dt",
	"em","embed","h1","h2","h3","h4","h5","h6","head","hr","i","img","li",
	"listing","menu","meta","nobr","ol","p","pre","ruby","s","small","span",
	"strong","strike","sub","sup","table","tt","u","ul","var"
};
/* The local names of the attributes that carry a namespace of their own. */
static const char * const azHtml5Xlink[] = {
	"actuate","arcrole","href","role","show","title","type"
};
static const char * const azHtml5Xml[] = { "lang","space" };

static int Html5LowerEq(const char *zLeft,const char *zRight)
{
	while( *zLeft != 0 && Html5Lower(*zLeft) == Html5Lower(*zRight) ){
		zLeft++;
		zRight++;
	}
	return *zLeft == 0 && *zRight == 0;
}
/* The namespace an open element is in.  Everything that is not one of the two
 * foreign ones -- the HTML namespace, no namespace at all -- answers HTML, and
 * that is what every rule below tests for. */
static int Html5NsKind(xmlNodePtr pEl)
{
	const char *zHref;
	if( pEl == 0 || pEl->ns == 0 || pEl->ns->href == 0 ){
		return HTML5_NSK_HTML;
	}
	zHref = (const char *)pEl->ns->href;
	if( Html5Eq(zHref,HTML5_SVG_NS) ){
		return HTML5_NSK_SVG;
	}
	if( Html5Eq(zHref,HTML5_MATH_NS) ){
		return HTML5_NSK_MATH;
	}
	return HTML5_NSK_HTML;
}
static const char * Html5NsHrefOf(int iKind)
{
	if( iKind == HTML5_NSK_SVG ){
		return HTML5_SVG_NS;
	}
	return iKind == HTML5_NSK_MATH ? HTML5_MATH_NS : 0;
}
/* A MathML `<annotation-xml>` whose `encoding` names an HTML flavour, and the
 * three SVG elements that hold HTML outright: inside one of these the HTML
 * rules run again, so a `<b>` under a `<foreignObject>` is an HTML `<b>`. */
static int Html5IsHtmlIp(xmlNodePtr pEl)
{
	int iKind = Html5NsKind(pEl);
	const char *zName;
	if( iKind == HTML5_NSK_HTML ){
		return 0;
	}
	zName = (const char *)pEl->name;
	if( iKind == HTML5_NSK_SVG ){
		return Html5Eq(zName,"foreignObject") || Html5Eq(zName,"desc")
			|| Html5Eq(zName,"title");
	}
	if( Html5Eq(zName,"annotation-xml") ){
		xmlChar *zEnc = xmlGetNoNsProp(pEl,(const xmlChar *)"encoding");
		int bHit = zEnc && (Html5LowerEq((const char *)zEnc,"text/html")
			|| Html5LowerEq((const char *)zEnc,"application/xhtml+xml"));
		if( zEnc ){
			xmlFree(zEnc);
		}
		return bHit;
	}
	return 0;
}
/* The five MathML token elements: HTML rules for everything but the two tags
 * that are genuinely MathML's own. */
static int Html5IsMathIp(xmlNodePtr pEl)
{
	const char *zName = pEl ? (const char *)pEl->name : "";
	return Html5NsKind(pEl) == HTML5_NSK_MATH
		&& (Html5Eq(zName,"mi") || Html5Eq(zName,"mo") || Html5Eq(zName,"mn")
		 || Html5Eq(zName,"ms") || Html5Eq(zName,"mtext"));
}
static const char * Html5TableFix(const char *zName,const html5_fix *aTab,int nTab)
{
	int i;
	for( i = 0 ; i < nTab ; ++i ){
		if( Html5Eq(aTab[i].zLow,zName) ){
			return aTab[i].zFix;
		}
	}
	return zName;
}
/*
 * The attributes of a foreign start tag.  Three things happen to a name that
 * do not happen in HTML: the SVG table restores its case, `definitionurl`
 * becomes MathML's `definitionURL`, and the handful of `xlink:`/`xml:` names
 * move into a real namespace instead of staying a name with a colon in it.
 * Anything else -- `foo:bar` included -- is stored verbatim.
 */
/* A declaration the source SPELLS sits where it was spelled: the HTML parser
 * keeps attribute order, so it goes after the last attribute stored so far
 * (the map anchor the DOM keeps in the spare field; none is the head), and to
 * the END of the element's declaration list, so that two spelt after the same
 * attribute keep their source order too. */
static void Html5SpellDecl(xmlNodePtr pEl,xmlNsPtr pNs)
{
	xmlAttrPtr pLast = pEl->properties;
	xmlNsPtr *ppNs;
	if( pNs == 0 ){
		return;
	}
	while( pLast && pLast->next ){
		pLast = pLast->next;
	}
	pNs->_private = (void *)pLast;
	for( ppNs = &pEl->nsDef ; *ppNs ; ppNs = &(*ppNs)->next ){
		if( *ppNs == pNs ){
			*ppNs = pNs->next;
			break;
		}
	}
	for( ppNs = &pEl->nsDef ; *ppNs ; ppNs = &(*ppNs)->next ){}
	*ppNs = pNs;
	pNs->next = 0;
}
static void Html5AddAttrsForeign(html5_parser *p,xmlNodePtr pEl,int iKind)
{
	html5_attr *aAttr = (html5_attr *)SySetBasePtr(&p->sAttr);
	const char *zBuf = (const char *)SyBlobData(&p->sAttrBuf);
	sxu32 i,n = SySetUsed(&p->sAttr);
	for( i = 0 ; i < n ; ++i ){
		const char *zName = zBuf + aAttr[i].nNameOfs;
		const char *zVal = zBuf + aAttr[i].nValOfs;
		const char *zLocal = 0;
		const char *zHref = 0;
		const char *zPfx = 0;
		if( zName[0] == 0 ){
			continue;
		}
		if( xmlStrEqual((const xmlChar *)zName,(const xmlChar *)"xmlns") || xmlStrEqual((const xmlChar *)zName,(const xmlChar *)"xmlns:xlink") ){
			/* The table's last two rows put these in the xmlns namespace: a
			 * DECLARATION the source spells. One that names the binding the
			 * element already has (the minted default, or an xlink one) is that
			 * binding, now spelled; a fresh one is declared here. Anything
			 * else stays the plain attribute it was. */
			const char *zDeclPfx = zName[5] ? "xlink" : 0;
			xmlNsPtr pNs;
			for( pNs = pEl->nsDef ; pNs ; pNs = pNs->next ){
				if( (zDeclPfx == 0) ? pNs->prefix == 0
				 : (pNs->prefix && xmlStrEqual(pNs->prefix,(const xmlChar *)zDeclPfx)) ){
					break;
				}
			}
			if( pNs && pNs->href && xmlStrEqual(pNs->href,(const xmlChar *)zVal) ){
				/* spelled after all -- and where the source spelled it */
				Html5SpellDecl(pEl,pNs);
				continue;
			}
			if( pNs == 0 && zDeclPfx != 0 && xmlStrEqual((const xmlChar *)zVal,(const xmlChar *)HTML5_XLINK_NS) ){
				Html5SpellDecl(pEl,xmlNewNs(pEl,(const xmlChar *)zVal,(const xmlChar *)zDeclPfx));
				continue;
			}
			/* ...and one naming ANOTHER URI is still the table's: an
			 * attribute in the xmlns namespace (`xmlns:xlink` is prefix
			 * xmlns, local xlink; `xmlns` is local xmlns), which no element
			 * declaration can stand for beside the binding it contradicts. */
			{
				const char *zXLocal = zDeclPfx ? "xlink" : "xmlns";
				xmlAttrPtr pAttr;
				if( xmlHasNsProp(pEl,(const xmlChar *)zXLocal,(const xmlChar *)HTML5_XMLNS_NS) ){
					continue;
				}
				pAttr = xmlNewNsProp(pEl,0,(const xmlChar *)zXLocal,(const xmlChar *)zVal);
				if( pAttr ){
					xmlNsPtr pXNs = PH7_DomNsForParsedAttr((xmlNodePtr)pAttr,HTML5_XMLNS_NS,
						zDeclPfx ? "xmlns" : 0);
					if( pXNs ){
						pAttr->ns = pXNs;
					}
				}
				continue;
			}
		}
		if( SyStrncmp(zName,"xlink:",sizeof("xlink:")-1) == 0
		 && HTML5_IN(azHtml5Xlink,zName + sizeof("xlink:") - 1) ){
			zLocal = zName + sizeof("xlink:") - 1;
			zHref = HTML5_XLINK_NS;
			zPfx = "xlink";
		}else if( SyStrncmp(zName,"xml:",sizeof("xml:")-1) == 0
		 && HTML5_IN(azHtml5Xml,zName + sizeof("xml:") - 1) ){
			zLocal = zName + sizeof("xml:") - 1;
			zHref = HTML5_XML_NS;
			zPfx = "xml";
		}else if( iKind == HTML5_NSK_SVG ){
			zLocal = Html5TableFix(zName,aHtml5SvgAttr,
				(int)SX_ARRAYSIZE(aHtml5SvgAttr));
		}else if( Html5Eq(zName,"definitionurl") ){
			zLocal = "definitionURL";
		}else{
			zLocal = zName;
		}
		if( zHref ){
			xmlNsPtr pNs = Html5NsGet(p,pEl,zHref,zPfx);
			if( xmlHasNsProp(pEl,(const xmlChar *)zLocal,(const xmlChar *)zHref) ){
				continue;
			}
			xmlNewNsProp(pEl,pNs,(const xmlChar *)zLocal,(const xmlChar *)zVal);
			continue;
		}
		if( xmlHasProp(pEl,(const xmlChar *)zLocal) ){
			continue;
		}
		xmlNewProp(pEl,(const xmlChar *)zLocal,(const xmlChar *)zVal);
	}
}
/*
 * A foreign start tag.  There is no void-element list here and no armed text
 * flavour: the ONLY thing that closes an element without an end tag is the
 * `/>` the source wrote, which HTML ignores and foreign content honours.
 */
static xmlNodePtr Html5InsertForeign(html5_parser *p,int iKind)
{
	const char *zName = Html5TokName(p);
	xmlNodePtr pEl;
	if( iKind == HTML5_NSK_SVG ){
		zName = Html5TableFix(zName,aHtml5SvgTag,(int)SX_ARRAYSIZE(aHtml5SvgTag));
	}
	pEl = Html5NewElemNs(p,zName,Html5NsHrefOf(iKind));
	if( pEl == 0 ){
		return 0;
	}
	Html5AddAttrsForeign(p,pEl,iKind);
	if( !p->bSelfClose ){
		Html5Push(p,pEl);
	}
	return pEl;
}
/* Does THIS token go through the foreign rules?  The question is asked of the
 * current node for every token, which is what lets one `<b>` inside a
 * `<foreignObject>` be HTML while its `<circle>` sibling is not. */
static int Html5UseForeign(html5_parser *p)
{
	xmlNodePtr pCur = Html5Top(p);
	const char *zTok = Html5TokName(p);
	if( pCur == 0 || p->iTok == HTML5_TOK_EOF
	 || Html5NsKind(pCur) == HTML5_NSK_HTML ){
		return 0;
	}
	if( Html5IsMathIp(pCur) ){
		if( p->iTok == HTML5_TOK_TEXT ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && !Html5Eq(zTok,"mglyph")
		 && !Html5Eq(zTok,"malignmark") ){
			return 0;
		}
	}
	if( Html5NsKind(pCur) == HTML5_NSK_MATH
	 && Html5Eq((const char *)pCur->name,"annotation-xml")
	 && p->iTok == HTML5_TOK_START && Html5Eq(zTok,"svg") ){
		return 0;
	}
	if( Html5IsHtmlIp(pCur)
	 && (p->iTok == HTML5_TOK_START || p->iTok == HTML5_TOK_TEXT) ){
		return 0;
	}
	return 1;
}
/* Is this the HTML tag that gives up on the subtree? */
static int Html5IsBreakout(html5_parser *p,const char *zName)
{
	if( HTML5_IN(azHtml5Breakout,zName) ){
		return 1;
	}
	if( Html5Eq(zName,"font") ){
		html5_attr *aAttr = (html5_attr *)SySetBasePtr(&p->sAttr);
		const char *zBuf = (const char *)SyBlobData(&p->sAttrBuf);
		sxu32 i,n = SySetUsed(&p->sAttr);
		for( i = 0 ; i < n ; ++i ){
			const char *zAt = zBuf + aAttr[i].nNameOfs;
			if( Html5Eq(zAt,"color") || Html5Eq(zAt,"face")
			 || Html5Eq(zAt,"size") ){
				return 1;
			}
		}
	}
	return 0;
}
/*
 * The foreign tree constructor.  Answers 1 when the token has to be handed
 * back to the HTML rules -- which is how both ways out of a foreign subtree
 * work: a breakout tag pops to the nearest HTML element and reprocesses, and
 * an end tag that matches nothing foreign walks down to an HTML element and
 * lets that element's own rules answer it.
 */
/*
 * A data-state text token's NULs, which the tokenizer keeps: HTML content
 * ignores each one, and foreign content takes U+FFFD instead. Both report the
 * `null-character` tree error over the token's span -- table text twice, as
 * lexbor's two table-text checks each do; the frameset modes say nothing --
 * but only for a token that ended at a `<`: lexbor's end-of-input
 * text path loses the count. Answers 1 when nothing of the token is left.
 */
static int Html5NulText(html5_parser *p,int bForeign)
{
	const char *z = (const char *)SyBlobData(&p->sBuf);
	sxu32 i,n = SyBlobLength(&p->sBuf);
	SyBlob sOut;
	if( p->iTok != HTML5_TOK_TEXT || p->bTextTok ){
		return 0;
	}
	for( i = 0 ; i < n && z[i] != 0 ; ++i ){
	}
	if( i >= n ){
		return 0;
	}
	SyBlobInit(&sOut,p->pAlloc);
	for( i = 0 ; i < n ; ++i ){
		if( z[i] != 0 ){
			SyBlobAppend(&sOut,&z[i],1);
		}else if( bForeign ){
			SyBlobAppend(&sOut,"\xEF\xBF\xBD",3);
		}
	}
	if( p->bTxtLt ){
		if( bForeign ){
			Html5Err(p,"tree","null-character",p->iTxtLine,p->iTxtCol,p->iTxtCol2);
		}else if( p->iMode != HTML5_M_IN_FRAMESET
		 && p->iMode != HTML5_M_AFTER_FRAMESET && p->iMode != HTML5_M_AFTER_AFTER_FRAMESET ){
			Html5Err(p,"tree","null-character",p->iTxtLine,p->iTxtCol,p->iTxtCol2);
			if( Html5InTableCtx(p) ){
				Html5Err(p,"tree","null-character",p->iTxtLine,p->iTxtCol,p->iTxtCol2);
			}
		}
	}
	SyBlobReset(&p->sBuf);
	SyBlobAppend(&p->sBuf,SyBlobData(&sOut),SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return SyBlobLength(&p->sBuf) == 0;
}
static int Html5ForeignDispatch(html5_parser *p)
{
	const char *zName = Html5TokName(p);
	switch( p->iTok ){
	case HTML5_TOK_TEXT:
		Html5NulText(p,TRUE);
		Html5InsertText(p);
		return 0;
	case HTML5_TOK_COMMENT:
		Html5InsertComment(p,Html5Target(p));
		return 0;
	case HTML5_TOK_START:
		if( Html5IsBreakout(p,zName) ){
			while( Html5Top(p) && Html5Top(p) != p->pFloor
			 && Html5NsKind(Html5Top(p)) != HTML5_NSK_HTML
			 && !Html5IsHtmlIp(Html5Top(p)) && !Html5IsMathIp(Html5Top(p)) ){
				Html5Pop(p);
			}
			if( Html5Top(p) && Html5Top(p) == p->pFloor ){
				/* The spec's current node is the root here, an HTML element:
				 * the token goes to the HTML rules, past the context. */
				p->bHtmlRules = 1;
			}
			return 1;
		}
		Html5InsertForeign(p,Html5NsKind(Html5Top(p)));
		return 0;
	case HTML5_TOK_END: {
		xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
		int i = (int)SySetUsed(&p->sOpen) - 1;
		/* The comparison is case-INSENSITIVE, because the stack holds the
		 * repaired spelling and the token holds the lowercased one: `</G>`
		 * and `</clippath>` both close what they name. */
		for( ; i >= 0 ; --i ){
			if( apStack[i] == p->pFloor ){
				p->bHtmlRules = 1;
				return 1;
			}
			if( Html5LowerEq((const char *)apStack[i]->name,zName) ){
				while( (int)SySetUsed(&p->sOpen) > i ){
					Html5Pop(p);
				}
				return 0;
			}
			if( Html5NsKind(apStack[i]) == HTML5_NSK_HTML ){
				p->bHtmlRules = 1;
				return 1;
			}
		}
		return 0;
	}
	default:
		break;
	}
	return 0;
}
/*
 * A list item's own start tag closes the one it is a sibling of -- which, with
 * a formatting element left open inside that one, is no longer the innermost
 * open element.  The walk is the spec's: out from the current node, closing
 * the first `zOne`/`zTwo` it reaches, and stopping at a special element that
 * is not one of the three a list item is allowed to sit inside.
 */
static void Html5CloseListItem(html5_parser *p,const char *zOne,const char *zTwo)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		const char *zTop = (const char *)apStack[n]->name;
		if( apStack[n] == p->pFloor ){
			return;
		}
		if( Html5Eq(zTop,zOne) || Html5Eq(zTop,zTwo) ){
			while( (int)SySetUsed(&p->sOpen) > n ){
				Html5Pop(p);
			}
			return;
		}
		if( HTML5_IN(azHtml5Special,zTop) && !Html5Eq(zTop,"address")
		 && !Html5Eq(zTop,"div") && !Html5Eq(zTop,"p") ){
			return;
		}
	}
}
/*
 * The two start tags a select answers for itself. A `<select>` with one in
 * scope closes it and is dropped; an `<input>` closes it and is inserted
 * beside it. In a fragment parsed for a select both are dropped. Answers 1
 * when the token is spent.
 */
static int Html5SelectImplied(html5_parser *p,const char *zName)
{
	int bSelect = Html5Eq(zName,"select");
	if( !bSelect && !Html5Eq(zName,"input") ){
		return 0;
	}
	if( p->pFloor && Html5NsKind(p->pFloor) == HTML5_NSK_HTML
	 && Html5Eq((const char *)p->pFloor->name,"select") ){
		return 1;
	}
	if( Html5NameInScope(p,"select") ){
		Html5PopTo(p,"select");
		return bSelect;
	}
	return 0;
}
/* Generate the implied end tags, all of them or all but one. */
static void Html5GenImplied(html5_parser *p,const char *zExcept)
{
	while( Html5Top(p) && Html5Top(p) != p->pFloor
	 && HTML5_IN(azHtml5ImpliedEnd,(const char *)Html5Top(p)->name)
	 && !(zExcept && Html5Eq((const char *)Html5Top(p)->name,zExcept)) ){
		Html5Pop(p);
	}
}
/* The `in body` start-tag rules that are about what is ALREADY open. A
 * `<select>`'s content is parsed by these same rules -- php's parser follows
 * the 2025 spec, which has no select insertion mode -- with the few select
 * questions below. */
static void Html5BodyImplied(html5_parser *p,const char *zName)
{
	/*
	 * The `<p>` being closed need not be the innermost open element: a
	 * formatting element left open inside it sits above it now, and the spec
	 * closes the p under it rather than giving up.
	 */
	if( HTML5_IN(azHtml5ClosesP,zName)
	 && !(p->bQuirks && Html5Eq(zName,"table"))
	 && Html5NameInScopeEx(p,"p",TRUE) ){
		Html5PopTo(p,"p");
	}
	/* A button does not nest in a button: one already in scope is closed,
	 * with whatever is still open inside it -- inside a select too, where
	 * php's parser takes buttons as content. */
	if( Html5Eq(zName,"button") && Html5NameInScope(p,"button") ){
		Html5PopTo(p,"button");
	}
	if( Html5Eq(zName,"li") ){
		Html5CloseListItem(p,"li","li");
	}
	if( (Html5Eq(zName,"dd") || Html5Eq(zName,"dt")) ){
		Html5CloseListItem(p,"dd","dt");
	}
	if( Html5Eq(zName,"option") || Html5Eq(zName,"optgroup") ){
		/* With a select in scope the open option (an optgroup too, for an
		 * optgroup) is closed by the implied end tags; elsewhere only an
		 * option that is the current node is. */
		if( Html5NameInScope(p,"select") ){
			Html5GenImplied(p,Html5Eq(zName,"option") ? "optgroup" : 0);
		}else if( Html5Top(p) && Html5Eq((const char *)Html5Top(p)->name,"option") ){
			Html5Pop(p);
		}
	}
	if( Html5Eq(zName,"hr") && Html5NameInScope(p,"select") ){
		Html5GenImplied(p,0);
	}
	if( zName[0] == 'h' && zName[1] >= '1' && zName[1] <= '6'
	 && zName[2] == 0 ){
		xmlNodePtr pTop = Html5Top(p);
		if( pTop && pTop->name[0] == 'h' && pTop->name[1] >= '1'
		 && pTop->name[1] <= '6' && pTop->name[2] == 0 ){
			Html5Pop(p);
		}
	}
}
/*
 * The table implications, which is all the four table insertion modes decide.
 * A `<tr>` needs a row-group above it and a `<td>` needs a row; the stack says
 * which of them the source already spelled.
 */
static void Html5TableImplied(html5_parser *p,const char *zName)
{
	int bCell = Html5Eq(zName,"td") || Html5Eq(zName,"th");
	int bRow = Html5Eq(zName,"tr");
	int bGroup = Html5Eq(zName,"tbody") || Html5Eq(zName,"thead")
		|| Html5Eq(zName,"tfoot");
	{
		/*
		 * The stack is cleared back to a `table`, a `template` or the root, so
		 * a template written between the tag and the table under it IS the
		 * context: the row belongs to the template, no row group is implied
		 * for it, and the table below never sees it.
		 */
		xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
		sxu32 n = SySetUsed(&p->sOpen);
		int bTable = 0;
		while( n-- > 0 ){
			if( Html5Eq((const char *)apStack[n]->name,"template") ){
				return;
			}
			if( Html5Eq((const char *)apStack[n]->name,"table") ){
				bTable = 1;
				break;
			}
			if( apStack[n] == p->pFloor ){
				bTable = Html5NsKind(p->pFloor) == HTML5_NSK_HTML
					&& Html5FloorIsTable((const char *)p->pFloor->name);
				break;
			}
		}
		if( !bTable ){
			return;
		}
	}
	if( Html5Eq(zName,"col") ){
		/* A `<col>` needs a column group the way a `<td>` needs a row. */
		if( Html5Top(p) && Html5Eq((const char *)Html5Top(p)->name,"colgroup") ){
			return;
		}
		while( Html5Top(p) && Html5Top(p) != p->pFloor
		 && !Html5Eq((const char *)Html5Top(p)->name,"table") ){
			Html5Pop(p);
		}
		if( Html5Top(p) && Html5Eq((const char *)Html5Top(p)->name,"table") ){
			xmlNodePtr pGrp = Html5NewElem(p,"colgroup");
			if( pGrp ){
				Html5Push(p,pGrp);
			}
		}
		return;
	}
	if( bGroup || Html5Eq(zName,"caption") || Html5Eq(zName,"colgroup") ){
		while( Html5Top(p) && Html5Top(p) != p->pFloor
		 && !Html5Eq((const char *)Html5Top(p)->name,"table") ){
			Html5Pop(p);
		}
		return;
	}
	if( bRow || bCell ){
		/*
		 * `Clear the stack back to a table context`, which is also what
		 * closes a cell beside an open one.  Whatever was fostered out of the
		 * table is still stacked ABOVE it, and a row or a cell belongs to the
		 * table under all of it rather than to the content that left.
		 */
		while( Html5Top(p) && Html5Top(p) != p->pFloor ){
			const char *zTop = (const char *)Html5Top(p)->name;
			if( Html5Eq(zTop,"table") || Html5Eq(zTop,"tbody")
			 || Html5Eq(zTop,"thead") || Html5Eq(zTop,"tfoot")
			 || Html5Eq(zTop,"html") ){
				break;
			}
			if( bCell && Html5Eq(zTop,"tr") ){
				break;
			}
			Html5Pop(p);
		}
		if( Html5Top(p) && Html5Eq((const char *)Html5Top(p)->name,"table") ){
			xmlNodePtr pGrp = Html5NewElem(p,"tbody");
			if( pGrp ){
				Html5Push(p,pGrp);
			}
		}
		if( bCell && Html5Top(p)
		 && !Html5Eq((const char *)Html5Top(p)->name,"tr") ){
			xmlNodePtr pRow = Html5NewElem(p,"tr");
			if( pRow ){
				Html5Push(p,pRow);
			}
		}
	}
}
/*
 * A column group holds nothing but `<col>`, so anything else written while one
 * is open closes it first and is then reconsidered against the table under it
 * -- usually to be fostered straight back out.  Whitespace stays, the way it
 * does in the table itself.
 */
static void Html5ColgroupImplied(html5_parser *p,const char *zName)
{
	xmlNodePtr pTop = Html5Top(p);
	if( pTop == 0 || !Html5Eq((const char *)pTop->name,"colgroup") ){
		return;
	}
	if( zName && (Html5Eq(zName,"col") || Html5Eq(zName,"template")) ){
		return;
	}
	Html5Pop(p);
}
/*
 * `</form>` outside a template: the form the pointer names is closed by
 * identity. The pointer is cleared whatever happens next; the form must be in
 * scope; the end tags it implies are generated; and the form alone leaves the
 * stack -- whatever the source opened inside it and left open (a `<div>`)
 * stays open, so what follows still lands inside the form's subtree.
 */
static void Html5FormEnd(html5_parser *p)
{
	xmlNodePtr pForm = p->pForm;
	int i;
	p->pForm = 0;
	if( pForm == 0 || !Html5InScope(p,pForm) ){
		return;
	}
	while( Html5Top(p) && Html5Top(p) != pForm && Html5Top(p) != p->pFloor
	 && HTML5_IN(azHtml5ImpliedEnd,(const char *)Html5Top(p)->name) ){
		Html5Pop(p);
	}
	if( Html5Top(p) == pForm ){
		Html5Pop(p);
		return;
	}
	i = Html5StackIndex(p,pForm);
	if( i >= 0 ){
		Html5SetRemoveAt(&p->sOpen,i);
	}
}
/* The block end tags, which close their element only while it is in SCOPE:
 * one left open outside a select, a table cell or the like is not reached.
 * (`</form>` reaches this list only inside a template.) */
static const char * const azHtml5BlockEnd[] = {
	"address","article","aside","blockquote","button","center","details","dialog",
	"dir","div","dl","fieldset","figcaption","figure","footer","form","header","hgroup",
	"listing","main","menu","nav","ol","pre","search","section","select","summary","ul"
};
/* The generic end tag: pop to it, or ignore it if it is not open. */
static void Html5EndTag(html5_parser *p,const char *zName)
{
	if( HTML5_IN(azHtml5Void,zName) ){
		return;
	}
	if( !HTML5_IN(azHtml5Special,zName) ){
		/* "Any other end tag": the walk out stops at the first special
		 * element, so `</option>` with a `<div>` open inside it is ignored. */
		Html5EndTagOther(p,zName);
		return;
	}
	if( Html5OpenDepth(p,zName) < 0 ){
		return;
	}
	if( HTML5_IN(azHtml5BlockEnd,zName) && !Html5NameInScope(p,zName) ){
		return;
	}
	Html5PopTo(p,zName);
}
/* Does `pParent` already hold an element of this name? */
static xmlNodePtr Html5ChildNamed(xmlNodePtr pParent,const char *zName)
{
	xmlNodePtr pCur;
	for( pCur = pParent ? pParent->children : 0 ; pCur ; pCur = pCur->next ){
		if( pCur->type == XML_ELEMENT_NODE
		 && Html5Eq((const char *)pCur->name,zName) ){
			return pCur;
		}
	}
	return 0;
}
static void Html5OpenHtml(html5_parser *p,int bWithAttrs)
{
	xmlNodePtr pHtml;
	pHtml = Html5NewElem(p,"html");
	if( pHtml == 0 ){
		return;
	}
	if( bWithAttrs ){
		Html5AddAttrs(p,pHtml);
	}
	xmlDocSetRootElement(p->pDoc,pHtml);
	p->pHtml = pHtml;
	Html5Push(p,pHtml);
	p->iMode = HTML5_M_BEFORE_HEAD;
}
static void Html5OpenHead(html5_parser *p,int bWithAttrs)
{
	xmlNodePtr pHead;
	pHead = Html5NewElem(p,"head");
	if( pHead == 0 ){
		return;
	}
	if( bWithAttrs ){
		Html5AddAttrs(p,pHead);
	}
	p->pHead = pHead;
	Html5Push(p,pHead);
	p->iMode = HTML5_M_IN_HEAD;
}
static void Html5OpenBody(html5_parser *p,int bWithAttrs)
{
	xmlNodePtr pBody;
	pBody = Html5NewElem(p,"body");
	if( pBody == 0 ){
		return;
	}
	if( bWithAttrs ){
		/*
		 * A body the SOURCE spelled clears the frameset-ok flag; one the
		 * parser minted because content needed somewhere to go does not, and
		 * that is the whole difference between a `<frameset>` after `<body>`
		 * being dropped and one after `<p>` replacing the tree.
		 */
		Html5AddAttrs(p,pBody);
		p->bFramesetOk = 0;
	}
	Html5Push(p,pBody);
	p->iMode = HTML5_M_IN_BODY;
}
/*
 * One token through the insertion modes.  A mode that cannot take the token
 * mints what the spec says is missing and asks to be handed it again, which is
 * the `bAgain` answer.
 */
/*
 * Does this doctype put the document in quirks mode?  The identifiers are
 * compared ASCII case-insensitively, which is why the tables hold them folded
 * and this walks the source spelling through `Html5Lower` rather than folding
 * a copy.
 */
static int Html5LowerPrefix(const char *zStr,const char *zPfx)
{
	sxu32 i;
	for( i = 0 ; zPfx[i] != 0 ; ++i ){
		if( zStr[i] == 0 || Html5Lower((unsigned char)zStr[i])
		 != (unsigned char)zPfx[i] ){
			return 0;
		}
	}
	return 1;
}
static int Html5LowerSame(const char *zStr,const char *zWord)
{
	return Html5LowerPrefix(zStr,zWord) && zStr[SyStrlen(zWord)] == 0;
}
static int Html5DoctypeQuirks(html5_parser *p,const char *zName,
	const char *zPub,const char *zSys)
{
	int i;
	if( p->bForceQuirks || !Html5Eq(zName,"html") ){
		return 1;
	}
	if( p->bDocSys && Html5LowerSame(zSys,HTML5_QUIRKS_SYS) ){
		return 1;
	}
	for( i = 0 ; i < (int)SX_ARRAYSIZE(azHtml5QuirksPubEq) ; ++i ){
		if( Html5LowerSame(zPub,azHtml5QuirksPubEq[i]) ){
			return 1;
		}
	}
	for( i = 0 ; i < (int)SX_ARRAYSIZE(azHtml5QuirksPubPfx) ; ++i ){
		if( Html5LowerPrefix(zPub,azHtml5QuirksPubPfx[i]) ){
			return 1;
		}
	}
	if( !p->bDocSys ){
		for( i = 0 ; i < (int)SX_ARRAYSIZE(azHtml5QuirksPubNoSys) ; ++i ){
			if( Html5LowerPrefix(zPub,azHtml5QuirksPubNoSys[i]) ){
				return 1;
			}
		}
	}
	return 0;
}
/*
 * The fragment context's own insertion mode, for the contexts this parser
 * otherwise reads off the stack. The spec runs `in table`, `in table body`,
 * `in row`, `in column group` or `in select` for such a context with the ROOT
 * as the current node, and stays in it until something it inserts switches
 * the mode -- a cell, a caption or a template (a select inside, for the
 * select). Answers the context's name while that holds, or 0.
 */
static const char * Html5FloorMode(html5_parser *p)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	const char *zFloor;
	if( p->pFloor == 0 || Html5NsKind(p->pFloor) != HTML5_NSK_HTML ){
		return 0;
	}
	zFloor = (const char *)p->pFloor->name;
	while( n-- > 0 ){
		const char *zOpen = (const char *)apStack[n]->name;
		if( apStack[n] == p->pFloor ){
			return zFloor;
		}
		if( Html5Eq(zOpen,"td") || Html5Eq(zOpen,"th") || Html5Eq(zOpen,"caption")
		 || Html5Eq(zOpen,"template") || Html5Eq(zOpen,"table")
		 || Html5Eq(zOpen,"select") ){
			return 0;
		}
	}
	return 0;
}
/*
 * The tokens a fragment context's mode drops where the ordinary rules here
 * would act: what the spec ignores because the element it would close or
 * clear back to is the CONTEXT, which is not on its stack. Answers 1 when the
 * token is consumed. A column group keeps whitespace, comments, `<col>` and
 * templates alone -- everything else meets "the current node is not a
 * colgroup" -- and php keeps of a text token only the whitespace it STARTS
 * with (`" lead "` leaves one space, `"a b"` nothing). A select drops an
 * `<input>` -- Html5SelectImplied's, with a `<select>`.
 */
static int Html5FloorFilter(html5_parser *p,const char *zName)
{
	const char *zFloor = Html5FloorMode(p);
	if( zFloor == 0 ){
		return 0;
	}
	if( Html5Eq(zFloor,"colgroup") && Html5Top(p) == p->pFloor ){
		if( p->iTok == HTML5_TOK_TEXT ){
			const char *z = (const char *)SyBlobData(&p->sBuf);
			sxu32 j = 0,n = SyBlobLength(&p->sBuf);
			while( j < n && Html5IsSpace((unsigned char)z[j]) ){
				j++;
			}
			p->sBuf.nByte = j;
			return j == 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT || p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"col") ){
			Html5InsertStart(p);      /* void: inserted, never pushed */
			return 1;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"template") ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"template") ){
			return 0;
		}
		return 1;
	}
	if( p->iTok != HTML5_TOK_START || !Html5FloorIsTable(zFloor) ){
		return 0;
	}
	if( Html5Eq(zName,"table") ){
		return 1;
	}
	if( Html5Eq(zFloor,"table") ){
		return 0;
	}
	/* A row group's mode and a row's ignore what would close the group (or
	 * the row) they are; a row also ignores another row. */
	if( Html5Eq(zName,"caption") || Html5Eq(zName,"col") || Html5Eq(zName,"colgroup")
	 || Html5Eq(zName,"tbody") || Html5Eq(zName,"thead") || Html5Eq(zName,"tfoot") ){
		return 1;
	}
	return Html5Eq(zName,"tr") && Html5Eq(zFloor,"tr");
}
static int Html5Dispatch(html5_parser *p)
{
	const char *zName = Html5TokName(p);
	/*
	 * The spec's `text` insertion mode: a `<title>` or a `<script>` armed the
	 * tokenizer, so what came back is that element's content and goes into it
	 * whatever mode the tree is otherwise in.  Without this the text walks the
	 * modes, pops the element that asked for it and lands in the body.
	 */
	if( p->bTextTok ){
		Html5InsertText(p);
		return 0;
	}
	/*
	 * Foreign content is decided before the insertion mode, not inside it: the
	 * mode is still `in body` all the way through an `<svg>` subtree, and it is
	 * the current node's NAMESPACE that says which set of rules this token
	 * meets.
	 */
	/*
	 * ...unless the foreign end-tag walk has just said so.  Reaching an HTML
	 * element on the way out of a foreign subtree hands THIS token to the
	 * HTML rules without popping anything, so the namespace question has to
	 * be skipped for one dispatch -- asking it again would send the token
	 * straight back to the walk it just came out of, which is what used to
	 * spin the reprocess guard and drop the token.
	 */
	if( p->bHtmlRules ){
		p->bHtmlRules = 0;
	}else if( Html5UseForeign(p) ){
		return Html5ForeignDispatch(p);
	}
	if( Html5NulText(p,FALSE) ){
		return 0;
	}
	if( p->pFloor && Html5FloorFilter(p,zName) ){
		return 0;
	}
	switch( p->iMode ){
	case HTML5_M_INITIAL:
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			const char *zPub = (const char *)SyBlobData(&p->sPubId);
			const char *zSys = (const char *)SyBlobData(&p->sSysId);
			/*
			 * php keeps both identifiers on the node, and an empty NAME stays
			 * empty there rather than becoming `html`: `<!DOCTYPE>` answers
			 * `$doctype->name === ''` and serializes as `<!DOCTYPE >`.
			 */
			xmlCreateIntSubset(p->pDoc,(const xmlChar *)zName,
				zPub[0] ? (const xmlChar *)zPub : 0,
				p->bDocSys ? (const xmlChar *)zSys : 0);
			p->bQuirks = Html5DoctypeQuirks(p,zName,zPub,zSys);
			p->iMode = HTML5_M_BEFORE_HTML;
			return 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,(xmlNodePtr)p->pDoc);
			return 0;
		}
		if( p->iTok == HTML5_TOK_TEXT && Html5TextIsIgnSpace(p) ){
			return 0;
		}
		/*
		 * A document that states no doctype is a parse error at the first
		 * token that is not one -- but only a TAG is reported: character data
		 * reaching this mode is quietly the anything-else branch.
		 */
		if( (p->iTok == HTML5_TOK_START || p->iTok == HTML5_TOK_END)
		 ){
			Html5Err(p,"tree","unexpected-token-in-initial-mode",
				p->iTokLine,p->iTokCol,p->iTokCol2);
		}
		p->iMode = HTML5_M_BEFORE_HTML;
		return 1;
	case HTML5_M_BEFORE_HTML:
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,(xmlNodePtr)p->pDoc);
			return 0;
		}
		if( p->iTok == HTML5_TOK_TEXT ){
			if( Html5TextIsIgnSpace(p) ){
				return 0;
			}
			Html5TrimLeadingSpace(p);
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"html") ){
			p->bExplHtml = 1;
			Html5OpenHtml(p,TRUE);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && !Html5Eq(zName,"head")
		 && !Html5Eq(zName,"body") && !Html5Eq(zName,"html")
		 && !Html5Eq(zName,"br") ){
			Html5Err(p,"tree","unexpected-closed-token-in-before-html-mode",
				p->iTokLine,p->iTokCol,p->iTokCol2);
			return 0;
		}
		Html5OpenHtml(p,FALSE);
		return 1;
	case HTML5_M_BEFORE_HEAD:
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,Html5Target(p));
			return 0;
		}
		if( p->iTok == HTML5_TOK_TEXT ){
			if( Html5TextIsIgnSpace(p) ){
				return 0;
			}
			Html5TrimLeadingSpace(p);
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"head") ){
			p->bExplHead = 1;
			Html5OpenHead(p,TRUE);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"html") ){
			return 0;
		}
		/*
		 * The same four names `before html` lets through, dropped here for
		 * the same reason and under php's own spelling of the diagnostic --
		 * which is not the one the neighbouring modes use.  Nothing depended
		 * on this screen while a dropped end tag did nothing anyway; a
		 * `</p>` now MINTS an element one mode further on, so the tag has to
		 * stop being handed onward.
		 */
		if( p->iTok == HTML5_TOK_END && !Html5Eq(zName,"head")
		 && !Html5Eq(zName,"body") && !Html5Eq(zName,"html")
		 && !Html5Eq(zName,"br") ){
			Html5Err(p,"tree","unexpected-closed_token-in-before-head-mode",
				p->iTokLine,p->iTokCol,p->iTokCol2);
			return 0;
		}
		Html5OpenHead(p,FALSE);
		return 1;
	case HTML5_M_IN_HEAD:
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,Html5Target(p));
			return 0;
		}
		if( p->iTok == HTML5_TOK_TEXT ){
			if( Html5TextIsIgnSpace(p) ){
				Html5InsertText(p);
				return 0;
			}
			Html5SplitLeadingSpace(p);
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"html") ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"template") ){
			Html5TemplateStart(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"template") ){
			Html5TemplateEnd(p);
			return 0;
		}
		/*
		 * With scripting disabled a head `<noscript>` holds MARKUP, so it
		 * gets a mode of its own rather than the RAWTEXT arming: the head
		 * elements it accepts stay inside it and everything else closes it.
		 */
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"noscript") ){
			Html5InsertStart(p);
			p->iMode = HTML5_M_IN_HEAD_NOSCRIPT;
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && HTML5_IN(azHtml5Head,zName) ){
			Html5InsertStart(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"head") ){
			Html5Pop(p);
			p->iMode = HTML5_M_AFTER_HEAD;
			return 0;
		}
		/* `</title>` closes the title, not the head that holds it. */
		if( p->iTok == HTML5_TOK_END && !Html5Eq(zName,"html")
		 && Html5OpenDepth(p,zName) >= 0
		 && (p->pHead == 0 || Html5Top(p) != p->pHead) ){
			Html5EndTag(p,zName);
			return 0;
		}
		Html5Pop(p);
		p->iMode = HTML5_M_AFTER_HEAD;
		return 1;
	case HTML5_M_IN_HEAD_NOSCRIPT:
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"noscript") ){
			Html5Pop(p);
			p->iMode = HTML5_M_IN_HEAD;
			return 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,Html5Target(p));
			return 0;
		}
		if( p->iTok == HTML5_TOK_TEXT ){
			if( Html5TextIsIgnSpace(p) ){
				Html5InsertText(p);
				return 0;
			}
			Html5SplitLeadingSpace(p);
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"html") ){
			/* `in body` rules, which for an `<html>` already open is the
			 * attributes it did not have yet. */
			if( p->pHtml ){
				Html5AddAttrs(p,p->pHtml);
			}
			return 0;
		}
		if( p->iTok == HTML5_TOK_START
		 && HTML5_IN(azHtml5HeadNoscript,zName) ){
			Html5InsertStart(p);
			return 0;
		}
		/*
		 * `</style>` closes the style this mode opened, not the noscript
		 * holding it -- the same reading `in head` gives its own end tags,
		 * and without it the close walked out of the head and minted a
		 * second `<body>` inside it.
		 */
		if( p->iTok == HTML5_TOK_END && !Html5Eq(zName,"html")
		 && Html5OpenDepth(p,zName) >= 0 && Html5Top(p)
		 && !Html5Eq((const char *)Html5Top(p)->name,"noscript") ){
			Html5EndTag(p,zName);
			return 0;
		}
		/*
		 * A `<head>` and a nested `<noscript>` are the two start tags this
		 * mode DROPS; everything else -- a `<title>`, a `</br>`, any content
		 * at all -- closes the noscript and is re-run one mode out.
		 */
		if( p->iTok == HTML5_TOK_START
		 && (Html5Eq(zName,"head") || Html5Eq(zName,"noscript")) ){
			return 0;
		}
		Html5Pop(p);
		p->iMode = HTML5_M_IN_HEAD;
		return 1;
	case HTML5_M_AFTER_HEAD:
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,Html5Target(p));
			return 0;
		}
		if( p->iTok == HTML5_TOK_TEXT ){
			if( Html5TextIsIgnSpace(p) ){
				Html5InsertText(p);
				return 0;
			}
			Html5SplitLeadingSpace(p);
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"body") ){
			p->bExplBody = 1;
			Html5OpenBody(p,TRUE);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"frameset") ){
			/* No body is minted at all: the frameset IS the document's. */
			Html5InsertStart(p);
			p->iMode = HTML5_M_IN_FRAMESET;
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"html") ){
			return 0;
		}
		/*
		 * A head element spelled after the head was closed goes back INTO the
		 * head, which is the one place the tree's shape is not the source's
		 * order.
		 */
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"template") ){
			Html5TemplateStart(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"template") ){
			Html5TemplateEnd(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && HTML5_IN(azHtml5Head,zName)
		 && p->pHead ){
			Html5Push(p,p->pHead);
			Html5InsertStart(p);
			if( Html5Top(p) != p->pHead ){
				Html5Pop(p);
			}
			Html5Pop(p);
			return 0;
		}
		/*
		 * The end tags `before head` drops, minus one: the head is closed
		 * already, so `</head>` is dropped with the rest and only `</body>`,
		 * `</html>` and `</br>` are handed onward.  php spells this
		 * diagnostic without naming the mode.  Nothing depended on the
		 * screen while a dropped end tag did nothing anyway; a `</p>` now
		 * MINTS an element in `in body`, so the tag has to stop here.
		 */
		if( p->iTok == HTML5_TOK_END && !Html5Eq(zName,"body")
		 && !Html5Eq(zName,"html") && !Html5Eq(zName,"br")
		 ){
			Html5Err(p,"tree","unexpected-closed-token",
				p->iTokLine,p->iTokCol,p->iTokCol2);
			return 0;
		}
		Html5OpenBody(p,FALSE);
		return 1;
	case HTML5_M_IN_TEMPLATE:
		/*
		 * The content of a template is everything the body would take, so the
		 * spec's rule for anything that is not a head element is to hand the
		 * mode over to `in body` and reprocess there; `</template>` is then
		 * reached from `in body` rather than from here.  The head elements
		 * keep `in head`'s treatment, which is what arms `<title>` and
		 * `<script>` for their raw text.
		 */
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"template") ){
			Html5TemplateStart(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"template") ){
			Html5TemplateEnd(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && HTML5_IN(azHtml5Head,zName) ){
			Html5InsertStart(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		/*
		 * An end tag is where the handover stops: everything but
		 * `</template>` is DROPPED here rather than re-run `in body`.  Only
		 * an end tag written before the template holds an ELEMENT can reach
		 * this mode -- a start tag latches the mode to `in body` and that is
		 * where the closes of what it opened are read.
		 */
		if( p->iTok == HTML5_TOK_END ){
			return 0;
		}
		/* Text and comments borrow the `in body` rules WITHOUT taking the
		 * mode: `<template>y</p>` is still in this mode at the `</p>`, which
		 * is dropped here, where latching the mode on the text minted a `<p>`
		 * for it. Only a start tag hands the mode over. */
		if( p->iTok == HTML5_TOK_TEXT || p->iTok == HTML5_TOK_COMMENT ){
			break;
		}
		p->iMode = HTML5_M_IN_BODY;
		return 1;
	case HTML5_M_AFTER_BODY:
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,p->pHtml ? p->pHtml : (xmlNodePtr)p->pDoc);
			return 0;
		}
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"html") ){
			p->iMode = HTML5_M_AFTER_AFTER_BODY;
			return 0;
		}
		/*
		 * Whitespace here is the BODY's, not the document's.  It is handed
		 * to the `in body` rules without latching the mode -- falling out of
		 * this switch is how a mode borrows another's rules without becoming
		 * it -- so a comment written after it is still the html element's,
		 * and a run reaching an open `<table>` is still the table's.
		 */
		if( p->iTok == HTML5_TOK_TEXT && Html5TextIsSpace(p) ){
			break;
		}
		p->iMode = HTML5_M_IN_BODY;
		return 1;
	case HTML5_M_AFTER_AFTER_BODY:
		/* Past `</html>`: a comment is the document's, beside the root. */
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,(xmlNodePtr)p->pDoc);
			return 0;
		}
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_TEXT && Html5TextIsSpace(p) ){
			break;
		}
		p->iMode = HTML5_M_IN_BODY;
		return 1;
	case HTML5_M_IN_FRAMESET:
		if( p->iTok == HTML5_TOK_TEXT ){
			Html5InsertSpaceOnly(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,Html5Target(p));
			return 0;
		}
		if( p->iTok == HTML5_TOK_START ){
			if( Html5Eq(zName,"frameset") || Html5Eq(zName,"frame")
			 || Html5Eq(zName,"noframes") ){
				/*
				 * `<frame>` is void, so `Html5InsertStart` inserts it without
				 * pushing it, and `<noframes>` is raw text the same way it is
				 * in the head.
				 */
				Html5InsertStart(p);
				return 0;
			}
			if( Html5Eq(zName,"html") && p->pHtml ){
				Html5AddAttrs(p,p->pHtml);
				return 0;
			}
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"noframes") ){
			/* The one element besides a frameset these modes leave open. */
			if( Html5Top(p) && Html5Eq((const char *)Html5Top(p)->name,
					"noframes") ){
				Html5Pop(p);
			}
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"frameset") ){
			/*
			 * The root `<html>` is never popped by an end tag, so a stray
			 * `</frameset>` past the outermost one is ignored; closing the
			 * outermost is what leaves the mode.
			 */
			if( Html5Top(p) == p->pHtml ){
				return 0;
			}
			Html5Pop(p);
			if( Html5Top(p) == 0
			 || !Html5Eq((const char *)Html5Top(p)->name,"frameset") ){
				p->iMode = HTML5_M_AFTER_FRAMESET;
			}
			return 0;
		}
		return 0;
	case HTML5_M_AFTER_FRAMESET:
		if( p->iTok == HTML5_TOK_TEXT ){
			Html5InsertSpaceOnly(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,Html5Target(p));
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"noframes") ){
			Html5InsertStart(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"html") && p->pHtml ){
			Html5AddAttrs(p,p->pHtml);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"noframes")
		 && Html5Top(p)
		 && Html5Eq((const char *)Html5Top(p)->name,"noframes") ){
			Html5Pop(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"html") ){
			p->iMode = HTML5_M_AFTER_AFTER_FRAMESET;
			return 0;
		}
		return 0;
	case HTML5_M_AFTER_AFTER_FRAMESET:
		/* Past `</html>`: a comment is the document's, beside the root. */
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,(xmlNodePtr)p->pDoc);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"noframes") ){
			Html5InsertStart(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"html") && p->pHtml ){
			Html5AddAttrs(p,p->pHtml);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"noframes")
		 && Html5Top(p)
		 && Html5Eq((const char *)Html5Top(p)->name,"noframes") ){
			Html5Pop(p);
			return 0;
		}
		return 0;
	default:
		break;
	}
	/*
	 * `in body`, and every table mode with it.  Fostering is armed per token
	 * by the two cases that can be misplaced and is off for everything else,
	 * including the implied row groups and rows the table modes mint.
	 */
	p->bFoster = 0;
	switch( p->iTok ){
	case HTML5_TOK_TEXT:
		/*
		 * A run that is nothing but whitespace stays inside the table; one
		 * with any other byte in it leaves WHOLE, spaces and all.  The
		 * reconstruction runs under the same arming, so a formatting element
		 * reopened to hold the run is fostered with it.
		 */
		p->bFoster = !Html5TextIsSpace(p);
		if( p->bFoster ){
			/* Any byte that is not whitespace is content a frameset
			 * would have to throw away, so it may no longer replace it. */
			p->bFramesetOk = 0;
			Html5ColgroupImplied(p,0);
		}else if( !Html5TextIsIgnSpace(p) ){
			/*
			 * A run a table keeps whole can still END an open `<colgroup>`:
			 * that mode asks the IGNORABLE-space question, so a form feed
			 * closes it where a space does not.  What was written before the
			 * form feed is still the colgroup's, so the run splits.
			 */
			Html5SplitLeadingSpace(p);
			Html5ColgroupImplied(p,0);
		}
		Html5Reconstruct(p);
		Html5InsertText(p);
		break;
	case HTML5_TOK_COMMENT:
		/* A comment is the one thing a table keeps wherever it is written. */
		Html5InsertComment(p,Html5Target(p));
		break;
	case HTML5_TOK_DOCTYPE:
		break;
	case HTML5_TOK_START: {
		xmlNodePtr pEl;
		if( Html5Eq(zName,"template") ){
			Html5TemplateStart(p);
			break;
		}
		if( Html5Eq(zName,"body") && SySetUsed(&p->sTmpl) > 0 ){
			/* A `<body>` start tag inside a template has no body to merge
			 * its attributes into and does not open one; it is dropped. */
			break;
		}
		if( Html5Eq(zName,"frameset") ){
			/*
			 * A frameset written where content already is REPLACES the body
			 * rather than joining it -- but only while nothing has gone into
			 * the document that a frameset cannot hold.  The body is the
			 * second element on the stack; anything the source opened inside
			 * it goes away with it.
			 */
			xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
			xmlNodePtr pBody;
			if( SySetUsed(&p->sOpen) < 2 || p->bFramesetOk == 0 || p->pFloor
			 || !Html5Eq((const char *)apStack[1]->name,"body") ){
				break;
			}
			pBody = apStack[1];
			/*
			 * Pop first, then free: the formatting list may still name an
			 * element inside the body, and popping past its marker is what
			 * clears it before the subtree goes.
			 */
			while( SySetUsed(&p->sOpen) > 1 ){
				Html5Pop(p);
			}
			SySetTruncate(&p->sFmt,0);
			xmlUnlinkNode(pBody);
			xmlFreeNode(pBody);
			Html5InsertStart(p);
			p->iMode = HTML5_M_IN_FRAMESET;
			break;
		}
		if( Html5Eq(zName,"html") || Html5Eq(zName,"body") ){
			/* A second `<body>` merges its attributes and shuts the door. */
			if( Html5Eq(zName,"body") ){
				p->bFramesetOk = 0;
			}
			break;
		}
		/*
		 * A `<frame>` belongs to a frameset and nowhere else: written in the
		 * body -- which is where one written after an IGNORED `<frameset>`
		 * arrives -- it is dropped rather than inserted.
		 */
		if( Html5Eq(zName,"frame") ){
			break;
		}
		/*
		 * ...and the rest of the table furniture, which is dropped only when
		 * there is no table anywhere for it to belong to.
		 */
		if( HTML5_IN(azHtml5NoTable,zName) && !Html5TableOpen(p) ){
			break;
		}
		if( HTML5_IN(azHtml5NoFrameset,zName)
		 || (Html5Eq(zName,"input") && !Html5TableOwns(p,zName)) ){
			p->bFramesetOk = 0;
		}
		if( Html5Eq(zName,"head") ){
			break;
		}
		if( Html5SelectImplied(p,zName) ){
			break;
		}
		/*
		 * Two formatting elements refuse to nest in themselves: a second `<a>`
		 * closes the first wherever it is on the list, and a second `<nobr>`
		 * closes the one in scope.  Both do it through the adoption, so what
		 * was caught inside the first is carried out of it.
		 */
		if( Html5Eq(zName,"a") ){
			xmlNodePtr pOpenA = Html5FmtLast(p,"a");
			if( pOpenA ){
				Html5Adoption(p,"a");
				Html5FmtRemove(p,pOpenA);
				Html5SetRemoveAt(&p->sOpen,Html5StackIndex(p,pOpenA));
			}
		}else if( Html5Eq(zName,"nobr") && Html5NameInScope(p,"nobr") ){
			Html5Adoption(p,"nobr");
		}
		/*
		 * The two tags that switch namespace.  They reconstruct the formatting
		 * elements like any other body content and then stop being HTML.
		 */
		if( Html5Eq(zName,"svg") || Html5Eq(zName,"math") ){
			Html5ColgroupImplied(p,zName);
			p->bFoster = 1;
			Html5Reconstruct(p);
			Html5InsertForeign(p,Html5Eq(zName,"svg")
				? HTML5_NSK_SVG : HTML5_NSK_MATH);
			break;
		}
		/*
		 * A `<table>` written inside one is the source forgetting the close:
		 * the open table is closed and the new one opens beside it rather
		 * than within it.  The question is asked in SCOPE, so a table inside
		 * a `<td>` is a real nested table and this does not fire.
		 */
		if( Html5Eq(zName,"table") && Html5TableToClose(p) ){
			Html5PopTo(p,"table");
		}
		Html5ColgroupImplied(p,zName);
		/*
		 * `<image>` names no element.  The spec renames the TOKEN to `img`,
		 * so what lands is a VOID `<img>` carrying the token's attributes --
		 * misnaming it also left it OPEN, swallowing the rest of the body.
		 * The rename is an HTML rule alone: an `<image>` inside `<svg>` is an
		 * SVG image, and foreign content is dispatched before this switch.
		 * And php reaches the rename by RE-RUNNING the renamed token, which
		 * a table's foster path has no re-run to hand it, so an `<image>`
		 * written straight into a table is DROPPED there where the `<img>`
		 * it would have become is fostered out -- the implied `</colgroup>`
		 * above is why the question is asked here and not at the top.
		 */
		if( Html5Eq(zName,"image") ){
			if( Html5InTableCtx(p) ){
				break;
			}
			SyBlobReset(&p->sName);
			SyBlobAppend(&p->sName,"img",sizeof("img") - 1);
			Html5EndStr(&p->sName);
			zName = Html5TokName(p);
		}
		if( Html5Eq(zName,"form") && p->pForm && Html5OpenDepth(p,"template") < 0 ){
			/* A form is already open: this one is dropped, in a table too. */
			break;
		}
		if( Html5Eq(zName,"form") && (Html5InTableCtx(p) || Html5TableToClose(p)) ){
			/*
			 * The table modes' `<form>`, which runs while the table is the
			 * current node AND while what was fostered out of it is: the mode
			 * is still the table's. Dropped with a template open anywhere;
			 * otherwise inserted into the current node -- no `</p>` implied, no
			 * reconstruction, no fostering -- given the pointer, and popped at
			 * once, so what follows is not inside it.
			 */
			if( Html5OpenDepth(p,"template") >= 0 ){
				break;
			}
			p->bFoster = 0;
			pEl = Html5InsertStart(p);
			if( pEl ){
				p->pForm = pEl;
				Html5Pop(p);
			}
			break;
		}
		p->bFoster = !Html5TableOwns(p,zName);
		Html5TableImplied(p,zName);
		Html5BodyImplied(p,zName);
		if( Html5Reconstructs(zName) ){
			Html5Reconstruct(p);
		}
		pEl = Html5InsertStart(p);
		if( pEl && Html5Eq(zName,"form") && Html5OpenDepth(p,"template") < 0 ){
			p->pForm = pEl;
		}
		if( pEl ){
			if( HTML5_IN(azHtml5Fmt,zName) ){
				Html5FmtPush(p,pEl);
			}else if( HTML5_IN(azHtml5FmtMark,zName) ){
				Html5FmtMarker(p);
			}
		}
		break;
	}
	case HTML5_TOK_END:
		if( Html5Eq(zName,"template") ){
			Html5TemplateEnd(p);
			break;
		}
		/*
		 * Both of these only SWITCH the mode: the body element stays open,
		 * and so does everything the source left open inside it, which is
		 * where the whitespace and the stray content that follow keep
		 * landing.  Popping the body here put a document's final newline
		 * BESIDE the body instead of in it -- the shape every file ending
		 * `</body>\n</html>` has -- and sent a `<div>` written after the
		 * close into the html element.  `</html>` differs by being re-run in
		 * the mode it switches to, which is what ends the document.
		 */
		if( Html5Eq(zName,"body") ){
			p->iMode = HTML5_M_AFTER_BODY;
			break;
		}
		if( Html5Eq(zName,"html") ){
			p->iMode = HTML5_M_AFTER_BODY;
			return 1;
		}
		/*
		 * `</br>` is the one end tag that OPENS an element.  It is re-run as a
		 * `<br>` START tag carrying none of the attributes it was written
		 * with, so everything a `<br>` start tag owes -- the reconstruction,
		 * the frameset flag, and being FOSTERED out of a table -- is owed by
		 * this too, and asking the start tag rather than copying it is the
		 * only way that stays true.
		 */
		if( Html5Eq(zName,"br") ){
			p->iTok = HTML5_TOK_START;
			SyBlobReset(&p->sAttrBuf);
			SySetReset(&p->sAttr);
			return 1;
		}
		/*
		 * `</p>` is the other one, and it opens an element only when there is
		 * no `<p>` in BUTTON scope to close -- which is why `</p>` written
		 * alone leaves `<p></p>` behind, and why one written inside a
		 * `<button>` mints a second paragraph rather than closing the one
		 * outside.  The element is asked for the same way `</br>` asks, as a
		 * START tag stripped of the attributes the end tag was written with,
		 * so that the implied closes, the reconstruction and being FOSTERED
		 * out of a table are all owed by it too.  Closing it is owed once
		 * that whole token has been processed, not inside this dispatch: the
		 * element is not on the stack until the start tag's own path has
		 * run.
		 */
		if( Html5Eq(zName,"p") && !Html5NameInScopeEx(p,"p",TRUE) ){
			p->iTok = HTML5_TOK_START;
			SyBlobReset(&p->sAttrBuf);
			SySetReset(&p->sAttr);
			p->bCloseP = 1;
			return 1;
		}
		if( !Html5Eq(zName,"colgroup") ){
			Html5ColgroupImplied(p,zName);
		}
		if( HTML5_IN(azHtml5Fmt,zName) ){
			if( Html5Adoption(p,zName) == 0 ){
				Html5EndTagOther(p,zName);
			}
			break;
		}
		if( Html5Eq(zName,"form") && Html5OpenDepth(p,"template") < 0 ){
			Html5FormEnd(p);
			break;
		}
		Html5EndTag(p,zName);
		break;
	default:
		break;
	}
	return 0;
}

/* ------------------------------------------------------------------ *
 * The entry point
 * ------------------------------------------------------------------ */

/*
 * `HTML_NO_DEFAULT_NS` asks for a tree whose ELEMENTS carry no namespace, and
 * that has to happen after the parse rather than during it: the foreign rules
 * are chosen by the current node's namespace, so a `<svg>` that never got one
 * would fold its names, miss its breakout tags and never leave the subtree.
 * So the tree is built namespaced and stripped here.  An ATTRIBUTE keeps its
 * namespace -- php answers the xlink URI for an `xlink:href` either way -- and
 * so does the declaration behind it.
 */
static void Html5StripForeignNs(xmlNodePtr pNode)
{
	xmlNodePtr pCur;
	for( pCur = pNode ; pCur ; pCur = pCur->next ){
		xmlNsPtr *ppNs;
		if( pCur->type != XML_ELEMENT_NODE ){
			continue;
		}
		/* Children first: a declaration is only free to go once nothing
		 * underneath it still points at it. */
		Html5StripForeignNs(pCur->children);
		if( Html5NsKind(pCur) != HTML5_NSK_HTML ){
			pCur->ns = 0;
		}
		ppNs = &pCur->nsDef;
		while( *ppNs ){
			xmlNsPtr pNs = *ppNs;
			if( pNs->href
			 && (Html5Eq((const char *)pNs->href,HTML5_SVG_NS)
			  || Html5Eq((const char *)pNs->href,HTML5_MATH_NS)) ){
				*ppNs = pNs->next;
				pNs->next = 0;
				xmlFreeNs(pNs);
			}else{
				ppNs = &pNs->next;
			}
		}
	}
}

/*
 * Normalize the source the way the spec's input stream does: a CRLF pair and a
 * lone CR are both one LF, so nothing downstream -- including the line and
 * column a diagnostic prints -- has to know which spelling a file used.
 */
static int Html5Normalize(SyMemBackend *pAlloc,const char *zSrc,int nSrc,SyBlob *pOut)
{
	int i;
	SyBlobInit(pOut,pAlloc);
	for( i = 0 ; i < nSrc ; ++i ){
		if( zSrc[i] == '\r' ){
			SyBlobAppend(pOut,"\n",1);
			if( i + 1 < nSrc && zSrc[i + 1] == '\n' ){
				i++;
			}
			continue;
		}
		SyBlobAppend(pOut,&zSrc[i],1);
	}
	return PH7_OK;
}

/*
 * php's tree bridge makes every `id` attribute in no namespace an ID as it
 * converts the finished tree -- in DOCUMENT order, so of two elements sharing
 * a value the first in the document is the one libxml's table answers, and the
 * later one still carries the ID flag (xmlAddID refuses a value it holds, so
 * the flag is set by hand). A template's content is still its children at
 * this point, which is where php's walk meets it too.
 */
PH7_PRIVATE void PH7_Html5RegisterIds(xmlDocPtr pDoc,xmlNodePtr pRoot)
{
	xmlNodePtr pCur = pRoot;
	while( pCur ){
		if( pCur->type == XML_ELEMENT_NODE ){
			xmlAttrPtr pAttr;
			for( pAttr = pCur->properties ; pAttr ; pAttr = pAttr->next ){
				if( pAttr->ns == 0 && xmlStrEqual(pAttr->name,(const xmlChar *)"id") ){
					xmlChar *zVal = xmlNodeListGetString(pDoc,pAttr->children,1);
					if( xmlAddID(0,pDoc,zVal ? zVal : (const xmlChar *)"",pAttr) == 0 ){
						pAttr->atype = XML_ATTRIBUTE_ID;
					}
					if( zVal ){
						xmlFree(zVal);
					}
				}
			}
		}
		if( (pCur->type == XML_ELEMENT_NODE || pCur == pRoot) && pCur->children ){
			pCur = pCur->children;
			continue;
		}
		while( pCur && pCur != pRoot && pCur->next == 0 ){
			pCur = pCur->parent;
		}
		if( pCur == 0 || pCur == pRoot ){
			break;
		}
		pCur = pCur->next;
	}
}
/* php's dom_search_child: the first ELEMENT child of that name. */
static xmlNodePtr Html5ChildElem(xmlNodePtr pParent,const char *zName)
{
	xmlNodePtr pKid;
	for( pKid = pParent ? pParent->children : 0 ; pKid ; pKid = pKid->next ){
		if( pKid->type == XML_ELEMENT_NODE && xmlStrEqual(pKid->name,(const xmlChar *)zName) ){
			return pKid;
		}
	}
	return 0;
}
/* ...and its remove-and-hoist: the element goes, and its children are
 * APPENDED to the parent -- after whatever followed the element. */
static void Html5Unwrap(xmlNodePtr pParent,const char *zName)
{
	xmlNodePtr pEl = Html5ChildElem(pParent,zName),pKid;
	if( pEl == 0 ){
		return;
	}
	xmlUnlinkNode(pEl);
	while( (pKid = pEl->children) != 0 ){
		xmlUnlinkNode(pKid);
		xmlAddChild(pParent,pKid);
	}
	if( pEl->nsDef && pEl->doc ){
		/* The root states the XHTML binding every hoisted element points
		 * at: it moves to the document's oldNs list, which lives as long as
		 * the document, rather than going with the element it sat on. */
		xmlNsPtr pLast = pEl->nsDef;
		while( pLast->next ){
			pLast = pLast->next;
		}
		pLast->next = pEl->doc->oldNs;
		pEl->doc->oldNs = pEl->nsDef;
		pEl->nsDef = 0;
	}
	xmlFreeNode(pEl);
}
static void Html5NoImpliedPost(html5_parser *p)
{
	xmlNodePtr pHtml = Html5ChildElem((xmlNodePtr)p->pDoc,"html");
	if( !p->bExplHead ){
		Html5Unwrap(pHtml,"head");
	}
	if( !p->bExplBody ){
		Html5Unwrap(pHtml,"body");
	}
	if( !p->bExplHtml ){
		Html5Unwrap((xmlNodePtr)p->pDoc,"html");
	}
}
/* The context a fragment is parsed for: its local name and namespace URI. */
typedef struct html5_ctx html5_ctx;
struct html5_ctx {
	const char *zName;
	const char *zHref;       /* 0 or "" for no namespace */
	int bQuirks;             /* the context DOCUMENT's mode */
	xmlNodePtr *ppFloor;     /* OUT: the stand-in whose children are the result */
};
static const char * const azHtml5CtxRaw[] = {
	"iframe","noembed","noframes","script","style","xmp"
};
/*
 * The fragment parsing algorithm's setup over the root this parse opened: the
 * context goes on the stack as a detached stand-in, the tokenizer starts in
 * its text state, and the insertion mode is the one "reset the insertion mode
 * appropriately" picks with the context as the last node -- which, for the
 * modes this parser carries, is in body unless the context is a template, a
 * frameset or the root itself (a table, row, cell or select is read off the
 * stack, where the stand-in answers it).
 */
static void Html5FragmentBegin(html5_parser *p,const html5_ctx *pCtx)
{
	xmlNodePtr pFloor;
	int bHtml = pCtx->zHref && xmlStrEqual((const xmlChar *)pCtx->zHref,(const xmlChar *)HTML5_NS);
	Html5OpenHtml(p,FALSE);
	pFloor = xmlNewDocNode(p->pDoc,0,(const xmlChar *)pCtx->zName,0);
	if( pFloor == 0 ){
		return;
	}
	if( bHtml ){
		if( p->pNs ){
			xmlSetNs(pFloor,p->pNs);
		}
	}else if( pCtx->zHref && pCtx->zHref[0] ){
		xmlSetNs(pFloor,xmlNewNs(pFloor,(const xmlChar *)pCtx->zHref,0));
	}
	Html5Push(p,pFloor);
	p->pFloor = pFloor;
	*pCtx->ppFloor = pFloor;
	p->bQuirks = pCtx->bQuirks;
	p->iMode = HTML5_M_IN_BODY;
	if( !bHtml ){
		return;
	}
	if( HTML5_IN(azHtml5Rcdata,pCtx->zName) ){
		p->iCtxText = HTML5_TEXT_RCDATA;
	}else if( HTML5_IN(azHtml5CtxRaw,pCtx->zName) ){
		p->iCtxText = HTML5_TEXT_RAW;
	}else if( Html5Eq(pCtx->zName,"plaintext") ){
		p->iCtxText = HTML5_TEXT_PLAIN;
	}
	if( Html5Eq(pCtx->zName,"form") ){
		/* The form element pointer starts at the context's nearest form,
		 * itself included -- php's context has no ancestors -- so a `<form>`
		 * written into a form is dropped. */
		p->pForm = pFloor;
	}
	if( Html5Eq(pCtx->zName,"template") ){
		int iBack = HTML5_M_IN_BODY;
		SySetPut(&p->sTmpl,(const void *)&iBack);
		p->iMode = HTML5_M_IN_TEMPLATE;
	}else if( Html5Eq(pCtx->zName,"frameset") ){
		p->iMode = HTML5_M_IN_FRAMESET;
	}else if( Html5Eq(pCtx->zName,"html") ){
		/* The stand-in IS the root the skeleton is owed to. */
		p->iMode = HTML5_M_BEFORE_HEAD;
		p->pHtml = pFloor;
	}
}
static xmlDocPtr Html5Run(
	SyMemBackend *pAlloc,
	const char *zSrc,int nSrc,
	int iFlags,
	const char *zEnc,
	void (*xErr)(void *,const char *,const char *,sxu32,sxu32,sxu32),
	void *pErrUser,
	const html5_ctx *pCtx,
	int *pbQuirks
	)
{
	html5_parser sParser;
	SyBlob sIn;
	xmlDocPtr pDoc;
	pDoc = xmlNewDoc((const xmlChar *)"1.0");
	if( pDoc == 0 ){
		return 0;
	}
	pDoc->encoding = xmlStrdup((const xmlChar *)(zEnc && zEnc[0] ? zEnc : "UTF-8"));
	pDoc->standalone = 1;
	Html5Normalize(pAlloc,zSrc,nSrc,&sIn);
	SyZero(&sParser,sizeof(sParser));
	sParser.zIn = (const unsigned char *)SyBlobData(&sIn);
	sParser.nIn = SyBlobLength(&sIn);
	sParser.iLine = 1;
	sParser.iCol = 1;
	sParser.pAlloc = pAlloc;
	sParser.pDoc = pDoc;
	/* The tree builder builds the full tree either way; NOIMPLIED is a pass
	 * over the result (Html5NoImpliedPost). */
	sParser.bNoImplied = (iFlags & HTML5_NOIMPLIED) != 0;
	sParser.iFlags = iFlags & ~HTML5_NOIMPLIED;
	sParser.iMode = HTML5_M_INITIAL;
	sParser.bFramesetOk = 1;
	/* A document that states no doctype at all is in quirks mode, so the flag
	 * starts SET and only a doctype the initial mode accepts can clear it --
	 * which is also why a second doctype, reaching a later mode, changes
	 * nothing. */
	sParser.bQuirks = 1;
	sParser.xErr = xErr;
	sParser.pErrUser = pErrUser;
	SySetInit(&sParser.sOpen,pAlloc,sizeof(xmlNodePtr));
	SySetInit(&sParser.sFmt,pAlloc,sizeof(xmlNodePtr));
	SySetInit(&sParser.sTmpl,pAlloc,sizeof(int));
	SySetInit(&sParser.sAttr,pAlloc,sizeof(html5_attr));
	SyBlobInit(&sParser.sName,pAlloc);
	SyBlobInit(&sParser.sBuf,pAlloc);
	SyBlobInit(&sParser.sAttrBuf,pAlloc);
	SyBlobInit(&sParser.sPubId,pAlloc);
	SyBlobInit(&sParser.sSysId,pAlloc);
	if( pCtx ){
		Html5FragmentBegin(&sParser,pCtx);
	}
	for(;;){
		int nGuard = 0;
		sParser.bHtmlRules = 0;
		Html5NextToken(&sParser);
		if( sParser.iTok == HTML5_TOK_EOF ){
			break;
		}
		/*
		 * A mode may hand the token back once per mode it walks through, and
		 * there are seven of them; the guard is what turns a rule written
		 * wrong into a refusal rather than a hang.
		 */
		while( Html5Dispatch(&sParser) && ++nGuard < 16 ){
			;
		}
		if( sParser.bCloseP ){
			xmlNodePtr pTop = Html5Top(&sParser);
			sParser.bCloseP = 0;
			/*
			 * Only if the minted `<p>` is really open: the start tag it was
			 * re-run as can still be dropped -- inside a `<select>`, or by a
			 * mode that answers end tags for itself -- and there is nothing
			 * to close then.
			 */
			if( pTop && Html5Eq((const char *)pTop->name,"p") ){
				Html5Pop(&sParser);
			}
		}
	}
	/*
	 * A document that reached the end without ever leaving the initial modes
	 * still owes its skeleton: php answers `<html><head></head><body></body>`
	 * for an empty string.
	 */
	if( pCtx == 0 || (sParser.pFloor && sParser.pHtml == sParser.pFloor) ){
		if( sParser.pHtml == 0 ){
			Html5OpenHtml(&sParser,FALSE);
		}
		if( sParser.pHead == 0 ){
			while( Html5Top(&sParser) && Html5Top(&sParser) != sParser.pHtml ){
				Html5Pop(&sParser);
			}
			Html5OpenHead(&sParser,FALSE);
		}
		/*
		 * A frameset document owes no body -- it is the one shape where the
		 * root holds `head` and a sibling that is not `body`.
		 */
		if( sParser.pHtml && Html5ChildNamed(sParser.pHtml,"body") == 0
		 && Html5ChildNamed(sParser.pHtml,"frameset") == 0 ){
			while( Html5Top(&sParser) && Html5Top(&sParser) != sParser.pHtml ){
				Html5Pop(&sParser);
			}
			Html5OpenBody(&sParser,FALSE);
		}
	}
	if( sParser.bNoImplied && pCtx == 0 ){
		Html5NoImpliedPost(&sParser);
	}
	if( iFlags & HTML5_NO_DEF_NS ){
		Html5StripForeignNs(pDoc->children);
	}
	if( pCtx == 0 ){
		PH7_Html5RegisterIds(pDoc,(xmlNodePtr)pDoc);
	}
	if( pbQuirks ){
		*pbQuirks = sParser.bQuirks;
	}
	SyBlobRelease(&sIn);
	SyBlobRelease(&sParser.sName);
	SyBlobRelease(&sParser.sBuf);
	SyBlobRelease(&sParser.sAttrBuf);
	SyBlobRelease(&sParser.sPubId);
	SyBlobRelease(&sParser.sSysId);
	SySetRelease(&sParser.sOpen);
	SySetRelease(&sParser.sFmt);
	SySetRelease(&sParser.sTmpl);
	SySetRelease(&sParser.sAttr);
	return pDoc;
}
PH7_PRIVATE xmlDocPtr PH7_Html5Parse(
	SyMemBackend *pAlloc,
	const char *zSrc,int nSrc,
	int iFlags,
	const char *zEnc,
	void (*xErr)(void *,const char *,const char *,sxu32,sxu32,sxu32),
	void *pErrUser,
	int *pbQuirks
	)
{
	return Html5Run(pAlloc,zSrc,nSrc,iFlags,zEnc,xErr,pErrUser,0,pbQuirks);
}
/*
 * php's HTML fragment parsing (innerHTML/outerHTML on an HTML document): the
 * chunk parsed for a context element given by name and namespace, with no
 * diagnostics -- php reports none here. The answer is a scratch document
 * and, through *ppFloor, the detached context stand-in holding the result;
 * the caller moves the stand-in's children out and frees both.
 */
PH7_PRIVATE xmlDocPtr PH7_Html5ParseFragment(
	SyMemBackend *pAlloc,
	const char *zSrc,int nSrc,
	const char *zCtxName,const char *zCtxHref,int bQuirks,
	xmlNodePtr *ppFloor
	)
{
	html5_ctx sCtx;
	sCtx.zName = zCtxName;
	sCtx.zHref = zCtxHref;
	sCtx.bQuirks = bQuirks;
	sCtx.ppFloor = ppFloor;
	*ppFloor = 0;
	return Html5Run(pAlloc,zSrc,nSrc,0,"UTF-8",0,0,&sCtx,0);
}
#else
/* Ensure non-empty translation unit when libxml is disabled (MSVC C4206) */
typedef int vm_dom_html5_unused;
#endif /* PH7_ENABLE_LIBXML */

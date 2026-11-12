--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A Dom\HTMLDocument is an HTML document node, type 13
--DESCRIPTION--
php builds a Dom\HTMLDocument's tree on an HTML document, so its nodeType --
read from the document, from its root's parentNode, or from any node's
ownerDocument -- is XML_HTML_DOCUMENT_NODE (13), as a DOMDocument that
loadHTML() filled has always been; a Dom\XMLDocument, and a node imported
into one, stay 9. Here the HTML tree sat on an XML document and answered 9,
so a walk keyed on the constant missed the root.
--FILE--
<?php
$d = new DOMDocument; @$d->loadHTML("<p>x</p>"); var_dump($d->nodeType, $d->documentElement->parentNode->nodeType);
$e = new DOMDocument; $e->loadXML("<r/>"); var_dump($e->nodeType);
$f = new DOMDocument; var_dump($f->nodeType);
$g = new DOMDocument; @$g->loadHTML("<p>x</p>"); $g->loadXML("<r/>"); var_dump($g->nodeType);
$h = Dom\HTMLDocument::createFromString("<p>x</p>", LIBXML_NOERROR); var_dump($h->nodeType, $h->documentElement->parentNode->nodeType, $h->firstChild->ownerDocument->nodeType);
$i = Dom\HTMLDocument::createEmpty(); $x = Dom\XMLDocument::createEmpty(); $n = $x->importNode($i->createElement("a")); var_dump($n->ownerDocument->nodeType);
--EXPECT--
int(13)
int(13)
int(9)
int(9)
int(9)
int(13)
int(13)
int(13)
int(9)

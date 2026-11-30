--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
XPath's namespace axis over a Dom\XMLDocument finds only the xml binding on each element
--FILE--
<?php
/* php's modern tree keeps every `xmlns` declaration as an ATTRIBUTE, so the
 * namespace axis libxml walks finds no declaration anywhere -- only the
 * implicit `xml` binding each element has. A query whose result would hold
 * those nodes is refused; a count, a string or a boolean over the axis is
 * answered, and says so. The 2004 DOMDocument tree still has declarations. */
$src = '<r xmlns="urn:d" xmlns:p="urn:p" a="1" p:b="2"><p:c xmlns:q="urn:q" q:x="3"><e xmlns="urn:e" q:y="4"/><p:f/></p:c></r>';
$d = Dom\XMLDocument::createFromString($src);
$x = new Dom\XPath($d);
$x->registerNamespace('e', 'urn:e');
foreach (['count(/*/namespace::*)', 'count(//namespace::*)', 'count(//e:e/namespace::*)',
	'count(//e:e/ancestor-or-self::*/namespace::*)', 'name(/*/namespace::*[1])',
	'string(/*/namespace::*[1])', 'string(//p:c/namespace::q)', 'boolean(//namespace::p)',
	'count(//@*)', 'count(//@*[namespace-uri()="http://www.w3.org/2000/xmlns/"])'] as $q) {
	echo $q, ' => ', var_export($x->evaluate($q), true), "\n";
}
try {
	$x->query('/*/namespace::*');
} catch (DOMException $e) {
	echo get_class($e), ': ', $e->getMessage(), "\n";
}

/* A PHP callback runs with the tree as the program sees it, and an XPath
 * evaluated from inside it sees what the outer one does. */
$x->registerNamespace('php', 'http://php.net/xpath');
$x->registerPhpFunctions();
function axisInsideCallback($nodes) {
	$n = $nodes[0];
	$y = new Dom\XPath($n->ownerDocument);
	return $n->nodeName . '|' . implode(',', $n->getAttributeNames()) . '|'
		. $n->lookupNamespaceURI('q') . '|' . $y->evaluate('count(//namespace::*)');
}
echo $x->evaluate('string(php:function("axisInsideCallback", //p:c))'), "\n";
echo $x->evaluate('count(//namespace::*)'), "\n";
echo $d->saveXml(), "\n";

$h = Dom\HTMLDocument::createFromString('<!doctype html><body><svg xmlns:xlink="http://www.w3.org/1999/xlink"><a xlink:href="#x"/></svg>', LIBXML_NOERROR);
echo 'html: ', (new Dom\XPath($h))->evaluate('count(//namespace::*)'), "\n";

$o = new DOMDocument;
$o->loadXML($src);
$ox = new DOMXPath($o);
echo '2004: ', $ox->evaluate('count(//namespace::*)'), "\n";
foreach ($ox->query('/*/namespace::*') as $n) {
	echo '2004 node: ', $n->nodeName, "\n";
}
--EXPECT--
count(/*/namespace::*) => 1.0
count(//namespace::*) => 4.0
count(//e:e/namespace::*) => 1.0
count(//e:e/ancestor-or-self::*/namespace::*) => 3.0
name(/*/namespace::*[1]) => 'xml'
string(/*/namespace::*[1]) => 'http://www.w3.org/XML/1998/namespace'
string(//p:c/namespace::q) => ''
boolean(//namespace::p) => false
count(//@*) => 8.0
count(//@*[namespace-uri()="http://www.w3.org/2000/xmlns/"]) => 4.0
DOMException: The namespace axis is not well-defined in the living DOM specification. Use Dom\Element::getInScopeNamespaces() or Dom\Element::getDescendantNamespaces() instead.
p:c|xmlns:q,q:x|urn:q|4
4
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:d" xmlns:p="urn:p" a="1" p:b="2"><p:c xmlns:q="urn:q" q:x="3"><e xmlns="urn:e" q:y="4"/><p:f/></p:c></r>
html: 5
2004: 15
2004 node: xmlns:xml
2004 node: xmlns:p
2004 node: xmlns

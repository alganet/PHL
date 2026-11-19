--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php 8.4's tree locates a namespace by the DOM standard: an element's own binding, then the declarations it spells, then its parent; the bindings a factory or the HTML parser minted are not declarations
--SKIPIF--
<?php
if (!class_exists('Dom\XMLDocument')) {
    die("skip this build has no Dom\\XMLDocument\n");
}
--FILE--
<?php
$d = Dom\XMLDocument::createFromString('<r xmlns:s="urn:s"><k xmlns="urn:d"/></r>');
$r = $d->documentElement;
$c = $d->createElementNS('urn:q', 'q:c');
$r->appendChild($c);
$c->setAttributeNS('urn:p', 'p:z', 'v');
$e = $d->createElement('e');
$c->appendChild($e);
foreach (['s', 'q', 'p', null, 'xml', 'xmlns', 'XML', ''] as $p) {
    echo var_export($p, true), ': ';
    var_dump($e->lookupNamespaceURI($p), $c->getAttributeNode('p:z')->lookupNamespaceURI($p));
}
var_dump($r->firstChild->lookupNamespaceURI(null));
$r->setAttributeNS('http://www.w3.org/2000/xmlns/', 'xmlns:p', '');
var_dump($e->lookupNamespaceURI('p'));
$r->setAttributeNS('http://www.w3.org/2000/xmlns/', 'xmlns:w', 'urn:w');
var_dump($e->lookupNamespaceURI('w'), $e->lookupPrefix('urn:w'), $e->lookupPrefix('urn:p'), $e->isDefaultNamespace('urn:d'));
$f = $d->createDocumentFragment(); $f->appendChild($d->createElementNS('urn:x','x:y'));
var_dump($f->lookupNamespaceURI('x'), $d->lookupNamespaceURI('s'), $d->doctype);
$o = new DOMDocument; $o->loadXML('<r xmlns:s="urn:s"/>'); $y = $o->createElementNS('urn:q','q:c'); $o->documentElement->appendChild($y); $y->setAttributeNS('urn:p','p:z','v');
var_dump($y->lookupNamespaceURI('p'), $y->lookupNamespaceURI('s'));
$h = Dom\HTMLDocument::createFromString('<p>x</p><svg><g xlink:href="#a"/></svg><math><mi>y</mi></math><!--c-->', LIBXML_NOERROR);
$g = $h->querySelector('g'); $mi = $h->querySelector('mi'); $p = $h->querySelector('p');
foreach ([null, 'xlink', 'svg', 'xml'] as $q) {
    echo var_export($q, true), ': '; var_dump($g->lookupNamespaceURI($q), $p->lookupNamespaceURI($q), $mi->lookupNamespaceURI($q), $h->lookupNamespaceURI($q));
}
var_dump($g->getAttributeNode('xlink:href')->lookupNamespaceURI('xlink'));
foreach (['http://www.w3.org/1999/xlink', 'http://www.w3.org/2000/svg', 'http://www.w3.org/1999/xhtml'] as $u) {
    var_dump($g->lookupPrefix($u), $g->isDefaultNamespace($u), $p->isDefaultNamespace($u), $h->lookupPrefix($u));
}
$x = Dom\XMLDocument::createFromString('<!--top--><r xmlns="urn:d" xmlns:a="urn:a" xmlns:b="urn:a"><k xmlns=""><t/></k><a:z/></r><?pi x?>');
$k = $x->documentElement->firstChild; $t = $k->firstChild;
var_dump($t->lookupNamespaceURI(null), $t->isDefaultNamespace(''), $t->isDefaultNamespace(null), $t->isDefaultNamespace('urn:d'));
var_dump($t->lookupPrefix('urn:a'), $x->documentElement->lastChild->lookupPrefix('urn:a'), $x->lastChild->lookupNamespaceURI('a'));
var_dump($x->lookupPrefix('urn:d'), $x->documentElement->lookupNamespaceURI(''), $x->doctype?->lookupPrefix('urn:a'));
$a = $x->createAttributeNS('urn:q', 'q:w'); var_dump($a->lookupNamespaceURI('q'), $a->lookupPrefix('urn:q'));
$x->documentElement->setAttributeNode($a); var_dump($a->lookupNamespaceURI('q'), $a->lookupPrefix('urn:q'), $x->documentElement->lookupPrefix('urn:q'));
$e = $x->createElementNS('urn:n', 'n:e'); var_dump($e->lookupNamespaceURI('n'), $e->lookupPrefix('urn:n'), $e->isDefaultNamespace('urn:n'));
$tx = $x->createTextNode('t'); $e->appendChild($tx); var_dump($tx->lookupNamespaceURI('n'), $tx->lookupPrefix('urn:n'));
--EXPECT--
's': string(5) "urn:s"
string(5) "urn:s"
'q': string(5) "urn:q"
string(5) "urn:q"
'p': NULL
NULL
NULL: NULL
NULL
'xml': string(36) "http://www.w3.org/XML/1998/namespace"
string(36) "http://www.w3.org/XML/1998/namespace"
'xmlns': string(29) "http://www.w3.org/2000/xmlns/"
string(29) "http://www.w3.org/2000/xmlns/"
'XML': string(36) "http://www.w3.org/XML/1998/namespace"
string(36) "http://www.w3.org/XML/1998/namespace"
'': NULL
NULL
string(5) "urn:d"
NULL
string(5) "urn:w"
string(1) "w"
NULL
bool(false)
NULL
string(5) "urn:s"
NULL
string(5) "urn:p"
string(5) "urn:s"
NULL: string(26) "http://www.w3.org/2000/svg"
string(28) "http://www.w3.org/1999/xhtml"
string(34) "http://www.w3.org/1998/Math/MathML"
string(28) "http://www.w3.org/1999/xhtml"
'xlink': NULL
NULL
NULL
NULL
'svg': NULL
NULL
NULL
NULL
'xml': string(36) "http://www.w3.org/XML/1998/namespace"
string(36) "http://www.w3.org/XML/1998/namespace"
string(36) "http://www.w3.org/XML/1998/namespace"
string(36) "http://www.w3.org/XML/1998/namespace"
NULL
NULL
bool(false)
bool(false)
NULL
NULL
bool(true)
bool(false)
NULL
NULL
bool(false)
bool(true)
NULL
NULL
bool(true)
bool(true)
bool(false)
string(1) "a"
string(1) "a"
NULL
NULL
string(5) "urn:d"
NULL
NULL
NULL
NULL
NULL
NULL
string(5) "urn:n"
string(1) "n"
bool(false)
string(5) "urn:n"
string(1) "n"

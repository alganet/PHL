--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
a binding php 8.4's tree mints to name an element (Dom\Implementation::createDocument's root, the svg title the title writer adds) is no xmlns attribute: not on the map, not in getInScopeNamespaces(), and written only where the serializer needs it
--SKIPIF--
<?php
if (!class_exists('Dom\XMLDocument')) {
    die("skip this build has no Dom\\XMLDocument\n");
}
--FILE--
<?php
echo "== is\n";
(function () {
function ns($el) { $o = []; foreach ($el->getInScopeNamespaces() as $i) $o[] = ($i->prefix ?? '_') . '=' . $i->namespaceURI; return implode(' ', $o); }
function dns($el) { $o = []; foreach ($el->getDescendantNamespaces() as $i) $o[] = ($i->prefix ?? '_') . '=' . $i->namespaceURI . '@' . $i->element->nodeName; return implode(' ', $o); }
$d = Dom\XMLDocument::createFromString('<r xmlns="urn:d" xmlns:a="urn:a"><a:c xmlns:b="urn:b"/></r>');
$r = $d->documentElement;
$e = $r->appendChild($d->createElementNS('urn:x', 'p:e'));
$e->setAttributeNS('urn:q', 'q:k', '1');
$e->setAttributeNS('http://www.w3.org/2000/xmlns/', 'xmlns:w', 'urn:w');
echo ns($r), "\n", ns($r->firstChild), "\n", ns($e), "\n", dns($r), "\n";
$h = Dom\HTMLDocument::createFromString('<p>x</p><svg><g xlink:href="#a"/></svg>', LIBXML_NOERROR);
echo ns($h->querySelector('g')), "|", ns($h->body), "|", dns($h->documentElement), "\n";
$t = Dom\XMLDocument::createFromString('<svg:svg xmlns:svg="http://www.w3.org/2000/svg"/>'); $t->title = 'x';
echo ns($t->documentElement->firstChild), "\n";
})();
echo "== cd2\n";
(function () {
$impl = new Dom\Implementation;
foreach ([['urn:x','p:r'], ['urn:x','r']] as [$u, $q]) {
    $d = $impl->createDocument($u, $q);
    $r = $d->documentElement;
    var_dump(count($r->attributes), $r->hasAttribute('xmlns:p'), $r->hasAttribute('xmlns'), $r->lookupNamespaceURI('p'), $r->lookupNamespaceURI(null));
    echo $d->saveXml(), "\n";
    $c = $r->appendChild($d->createElementNS('urn:x', 'q:c'));
    echo $d->saveXml(), "\n";
    foreach ($r->getInScopeNamespaces() as $i) echo $i->prefix ?? '_', '=', $i->namespaceURI, "\n";
}
})();
echo "== title\n";
$dom = Dom\XMLDocument::createFromString('<svg:svg xmlns:svg="http://www.w3.org/2000/svg"/>');
$dom->title = "test";
echo $dom->saveXML(), "\n";
$t = $dom->documentElement->firstElementChild;
var_dump($t->prefix, $t->namespaceURI, count($t->attributes), $t->lookupNamespaceURI(null));
--EXPECT--
== is
_=urn:d a=urn:a
_=urn:d a=urn:a b=urn:b
_=urn:d a=urn:a w=urn:w
_=urn:d@r a=urn:a@r _=urn:d@a:c a=urn:a@a:c b=urn:b@a:c _=urn:d@p:e a=urn:a@p:e w=urn:w@p:e
||
svg=http://www.w3.org/2000/svg
== cd2
int(0)
bool(false)
bool(false)
string(5) "urn:x"
NULL
<?xml version="1.0" encoding="UTF-8"?>
<p:r xmlns:p="urn:x"/>
<?xml version="1.0" encoding="UTF-8"?>
<p:r xmlns:p="urn:x"><p:c/></p:r>
int(0)
bool(false)
bool(false)
NULL
string(5) "urn:x"
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:x"/>
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:x"><c/></r>
== title
<?xml version="1.0" encoding="UTF-8"?>
<svg:svg xmlns:svg="http://www.w3.org/2000/svg"><svg:title>test</svg:title></svg:svg>
NULL
string(26) "http://www.w3.org/2000/svg"
int(0)
string(26) "http://www.w3.org/2000/svg"

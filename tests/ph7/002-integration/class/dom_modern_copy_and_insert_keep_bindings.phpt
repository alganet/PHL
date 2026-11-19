--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php 8.4's tree keeps each node's prefix and URI through an insertion, an importNode() and a clone: a descendant's own declaration stays on it, an attribute's binding survives the copy, and no default: prefix is invented
--SKIPIF--
<?php
if (!class_exists('Dom\XMLDocument')) {
    die("skip this build has no Dom\\XMLDocument\n");
}
--FILE--
<?php
echo "== im2\n";
(function () {
$d = Dom\XMLDocument::createFromString('<root/>');
$d->documentElement->setAttributeNS('urn:a', 'a:attr', 'v');
$n = Dom\XMLDocument::createEmpty();
$i = $n->importNode($d->documentElement, true);
echo $n->saveXml($i), "\n";
var_dump($i->attributes[0]->prefix, $i->attributes[0]->namespaceURI, $i->attributes[0]->name);
$n->append($i);
echo $n->saveXml($i), "\n";
var_dump($i->attributes[0]->prefix, $i->attributes[0]->namespaceURI, $i->attributes[0]->name);
$o = new DOMDocument; $o->loadXML('<root/>'); $o->documentElement->setAttributeNS('urn:a','a:attr','v');
$o2 = new DOMDocument; $o2->appendChild($o2->importNode($o->documentElement, true)); echo $o2->saveXML($o2->documentElement), "\n";
})();
echo "== im3\n";
(function () {
$d = Dom\XMLDocument::createFromString('<root/>');
$b = $d->createElementNS('urn:b', 'b:child');
$d->documentElement->appendChild($b);
$b->appendChild($d->createElementNS('urn:c', 'c:child'));
$n = Dom\XMLDocument::createEmpty();
$i = $n->importNode($d->documentElement, true);
echo $n->saveXml($i), "\n";
$n->append($i);
echo $n->saveXml($i), "\n";
$k = $d->documentElement->cloneNode(true);
echo $d->saveXml($k), "\n";
$d2 = Dom\XMLDocument::createFromString('<root/>');
$d2->documentElement->append($d2->importNode($b, true));
echo $d2->saveXml(), "\n";
})();
echo "== im4\n";
(function () {
$d = Dom\XMLDocument::createFromString('<root/>');
$b = $d->createElementNS('urn:b', 'b:child');
$b->appendChild($d->createElementNS('urn:c', 'c:child'));
echo $d->saveXml($b), "\n";
$d->documentElement->appendChild($b);
echo $d->saveXml(), "\n";
$e = $d->createElementNS('urn:e', 'e:x');
$e->appendChild($d->createElementNS('urn:f', 'f:y'));
$d->documentElement->append($e);
echo $d->saveXml(), "\n";
$k = $d->documentElement->cloneNode(true);
$d->documentElement->append($k);
echo $d->saveXml(), "\n";
})();
echo "== cl\n";
(function () {
$d = Dom\XMLDocument::createFromString('<root xmlns:z="urn:a"><k/></root>');
$r = $d->documentElement;
$r->setAttributeNS('urn:a', 'a:attr', 'v');
$r->firstChild->setAttributeNS('urn:q', 'q:w', '1');
$c = $r->cloneNode(true);
echo $d->saveXml($c), "\n";
$c2 = $r->firstChild->cloneNode(false);
echo $d->saveXml($c2), "\n";
var_dump($c2->attributes[0]->name, $c2->attributes[0]->namespaceURI);
$n = Dom\XMLDocument::createFromString('<x xmlns:a="urn:other"/>');
$ia = $n->importNode($r->getAttributeNodeNS('urn:a', 'attr'));
var_dump($ia->name, $ia->prefix, $ia->namespaceURI);
$n->documentElement->setAttributeNodeNS($ia);
echo $n->saveXml(), "\n";
$ie = $n->importNode($r->firstChild);
var_dump($ie->attributes[0]->name, $ie->attributes[0]->namespaceURI);
$n->documentElement->append($ie);
echo $n->saveXml(), "\n";
$e0 = Dom\XMLDocument::createEmpty();
$ia2 = $e0->importNode($r->getAttributeNodeNS('urn:q', 'w') ?? $r->firstChild->getAttributeNodeNS('urn:q','w'));
var_dump($ia2->name, $ia2->namespaceURI);
})();
echo "== cle\n";
(function () {
$d = Dom\XMLDocument::createFromString('<root/>');
$e = $d->createElementNS('urn:x', 'e');
$e->appendChild($d->createElementNS('urn:y', 'f'));
$d->documentElement->append($e);
echo $d->saveXml(), "\n";
echo $d->saveXml($e->cloneNode(true)), "\n";
$n = Dom\XMLDocument::createEmpty();
$i = $n->importNode($e, true);
echo $n->saveXml($i), "\n";
$n->append($i);
echo $n->saveXml(), "\n";
var_dump($i->prefix, $i->namespaceURI, $i->firstChild->namespaceURI);
})();
echo "== insert\n";
(function () {
function show($d, $label) { echo str_pad($label, 6), $d->saveXml($d->documentElement), "\n"; }
// 2 prefixed element under same prefix+URI declaration
$d = Dom\XMLDocument::createFromString('<r xmlns:p="urn:u"/>');
$d->documentElement->appendChild($d->createElementNS('urn:u', 'p:y')); show($d, '2');
// 3 moving a node out of the ancestor that declares its prefix
$d = Dom\XMLDocument::createFromString('<r><a xmlns:p="urn:u"><p:b/></a><c/></r>');
$b = $d->getElementsByTagName('p:b')[0]; $d->documentElement->lastChild->appendChild($b); show($d, '3');
$d->documentElement->removeChild($d->documentElement->firstChild); show($d, '3b');
// 4 a parsed subtree with nested declarations, moved
$d = Dom\XMLDocument::createFromString('<r><a><x:b xmlns:x="urn:ux"><y:c xmlns:y="urn:uy"/></x:b></a><z/></r>');
$d->documentElement->lastChild->appendChild($d->documentElement->firstChild->firstChild); show($d, '4');
// 6 attribute with factory binding moved with element
$d = Dom\XMLDocument::createFromString('<r><a/><b/></r>');
$a = $d->documentElement->firstChild; $a->setAttributeNS('urn:ua', 'q:k', '1');
$d->documentElement->lastChild->appendChild($a); show($d, '6');
// 7 fragment
$d = Dom\XMLDocument::createFromString('<r xmlns:p="urn:u"/>');
$f = $d->createDocumentFragment(); $f->appendChild($d->createElementNS('urn:u','p:y'))->appendChild($d->createElementNS('urn:v','q:z'));
$d->documentElement->appendChild($f); show($d, '7');
// 8 default namespace subtree into a default namespace
$d = Dom\XMLDocument::createFromString('<r xmlns="urn:u"><s/></r>');
$n = $d->createElementNS('urn:w', 'n'); $n->appendChild($d->createElementNS('urn:u', 'm')); $d->documentElement->appendChild($n); show($d, '8');
foreach ([$d->documentElement->lastChild, $d->documentElement->lastChild->firstChild] as $el) var_dump($el->namespaceURI, $el->prefix);
})();
--EXPECT--
== im2
<root xmlns:a="urn:a" a:attr="v"/>
string(1) "a"
string(5) "urn:a"
string(6) "a:attr"
<root xmlns:a="urn:a" a:attr="v"/>
string(1) "a"
string(5) "urn:a"
string(6) "a:attr"
<root xmlns:a="urn:a" a:attr="v"/>
== im3
<root><b:child xmlns:b="urn:b"><c:child xmlns:c="urn:c"/></b:child></root>
<root><b:child xmlns:b="urn:b"><c:child xmlns:c="urn:c"/></b:child></root>
<root><b:child xmlns:b="urn:b"><c:child xmlns:c="urn:c"/></b:child></root>
<?xml version="1.0" encoding="UTF-8"?>
<root><b:child xmlns:b="urn:b"><c:child xmlns:c="urn:c"/></b:child></root>
== im4
<b:child xmlns:b="urn:b"><c:child xmlns:c="urn:c"/></b:child>
<?xml version="1.0" encoding="UTF-8"?>
<root><b:child xmlns:b="urn:b"><c:child xmlns:c="urn:c"/></b:child></root>
<?xml version="1.0" encoding="UTF-8"?>
<root><b:child xmlns:b="urn:b"><c:child xmlns:c="urn:c"/></b:child><e:x xmlns:e="urn:e"><f:y xmlns:f="urn:f"/></e:x></root>
<?xml version="1.0" encoding="UTF-8"?>
<root><b:child xmlns:b="urn:b"><c:child xmlns:c="urn:c"/></b:child><e:x xmlns:e="urn:e"><f:y xmlns:f="urn:f"/></e:x><root><b:child xmlns:b="urn:b"><c:child xmlns:c="urn:c"/></b:child><e:x xmlns:e="urn:e"><f:y xmlns:f="urn:f"/></e:x></root></root>
== cl
<root xmlns:z="urn:a" z:attr="v"><k xmlns:q="urn:q" q:w="1"/></root>
<k xmlns:q="urn:q" q:w="1"/>
string(3) "q:w"
string(5) "urn:q"
string(6) "a:attr"
string(1) "a"
string(5) "urn:a"
<?xml version="1.0" encoding="UTF-8"?>
<x xmlns:a="urn:other" xmlns:ns1="urn:a" ns1:attr="v"/>
string(3) "q:w"
string(5) "urn:q"
<?xml version="1.0" encoding="UTF-8"?>
<x xmlns:a="urn:other" xmlns:ns1="urn:a" ns1:attr="v"><k xmlns:q="urn:q" q:w="1"/></x>
string(3) "q:w"
string(5) "urn:q"
== cle
<?xml version="1.0" encoding="UTF-8"?>
<root><e xmlns="urn:x"><f xmlns="urn:y"/></e></root>
<e xmlns="urn:x"><f xmlns="urn:y"/></e>
<e xmlns="urn:x"><f xmlns="urn:y"/></e>
<?xml version="1.0" encoding="UTF-8"?>
<e xmlns="urn:x"><f xmlns="urn:y"/></e>
NULL
string(5) "urn:x"
string(5) "urn:y"
== insert
2     <r xmlns:p="urn:u"><p:y/></r>
3     <r><a xmlns:p="urn:u"/><c><p:b xmlns:p="urn:u"/></c></r>
3b    <r><c><p:b xmlns:p="urn:u"/></c></r>
4     <r><a/><z><x:b xmlns:x="urn:ux"><y:c xmlns:y="urn:uy"/></x:b></z></r>
6     <r><b><a xmlns:q="urn:ua" q:k="1"/></b></r>
7     <r xmlns:p="urn:u"><p:y><q:z xmlns:q="urn:v"/></p:y></r>
8     <r xmlns="urn:u"><s/><n xmlns="urn:w"><m xmlns="urn:u"/></n></r>
string(5) "urn:w"
NULL
string(5) "urn:u"
NULL

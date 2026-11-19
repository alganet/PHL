--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php 8.4's saveXml picks an element's prefix as php's serializer does (the inherited default, then a prefix the map holds for the URI, then its own or a generated one), and rename() keeps the prefix and URI it was given when the element's own xmlns attribute binds that prefix elsewhere
--SKIPIF--
<?php
if (!class_exists('Dom\XMLDocument')) {
    die("skip this build has no Dom\\XMLDocument\n");
}
--FILE--
<?php
echo "== rn\n";
(function () {
function ns($el) { $o = []; foreach ($el->getInScopeNamespaces() as $i) $o[] = ($i->prefix ?? '_') . '=' . $i->namespaceURI; return implode(' ', $o); }
$d = Dom\XMLDocument::createEmpty();
$r = $d->appendChild($d->createElementNS('urn:p', 'p:r'));
$c = $r->appendChild($d->createElementNS('urn:p', 'p:c'));
echo $d->saveXml($r), "\n";
$r->rename('urn:q', 'p:r');
echo $d->saveXml($r), "\n";
var_dump($r->namespaceURI, $c->namespaceURI, $c->lookupNamespaceURI('p'), $r->lookupNamespaceURI('p'));
echo ns($r), ' | ', ns($c), "\n";
$r->rename('urn:p', 'p:r');
echo $d->saveXml($r), "\n";
$x = Dom\XMLDocument::createFromString('<r xmlns:a="urn:a" a:k="1"><c/></r>');
$e = $x->documentElement;
$e->rename('urn:z', 'a:r');
echo $x->saveXml($e), "\n";
var_dump($e->namespaceURI, $e->prefix, $e->lookupNamespaceURI('a'), $e->getAttribute('xmlns:a'));
echo ns($e), "\n";
$e->firstChild->rename('urn:z', 'a:c');
echo $x->saveXml($e), "\n";
$e->rename(null, 'r');
echo $x->saveXml($e), "\n";
$y = Dom\XMLDocument::createFromString('<r xmlns="urn:d"><c/></r>');
$y->documentElement->rename('urn:e', 'r');
echo $y->saveXml(), "\n";
$y->documentElement->firstChild->rename('urn:d', 'q:c');
echo $y->saveXml(), "\n";
})();
echo "== sr\n";
(function () {
$cases = [];
// element p:x in urn:d under a default urn:d
$d = Dom\XMLDocument::createFromString('<r xmlns="urn:d"/>');
$d->documentElement->appendChild($d->createElementNS('urn:d', 'p:x'));
echo $d->saveXml($d->documentElement), "\n";
// unprefixed y (urn:u) under xmlns:p=urn:u
$d = Dom\XMLDocument::createFromString('<r xmlns:p="urn:u"/>');
$d->documentElement->appendChild($d->createElementNS('urn:u', 'y'));
echo $d->saveXml($d->documentElement), "\n";
// two prefixes bind the URI; element asks for the second / a third
$d = Dom\XMLDocument::createFromString('<r xmlns:a="urn:u" xmlns:b="urn:u"/>');
$d->documentElement->appendChild($d->createElementNS('urn:u', 'b:y'));
$d->documentElement->appendChild($d->createElementNS('urn:u', 'c:y'));
$d->documentElement->appendChild($d->createElementNS('urn:u', 'z'));
echo $d->saveXml($d->documentElement), "\n";
// prefix bound by parent to other URI
$d = Dom\XMLDocument::createFromString('<r xmlns:a="urn:a"/>');
$d->documentElement->appendChild($d->createElementNS('urn:z', 'a:y'))->appendChild($d->createElementNS('urn:z', 'a:w'));
echo $d->saveXml($d->documentElement), "\n";
// default changes
$d = Dom\XMLDocument::createFromString('<r xmlns="urn:d"><c/></r>');
$d->documentElement->appendChild($d->createElementNS(null, 'n'))->appendChild($d->createElementNS('urn:d', 'm'));
echo $d->saveXml($d->documentElement), "\n";
// dump of a subtree whose binding is above
$d = Dom\XMLDocument::createFromString('<r xmlns:p="urn:p" xmlns="urn:d"><p:a><b/></p:a></r>');
echo $d->saveXml($d->documentElement->firstChild), "\n";
echo $d->saveXml($d->documentElement->firstChild->firstChild), "\n";
})();
echo "== c15\n";
(function () {
$d = Dom\XMLDocument::createFromString('<r xmlns:p="urn:u"/>');
$d->documentElement->appendChild($d->createElementNS('urn:u', 'y'));
echo $d->saveXml($d->documentElement), "\n";
$d = Dom\XMLDocument::createFromString('<r xmlns:p="urn:u1"/>');
$e = $d->createElementNS('urn:u2', 'p:y'); $e->setAttributeNS('urn:u1', 'p:k', 'v'); $d->documentElement->appendChild($e);
echo $d->saveXml($d->documentElement), "\n";
})();
--EXPECT--
== rn
<p:r xmlns:p="urn:p"><p:c/></p:r>
<p:r xmlns:p="urn:q"><p:c xmlns:p="urn:p"/></p:r>
string(5) "urn:q"
string(5) "urn:p"
string(5) "urn:p"
string(5) "urn:q"
 | 
<p:r xmlns:p="urn:p"><p:c/></p:r>
<ns1:r xmlns:ns1="urn:z" xmlns:a="urn:a" a:k="1"><c/></ns1:r>
string(5) "urn:z"
string(1) "a"
string(5) "urn:z"
string(5) "urn:a"
a=urn:a
<ns1:r xmlns:ns1="urn:z" xmlns:a="urn:a" a:k="1"><ns1:c/></ns1:r>
<r xmlns:a="urn:a" a:k="1"><a:c xmlns:a="urn:z"/></r>
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:e"><c xmlns="urn:d"/></r>
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:e"><q:c xmlns:q="urn:d"/></r>
== sr
<r xmlns="urn:d"><x/></r>
<r xmlns:p="urn:u"><p:y/></r>
<r xmlns:a="urn:u" xmlns:b="urn:u"><b:y/><b:y/><b:z/></r>
<r xmlns:a="urn:a"><a:y xmlns:a="urn:z"><a:w/></a:y></r>
<r xmlns="urn:d"><c/><n xmlns=""><m xmlns="urn:d"/></n></r>
<p:a xmlns:p="urn:p"><b xmlns="urn:d"/></p:a>
<b xmlns="urn:d"/>
== c15
<r xmlns:p="urn:u"><p:y/></r>
<r xmlns:p="urn:u1"><p:y xmlns:p="urn:u2" xmlns:ns1="urn:u1" ns1:k="v"/></r>

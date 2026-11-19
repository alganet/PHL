--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php 8.4's setAttributeNode() adopts a free attribute of another document, keeping its prefix and URI and outliving that document, and refuses one another element owns
--SKIPIF--
<?php
if (!class_exists('Dom\XMLDocument')) {
    die("skip this build has no Dom\\XMLDocument\n");
}
--FILE--
<?php
$d1 = Dom\XMLDocument::createFromString('<r xmlns:a="urn:a"><c/></r>');
$r = $d1->documentElement;
$d2 = Dom\XMLDocument::createFromString('<x xmlns:a="urn:z" a:k="9" id="i"/>');
$owned = $d2->documentElement->getAttributeNodeNS('urn:z', 'k');
try { $r->setAttributeNode($owned); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
$d3 = Dom\XMLDocument::createEmpty();
$free = $d3->createAttributeNS('urn:q', 'a:k'); $free->value = 'v';
var_dump($r->setAttributeNodeNS($free), $free->ownerDocument === $d1, $free->prefix, $free->namespaceURI);
$d4 = Dom\HTMLDocument::createEmpty();
$id = $d4->createAttribute('id'); $id->value = 'z';
$h = Dom\HTMLDocument::createFromString('<p>x</p>', LIBXML_NOERROR);
$h->body->setAttributeNode($id);
unset($d2, $d3, $d4);
var_dump($h->getElementById('z')?->nodeName);
$d5 = Dom\XMLDocument::createFromString('<y xmlns:a="urn:w"/>');
$fa = $d5->createAttributeNS('urn:w', 'a:m'); $fa->value = '1';
$ad = $d1->adoptNode($fa);
unset($d5);
var_dump($ad->prefix, $ad->namespaceURI, $ad->ownerDocument === $d1);
$r->firstChild->setAttributeNode($ad);
echo $d1->saveXml(), "\n";
foreach ($r->attributes as $a) echo $a->name, '=', $a->value, ' ', $a->namespaceURI, "\n";
--EXPECT--
DOMException: Inuse Attribute Error
NULL
bool(true)
string(1) "a"
string(5) "urn:q"
string(4) "BODY"
string(1) "a"
string(5) "urn:w"
bool(true)
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns:a="urn:a" xmlns:ns1="urn:q" ns1:k="v"><c xmlns:a="urn:w" a:m="1"/></r>
xmlns:a=urn:a http://www.w3.org/2000/xmlns/
a:k=v urn:q

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
a declaration SimpleXML writes into php 8.4's tree is no attribute there: lookups and the attribute map do not see it, and saveXml writes it only where a node needs it
--SKIPIF--
<?php
if (!class_exists('Dom\XMLDocument') || !function_exists('simplexml_import_dom')) {
    die("skip this build has no Dom\\XMLDocument or SimpleXML\n");
}
--FILE--
<?php
$dom = Dom\XMLDocument::createFromString('<root xmlns="urn:d"><k/></root>');
$sxe = simplexml_import_dom($dom);
$sxe->addAttribute('a:attr', 'value', 'urn:a');
$c = $sxe->addChild('b:child', 'v', 'urn:b');
$e = $sxe->addChild('e', 'w', '');
$f = $sxe->addChild('p:f', 'w', '');
$r = $dom->documentElement;
foreach ($r->attributes as $at) echo $at->name, '=', $at->value, "\n";
var_dump(count($r->attributes), $r->hasAttribute('xmlns:a'), $r->getAttribute('xmlns'));
foreach ($r->childNodes as $ch) { if ($ch instanceof Dom\Element) { echo $ch->nodeName, ' ', var_export($ch->namespaceURI, true), ' attrs=', count($ch->attributes), ' a=', var_export($ch->lookupNamespaceURI('a'), true), ' b=', var_export($ch->lookupNamespaceURI('b'), true), ' def=', var_export($ch->lookupNamespaceURI(null), true), "\n"; } }
var_dump($r->lookupPrefix('urn:a'), $r->isDefaultNamespace('urn:d'));
echo $dom->saveXml(), "\n";
$o = new DOMDocument; $o->loadXML('<root/>'); $s2 = simplexml_import_dom($o); $s2->addAttribute('a:attr','v','urn:a'); $s2->addChild('b:c','v','urn:b');
var_dump($o->documentElement->lookupNamespaceURI('a'), $o->documentElement->hasAttribute('xmlns:a'), $o->documentElement->firstChild->lookupNamespaceURI('b'));
echo $o->saveXML();
--EXPECT--
xmlns=urn:d
a:attr=value
int(2)
bool(false)
string(5) "urn:d"
k 'urn:d' attrs=0 a=NULL b=NULL def='urn:d'
b:child 'urn:b' attrs=0 a=NULL b='urn:b' def='urn:d'
e NULL attrs=0 a=NULL b=NULL def='urn:d'
f NULL attrs=0 a=NULL b=NULL def='urn:d'
NULL
bool(true)
<?xml version="1.0" encoding="UTF-8"?>
<root xmlns="urn:d" xmlns:a="urn:a" a:attr="value"><k/><b:child xmlns:b="urn:b">v</b:child><e xmlns="">w</e><f xmlns="">w</f></root>
string(5) "urn:a"
bool(true)
string(5) "urn:b"
<?xml version="1.0"?>
<root xmlns:a="urn:a" a:attr="v"><b:c xmlns:b="urn:b">v</b:c></root>

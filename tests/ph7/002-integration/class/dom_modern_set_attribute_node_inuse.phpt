--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
setAttributeNode() on a modern element refuses an attribute another element owns
--DESCRIPTION--
php 8.4's tree answers the Inuse Attribute Error (code 10) when
setAttributeNode() or setAttributeNodeNS() is handed an attribute still
attached to another element; DOMDocument moves it over. Here the modern
elements moved it too.
--FILE--
<?php
foreach (['m' => fn() => Dom\XMLDocument::createFromString('<r k="1" xmlns:q="urn:q" q:j="2"><c/></r>'), 'l' => function() { $d = new DOMDocument; $d->loadXML('<r k="1" xmlns:q="urn:q" q:j="2"><c/></r>'); return $d; }] as $n => $mk) {
  $d = $mk(); $r = $d->documentElement;
  foreach (['setAttributeNode' => 'k', 'setAttributeNodeNS' => 'q:j'] as $m => $name) {
    $a = $r->getAttributeNode($name);
    try { $r->firstChild->$m($a); echo "$n $m ok\n"; } catch (Throwable $e) { echo "$n $m ", get_class($e), ": ", $e->getMessage(), " ", $e->getCode(), "\n"; }
  }
  echo $d->saveXml(), "\n";
}
$d = Dom\XMLDocument::createFromString('<r k="1"/>'); $r = $d->documentElement;
var_dump($r->setAttributeNode($r->getAttributeNode('k')));
$x = $r->getAttributeNode('k'); $r->removeAttributeNode($x);
var_dump($d->documentElement->setAttributeNode($x)); echo $d->saveXml(), "\n";

--EXPECT--
m setAttributeNode DOMException: Inuse Attribute Error 10
m setAttributeNodeNS DOMException: Inuse Attribute Error 10
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns:q="urn:q" k="1" q:j="2"><c/></r>
l setAttributeNode ok
l setAttributeNodeNS ok
<?xml version="1.0"?>
<r xmlns:q="urn:q"><c k="1" q:j="2"/></r>

NULL
NULL
<?xml version="1.0" encoding="UTF-8"?>
<r k="1"/>

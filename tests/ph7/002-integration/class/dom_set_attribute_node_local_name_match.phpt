--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DOMElement::setAttributeNode(): the 2004 tree's plain door replaces a namespaced attribute by local name in any namespace; the NS door and php 8.4's tree match the namespace
--SKIPIF--
<?php
if (!class_exists('Dom\XMLDocument')) {
    die("skip this build has no Dom\\XMLDocument\n");
}
--FILE--
<?php
function show($d, $e) { return $d instanceof Dom\Document ? $d->saveXml($e) : $d->saveXML($e); }
foreach (['legacy', 'modern'] as $fam) {
  $mk = fn($x) => $fam === 'legacy' ? (function () use ($x) { $d = new DOMDocument; $d->loadXML($x); return $d; })() : Dom\XMLDocument::createFromString($x);
  echo "== $fam\n";
  $cases = [
    ['<r xmlns:a="urn:a" a:k="1"/>', 'urn:b', 'b:k', 'setAttributeNode'],
    ['<r xmlns:a="urn:a" a:k="1"/>', 'urn:b', 'b:k', 'setAttributeNodeNS'],
    ['<r xmlns:a="urn:a" a:k="1"/>', 'urn:a', 'z:k', 'setAttributeNode'],
    ['<r k="1"/>', 'urn:b', 'b:k', 'setAttributeNode'],
    ['<r xmlns:a="urn:a" a:k="1"/>', null, 'k', 'setAttributeNode'],
    ['<r xmlns:a="urn:a" xmlns:c="urn:c" c:k="c" a:k="a"/>', 'urn:b', 'b:k', 'setAttributeNode'],
    ['<!DOCTYPE r [<!ATTLIST r k CDATA "dflt">]><r/>', 'urn:b', 'b:k', 'setAttributeNode'],
  ];
  foreach ($cases as [$x, $ns, $qn, $m]) {
    $d = $mk($x); $e = $d->documentElement;
    $at = $ns === null ? $d->createAttribute($qn) : $d->createAttributeNS($ns, $qn);
    $at->value = 'new';
    try { $old = $e->$m($at); echo "$m($qn) -> ", $old === null ? 'null' : ($old->namespaceURI ?? '-') . '=' . $old->value, " | ", show($d, $e), "\n"; }
    catch (Throwable $t) { echo "$m($qn) -> ", get_class($t), ": ", $t->getMessage(), "\n"; }
  }
}
--EXPECT--
== legacy
setAttributeNode(b:k) -> urn:a=1 | <r xmlns:a="urn:a" xmlns:b="urn:b" b:k="new"/>
setAttributeNodeNS(b:k) -> null | <r xmlns:a="urn:a" xmlns:b="urn:b" a:k="1" b:k="new"/>
setAttributeNode(z:k) -> urn:a=1 | <r xmlns:a="urn:a" a:k="new"/>
setAttributeNode(b:k) -> -=1 | <r xmlns:b="urn:b" b:k="new"/>
setAttributeNode(k) -> null | <r xmlns:a="urn:a" a:k="1" k="new"/>
setAttributeNode(b:k) -> urn:c=c | <r xmlns:a="urn:a" xmlns:c="urn:c" xmlns:b="urn:b" a:k="a" b:k="new"/>
setAttributeNode(b:k) -> null | <r xmlns:b="urn:b" b:k="new"/>
== modern
setAttributeNode(b:k) -> null | <r xmlns:a="urn:a" a:k="1" xmlns:b="urn:b" b:k="new"/>
setAttributeNodeNS(b:k) -> null | <r xmlns:a="urn:a" a:k="1" xmlns:b="urn:b" b:k="new"/>
setAttributeNode(z:k) -> urn:a=1 | <r xmlns:a="urn:a" a:k="new"/>
setAttributeNode(b:k) -> null | <r k="1" xmlns:b="urn:b" b:k="new"/>
setAttributeNode(k) -> null | <r xmlns:a="urn:a" a:k="1" k="new"/>
setAttributeNode(b:k) -> null | <r xmlns:a="urn:a" xmlns:c="urn:c" c:k="c" a:k="a" xmlns:b="urn:b" b:k="new"/>
setAttributeNode(b:k) -> null | <r xmlns:b="urn:b" b:k="new"/>

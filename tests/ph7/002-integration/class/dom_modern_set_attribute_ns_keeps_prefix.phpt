--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
setAttributeNS() on a modern element keeps the prefix it was given and declares nothing
--DESCRIPTION--
php 8.4's setAttributeNS() puts the attribute in its namespace under the
prefix the caller wrote -- none for an unprefixed name -- and declares nothing
on the element, so `$attr->prefix`, `->name` and lookupPrefix() read the call
back as written. Here an unprefixed name invented `ns1` into the tree, and a
prefixed one took whatever binding was in scope or declared one. saveXml()
then makes up what the bytes need as php's serializer does: one `nsN`
counter for the whole serialization, each declaration written in the
attribute list right ahead of the first attribute that uses it.
--FILE--
<?php
function run($xml, $sets) {
  $d = Dom\XMLDocument::createFromString($xml);
  $e = $d->documentElement->firstChild ?? $d->documentElement;
  foreach ($sets as [$u, $q]) $e->setAttributeNS($u, $q, 'v');
  echo "== $xml ", json_encode($sets), "\n";
  foreach ($e->attributes as $a) echo "  ", var_export($a->prefix, true), " ", $a->name, " ", $a->namespaceURI, "\n";
  echo "  ", $d->saveXml($d->documentElement), "\n  ", $e->lookupPrefix('urn:x') ?? 'null', " ", $e->lookupNamespaceURI('p') ?? 'null', "\n";
}
run('<r><a/></r>', [['urn:x', 'k']]);
run('<r><a/></r>', [['urn:x', 'p:k']]);
run('<r xmlns:q="urn:x"><a/></r>', [['urn:x', 'p:k']]);
run('<r xmlns:q="urn:x"><a/></r>', [['urn:x', 'k']]);
run('<r xmlns:p="urn:y"><a/></r>', [['urn:x', 'p:k']]);
run('<r xmlns="urn:x"><a/></r>', [['urn:x', 'k']]);
run('<r><a/></r>', [['urn:x', 'p:k'], ['urn:y', 'p:j']]);
run('<r><a/></r>', [['urn:x', 'p:k'], ['urn:x', 'k']]);
run('<r><a/></r>', [['urn:x', 'k'], ['urn:x', 'p:k']]);
run('<r><a xmlns:p="urn:y"/></r>', [['urn:x', 'p:k']]);
run('<r><a/></r>', [['urn:x', 'k'], ['urn:y', 'k'], ['urn:x', 'j']]);
function show($xml, $f) { $d = Dom\XMLDocument::createFromString($xml); $f($d); echo $d->saveXml($d->documentElement), "\n"; }
show('<r><a/><b/></r>', function($d) { $d->documentElement->firstChild->setAttributeNS('urn:x', 'k', '1'); $d->documentElement->lastChild->setAttributeNS('urn:y', 'k', '1'); });
show('<r><a/><b/></r>', function($d) { $d->documentElement->firstChild->setAttributeNS('urn:x', 'k', '1'); $d->documentElement->lastChild->setAttributeNS('urn:x', 'k', '1'); });
show('<r xmlns:ns1="urn:q"><a/></r>', function($d) { $d->documentElement->firstChild->setAttributeNS('urn:x', 'k', '1'); });
show('<r><a/></r>', function($d) { $d->documentElement->setAttributeNS('urn:x', 'k', '1'); $d->documentElement->firstChild->setAttributeNS('urn:x', 'k', '1'); });
show('<r><a xmlns:ns1="urn:q"/></r>', function($d) { $d->documentElement->firstChild->setAttributeNS('urn:x', 'k', '1'); });
$d = Dom\XMLDocument::createFromString('<r><a/></r>');
for ($i = 0; $i < 3; $i++) $d->documentElement->firstChild->setAttributeNS('urn:x', 'k', "$i");
echo $d->saveXml(), "\n";

--EXPECT--
== <r><a/></r> [["urn:x","k"]]
  NULL k urn:x
  <r><a xmlns:ns1="urn:x" ns1:k="v"/></r>
  null null
== <r><a/></r> [["urn:x","p:k"]]
  'p' p:k urn:x
  <r><a xmlns:p="urn:x" p:k="v"/></r>
  null null
== <r xmlns:q="urn:x"><a/></r> [["urn:x","p:k"]]
  'p' p:k urn:x
  <r xmlns:q="urn:x"><a q:k="v"/></r>
  q null
== <r xmlns:q="urn:x"><a/></r> [["urn:x","k"]]
  NULL k urn:x
  <r xmlns:q="urn:x"><a q:k="v"/></r>
  q null
== <r xmlns:p="urn:y"><a/></r> [["urn:x","p:k"]]
  'p' p:k urn:x
  <r xmlns:p="urn:y"><a xmlns:p="urn:x" p:k="v"/></r>
  null urn:y
== <r xmlns="urn:x"><a/></r> [["urn:x","k"]]
  NULL k urn:x
  <r xmlns="urn:x"><a xmlns:ns1="urn:x" ns1:k="v"/></r>
  null null
== <r><a/></r> [["urn:x","p:k"],["urn:y","p:j"]]
  'p' p:k urn:x
  'p' p:j urn:y
  <r><a xmlns:p="urn:x" p:k="v" xmlns:ns1="urn:y" ns1:j="v"/></r>
  null null
== <r><a/></r> [["urn:x","p:k"],["urn:x","k"]]
  NULL k urn:x
  <r><a xmlns:ns1="urn:x" ns1:k="v"/></r>
  null null
== <r><a/></r> [["urn:x","k"],["urn:x","p:k"]]
  'p' p:k urn:x
  <r><a xmlns:p="urn:x" p:k="v"/></r>
  null null
== <r><a xmlns:p="urn:y"/></r> [["urn:x","p:k"]]
  'xmlns' xmlns:p http://www.w3.org/2000/xmlns/
  'p' p:k urn:x
  <r><a xmlns:p="urn:y" xmlns:ns1="urn:x" ns1:k="v"/></r>
  null urn:y
== <r><a/></r> [["urn:x","k"],["urn:y","k"],["urn:x","j"]]
  NULL k urn:x
  NULL k urn:y
  NULL j urn:x
  <r><a xmlns:ns1="urn:x" ns1:k="v" xmlns:ns2="urn:y" ns2:k="v" ns1:j="v"/></r>
  null null
<r><a xmlns:ns1="urn:x" ns1:k="1"/><b xmlns:ns2="urn:y" ns2:k="1"/></r>
<r><a xmlns:ns1="urn:x" ns1:k="1"/><b xmlns:ns2="urn:x" ns2:k="1"/></r>
<r xmlns:ns1="urn:q"><a xmlns:ns1="urn:x" ns1:k="1"/></r>
<r xmlns:ns1="urn:x" ns1:k="1"><a ns1:k="1"/></r>
<r><a xmlns:ns1="urn:q" xmlns:ns2="urn:x" ns2:k="1"/></r>
<?xml version="1.0" encoding="UTF-8"?>
<r><a xmlns:ns1="urn:x" ns1:k="2"/></r>

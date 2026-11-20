--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A written xmlns attribute on a modern element in no namespace is not serialized and binds nothing below
--FILE--
<?php
const X = 'http://www.w3.org/2000/xmlns/';
function show($label, $d, $n = null) { echo "== $label\n  ", $n ? $d->saveXml($n) : $d->saveXml($d->documentElement), "\n"; }
$d = Dom\XMLDocument::createFromString('<r xmlns="urn:a"><c/></r>');
$d->documentElement->setAttributeNS(X, 'xmlns', 'urn:z'); $d->documentElement->appendChild($d->createElement('k'));
show('in-ns default rebind', $d);
echo "  ns=", $d->documentElement->namespaceURI, " c=", $d->documentElement->firstChild->namespaceURI, "\n";
$d = Dom\XMLDocument::createFromString('<p:x xmlns:p="urn:x"/>');
$d->documentElement->setAttributeNS(X, 'xmlns:p', 'urn:p');
show('prefix rebind', $d);
$d = Dom\XMLDocument::createFromString('<a xmlns="urn:a"><b xmlns=""/></a>');
$b = $d->documentElement->firstChild; $b->setAttributeNS(X, 'xmlns', 'urn:z'); $b->appendChild($d->createElement('i'));
show('nested null under default', $d); show('nested dumped alone', $d, $b);
$d = Dom\XMLDocument::createFromString('<r/>');
$r = $d->documentElement; $r->setAttributeNS(X, 'xmlns', 'urn:z');
$k = $r->appendChild($d->createElementNS('urn:z', 'k'));
show('child in the declared ns', $d);
echo "  lookup=", var_export($r->lookupNamespaceURI(null), true), " k=", var_export($k->lookupNamespaceURI(null), true), " attr=", $r->getAttribute('xmlns'), "\n";
$d = Dom\XMLDocument::createFromString('<r/>');
$r = $d->documentElement; $r->setAttributeNS(X, 'xmlns:q', 'urn:q'); $r->appendChild($d->createElementNS('urn:q', 'q:z'));
show('prefixed decl on null el', $d);
$d = Dom\XMLDocument::createFromString('<r/>');
$r = $d->documentElement; $r->setAttributeNS(X, 'xmlns', ''); $r->appendChild($d->createElement('e'));
show('empty default', $d);
$d = Dom\XMLDocument::createFromString('<r/>');
$r = $d->documentElement; $r->setAttributeNS(X, 'xmlns', 'urn:z'); $r->removeAttributeNS(X, 'xmlns');
show('removed', $d);
--EXPECT--
== in-ns default rebind
  <r xmlns="urn:a"><c/><k xmlns=""/></r>
  ns=urn:a c=urn:a
== prefix rebind
  <ns1:x xmlns:ns1="urn:x" xmlns:p="urn:p"/>
== nested null under default
  <a xmlns="urn:a"><b xmlns=""><i/></b></a>
== nested dumped alone
  <b><i/></b>
== child in the declared ns
  <r><k xmlns="urn:z"/></r>
  lookup='urn:z' k='urn:z' attr=urn:z
== prefixed decl on null el
  <r xmlns:q="urn:q"><q:z/></r>
== empty default
  <r xmlns=""><e/></r>
== removed
  <r/>

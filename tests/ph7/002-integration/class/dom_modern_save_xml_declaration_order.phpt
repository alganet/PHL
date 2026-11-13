--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
saveXml() on a modern document writes declarations where php's attribute list has them
--DESCRIPTION--
php 8.4's tree keeps a namespace declaration in the attribute list: a written
one comes after the attributes the element already had, and the declaration
the serializer makes for an element's own namespace -- a default one a
removal left needed included -- comes first. Its prefix map is built down
from the node being dumped, and a prefixed declaration an element above
already made for the same URI is not written again, even across a
declaration that rebinds the prefix in between.
--FILE--
<?php
foreach ([
  '<r xmlns="urn:a" xmlns:p="urn:p"><c p:k="1"/></r>',
  '<r xmlns:p="urn:p" xmlns="urn:a"><c/></r>',
  '<r xmlns="urn:a" xmlns:p="urn:p" xmlns:q="urn:q"><c/></r>',
] as $x) {
  $d = Dom\XMLDocument::createFromString($x);
  $d->documentElement->removeAttributeNS('http://www.w3.org/2000/xmlns/', 'xmlns');
  echo $d->saveXml($d->documentElement), "\n";
  $d2 = Dom\XMLDocument::createFromString($x);
  $d2->documentElement->removeAttribute('xmlns');
  echo $d2->saveXml($d2->documentElement), "\n";
}
foreach (['<r xmlns:p="urn:u"><c xmlns:p="urn:u"/></r>', '<r xmlns="urn:u"><c xmlns="urn:u"/></r>', '<r xmlns:p="urn:u"><c xmlns:p="urn:v"><e xmlns:p="urn:u"/></c></r>', '<r a="1" xmlns:p="urn:u" b="2"/>', '<r xmlns:p="urn:u"><c xmlns:p="urn:u" p:k="1"/></r>'] as $x) {
  $d = Dom\XMLDocument::createFromString($x);
  echo $d->saveXml($d->documentElement), "\n", $d->saveXml($d->documentElement->firstChild ?? $d->documentElement), "\n";
}
$d = Dom\XMLDocument::createFromString('<r a="1"/>');
$r = $d->documentElement;
$r->setAttributeNS('http://www.w3.org/2000/xmlns/', 'xmlns:p', 'urn:u');
$r->setAttribute('b', '2');
$r->setAttributeNS('http://www.w3.org/2000/xmlns/', 'xmlns:q', 'urn:v');
echo $d->saveXml($r), "\n";
$r->removeAttribute('a');
echo $d->saveXml($r), "\n";
$h = Dom\HTMLDocument::createFromString('<p id="x">t</p>', LIBXML_NOERROR);
$p = $h->body->firstChild;
$p->setAttributeNS('http://www.w3.org/2000/xmlns/', 'xmlns', 'http://www.w3.org/1999/xhtml');
echo $h->saveXml($p), "\n";

--EXPECT--
<r xmlns="urn:a" xmlns:p="urn:p"><c p:k="1"/></r>
<r xmlns="urn:a" xmlns:p="urn:p"><c p:k="1"/></r>
<r xmlns="urn:a" xmlns:p="urn:p"><c/></r>
<r xmlns="urn:a" xmlns:p="urn:p"><c/></r>
<r xmlns="urn:a" xmlns:p="urn:p" xmlns:q="urn:q"><c/></r>
<r xmlns="urn:a" xmlns:p="urn:p" xmlns:q="urn:q"><c/></r>
<r xmlns:p="urn:u"><c/></r>
<c xmlns:p="urn:u"/>
<r xmlns="urn:u"><c xmlns="urn:u"/></r>
<c xmlns="urn:u"/>
<r xmlns:p="urn:u"><c xmlns:p="urn:v"><e/></c></r>
<c xmlns:p="urn:v"><e xmlns:p="urn:u"/></c>
<r xmlns:p="urn:u" a="1" b="2"/>
<r xmlns:p="urn:u" a="1" b="2"/>
<r xmlns:p="urn:u"><c p:k="1"/></r>
<c xmlns:p="urn:u" p:k="1"/>
<r a="1" xmlns:p="urn:u" b="2" xmlns:q="urn:v"/>
<r xmlns:p="urn:u" b="2" xmlns:q="urn:v"/>
<p id="x" xmlns="http://www.w3.org/1999/xhtml">t</p>

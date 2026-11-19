--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
writing an xmlns attribute on php 8.4's tree moves no node: an element keeps its prefix and URI (lookupNamespaceURI answers its own first) and the serializer spells the clash with a generated prefix
--SKIPIF--
<?php
if (!class_exists('Dom\XMLDocument')) {
    die("skip this build has no Dom\\XMLDocument\n");
}
--FILE--
<?php
$d = Dom\XMLDocument::createEmpty();
$e = $d->appendChild($d->createElementNS('urn:a', 'a:a'));
$c = $e->appendChild($d->createElementNS('urn:a', 'a:c'));
$e->setAttributeNS('urn:a', 'a:k', '1');
$e->setAttributeNS('http://www.w3.org/2000/xmlns/', 'xmlns:a', 'urn:another');
var_dump($e->namespaceURI, $c->namespaceURI, $e->getAttributeNodeNS('urn:a', 'k')?->value, $e->getAttribute('xmlns:a'), $e->lookupNamespaceURI('a'), $c->lookupNamespaceURI('a'));
echo $d->saveXml(), "\n";
$h = Dom\HTMLDocument::createFromString('<p>x</p>', LIBXML_NOERROR);
$h->documentElement->setAttributeNS('http://www.w3.org/2000/xmlns/', 'xmlns', 'urn:x');
var_dump($h->documentElement->namespaceURI, $h->body->namespaceURI, $h->documentElement->getAttribute('xmlns'));
echo $h->saveHtml(), "\n", $h->saveXml(), "\n";
$x = Dom\XMLDocument::createFromString('<r xmlns:p="urn:p"><p:c/></r>');
$x->documentElement->setAttributeNS('http://www.w3.org/2000/xmlns/', 'xmlns:p', 'urn:q');
var_dump($x->documentElement->firstChild->namespaceURI);
echo $x->saveXml(), "\n";
--EXPECT--
string(5) "urn:a"
string(5) "urn:a"
string(1) "1"
string(11) "urn:another"
string(5) "urn:a"
string(5) "urn:a"
<?xml version="1.0" encoding="UTF-8"?>
<ns1:a xmlns:ns1="urn:a" ns1:k="1" xmlns:a="urn:another"><ns1:c/></ns1:a>
string(28) "http://www.w3.org/1999/xhtml"
string(28) "http://www.w3.org/1999/xhtml"
string(5) "urn:x"
<html xmlns="urn:x"><head></head><body><p>x</p></body></html>
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<html xmlns="http://www.w3.org/1999/xhtml"><head></head><body><p>x</p></body></html>
string(5) "urn:p"
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns:p="urn:q"><p:c xmlns:p="urn:p"/></r>

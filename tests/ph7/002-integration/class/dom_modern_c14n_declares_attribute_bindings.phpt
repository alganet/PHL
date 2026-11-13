--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
C14N() of a modern document declares the namespaces its attributes were given
--DESCRIPTION--
setAttributeNS() and createAttributeNS() on php 8.4's tree declare nothing on
the element; php's canonicalizer gives every element a declaration for each
of its attributes' namespaces whose prefix it does not declare already --
`xmlns="urn:b"` for an unprefixed one, as php writes it. Here the attributes
were canonicalized with no declaration at all, for a node's canonicalization
as for the document's.
--FILE--
<?php
$d = Dom\XMLDocument::createFromString('<r><c/></r>');
$c = $d->documentElement->firstChild;
$c->setAttributeNS('urn:a', 'a:k', '1');
$c->setAttributeNS('urn:b', 'k2', '2');
$d->documentElement->setAttributeNS('urn:c', 'z', '3');
echo $d->C14N(), "\n", $c->C14N(), "\n", $d->C14N(true), "\n", $c->C14N(true, false, null, ['a']), "\n";
echo $c->C14N(false, false, ['query' => './/@*']), "|\n";
$e = Dom\XMLDocument::createFromString('<r><c/></r>');
$ec = $e->documentElement->firstChild;
$a = $e->createAttributeNS('urn:b', 'k2'); $a->value = '2'; $ec->setAttributeNodeNS($a);
$a = $e->createAttributeNS('urn:a', 'a:k'); $a->value = '1'; $ec->setAttributeNodeNS($a);
echo $e->C14N(), "\n", $ec->C14N(), "\n";
$f = Dom\XMLDocument::createFromString('<r xmlns:p="urn:p"><c/></r>');
$fc = $f->documentElement->firstChild;
$fc->setAttributeNS('urn:p', 'p:k', '1');
$fc->setAttributeNS('urn:q', 'p:j', '2');
echo $f->C14N(), "\n", $fc->C14N(), "\n";
$h = Dom\HTMLDocument::createFromString('<p>x</p>', LIBXML_NOERROR);
$h->body->firstChild->setAttributeNS('urn:q', 'q:k', 'v');
echo $h->body->C14N(), "\n";
echo $d->saveXml(), "\n";
$o = new DOMDocument; $o->loadXML('<r><c/></r>');
$o->documentElement->firstChild->setAttributeNS('urn:a', 'a:k', '1');
echo $o->C14N(), "\n";

--EXPECT--
<r xmlns="urn:c" z="3"><c xmlns="urn:b" xmlns:a="urn:a" k2="2" a:k="1"></c></r>
<c xmlns="urn:b" xmlns:a="urn:a" k2="2" a:k="1"></c>
<r xmlns="urn:c" z="3"><c xmlns="urn:b" xmlns:a="urn:a" k2="2" a:k="1"></c></r>
<c xmlns="urn:b" xmlns:a="urn:a" k2="2" a:k="1"></c>
 k2="2" a:k="1"|
<r><c xmlns="urn:b" xmlns:a="urn:a" k2="2" a:k="1"></c></r>
<c xmlns="urn:b" xmlns:a="urn:a" k2="2" a:k="1"></c>
<r xmlns:p="urn:p"><c p:k="1" p:j="2"></c></r>
<c xmlns:p="urn:p" p:k="1" p:j="2"></c>
<body><p xmlns:q="urn:q" q:k="v">x</p></body>
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns:ns1="urn:c" ns1:z="3"><c xmlns:a="urn:a" a:k="1" xmlns:ns2="urn:b" ns2:k2="2"/></r>
<r><c xmlns:a="urn:a" a:k="1"></c></r>

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A modern namespace declaration's attribute through removeAttributeNode() and setAttributeNode()
--DESCRIPTION--
php 8.4's tree keeps declarations as attributes. removeAttributeNode() on
one removes the declaration (what still needs the binding gets it back) and
hands the same attribute back, ownerless; setAttributeNode() with it, or with
an xmlns attribute createAttributeNS() made, declares the binding again and
answers the one it displaced. Here the removed attribute was unlinked as if
it were a plain one, the declaration stayed, and the document freed the node
twice; the attached one was written as `xmlns:xmlns="…"` and declared nothing.
--FILE--
<?php
// --- rd3.php
$d_rd3 = Dom\XMLDocument::createFromString('<r xmlns="urn:a" xmlns:p="urn:p"><c p:k="1"/></r>');
$r = $d_rd3->documentElement;
$a = $r->getAttributeNode('xmlns:p');
$b = $r->removeAttributeNode($a);
var_dump($a === $b, $a->ownerElement, $a->value, $a->name, $a->namespaceURI, $a->parentNode);
echo $d_rd3->saveXml(), "\n";
foreach ($r->attributes as $x) echo "  ", $x->name, "\n";
var_dump($r->hasAttribute('xmlns:p'), $r->lookupNamespaceURI('p'), $r->firstChild->getAttributeNodeNS('urn:p','k')?->prefix);
$r->setAttributeNode($a);
echo $d_rd3->saveXml(), "\n";
$a2 = $r->getAttributeNode('xmlns');
$r->removeAttributeNode($a2);
var_dump($a2->ownerElement, $a2->value);
echo $d_rd3->saveXml(), "\n";
unset($a, $b, $a2);
echo "done\n";
// --- rd4.php
$d_rd4 = Dom\XMLDocument::createFromString('<r xmlns="urn:a" xmlns:p="urn:p"><c p:k="1"/><e xmlns:p="urn:z"/></r>');
$r = $d_rd4->documentElement;
$a = $r->getAttributeNode('xmlns:p');
$r->removeAttributeNode($a);
var_dump($r->setAttributeNode($a) === null, $a->ownerElement === $r, $r->getAttributeNode('xmlns:p') === $a);
echo $d_rd4->saveXml(), "\n";
$r->removeAttributeNode($a);
$c = $r->firstChild;
var_dump($c->setAttributeNode($a) === null, $a->ownerElement?->nodeName);
echo $d_rd4->saveXml(), "\n";
$c->removeAttributeNode($a);
$e = $r->lastChild;
$old = $e->setAttributeNode($a);
var_dump($old?->value, $a->ownerElement?->nodeName, $e->getAttribute('xmlns:p'));
echo $d_rd4->saveXml(), "\n";
$x = $r->getAttributeNode('xmlns');
$r->removeAttributeNode($x);
$c->setAttributeNodeNS($x);
echo $d_rd4->saveXml(), "\n";
$t = $d_rd4->createAttributeNS('http://www.w3.org/2000/xmlns/', 'xmlns:t'); $t->value = 'urn:t';
$c->setAttributeNode($t);
echo $d_rd4->saveXml(), "\n";
// --- rd5.php
$d_rd5 = Dom\XMLDocument::createFromString('<r xmlns:p="urn:p"><c/></r>');
$r = $d_rd5->documentElement;
try { $r->firstChild->setAttributeNode($r->getAttributeNode('xmlns:p')); echo "ok\n"; } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), " ", $e->getCode(), "\n"; }
echo $d_rd5->saveXml(), "\n";
$e = Dom\XMLDocument::createFromString('<r><c/></r>');
$t = $e->createAttributeNS('http://www.w3.org/2000/xmlns/', 'xmlns:t'); $t->value = 'urn:t';
var_dump($e->documentElement->firstChild->setAttributeNode($t));
echo $e->saveXml(), "\n";
var_dump($e->documentElement->firstChild->lookupNamespaceURI('t'), $t->ownerElement?->nodeName);
$d = Dom\XMLDocument::createFromString('<r xmlns="urn:a" xmlns:p="urn:p" xmlns:q="urn:q"><c/></r>');
$a = $d->documentElement->getAttributeNode('xmlns');
$d->documentElement->removeAttributeNode($a);
echo $d->saveXml($d->documentElement), "\n";
unset($a);
echo "done\n";

--EXPECT--
bool(true)
NULL
string(5) "urn:p"
string(7) "xmlns:p"
string(29) "http://www.w3.org/2000/xmlns/"
NULL
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:a"><c xmlns:p="urn:p" p:k="1"/></r>
  xmlns
bool(false)
NULL
string(1) "p"
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:a" xmlns:p="urn:p"><c p:k="1"/></r>
NULL
string(5) "urn:a"
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:a" xmlns:p="urn:p"><c p:k="1"/></r>
done
bool(true)
bool(true)
bool(true)
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:a" xmlns:p="urn:p"><c p:k="1"/><e xmlns:p="urn:z"/></r>
bool(true)
string(1) "c"
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:a"><c p:k="1" xmlns:p="urn:p"/><e xmlns:p="urn:z"/></r>
string(5) "urn:z"
string(1) "e"
string(5) "urn:p"
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:a"><c xmlns:p="urn:p" p:k="1"/><e xmlns:p="urn:p"/></r>
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:a"><c xmlns:p="urn:p" p:k="1" xmlns="urn:a"/><e xmlns:p="urn:p"/></r>
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:a"><c xmlns:p="urn:p" p:k="1" xmlns="urn:a" xmlns:t="urn:t"/><e xmlns:p="urn:p"/></r>
DOMException: Inuse Attribute Error 10
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns:p="urn:p"><c/></r>
NULL
<?xml version="1.0" encoding="UTF-8"?>
<r><c xmlns:t="urn:t"/></r>
string(5) "urn:t"
string(1) "c"
<r xmlns="urn:a" xmlns:p="urn:p" xmlns:q="urn:q"><c/></r>
done

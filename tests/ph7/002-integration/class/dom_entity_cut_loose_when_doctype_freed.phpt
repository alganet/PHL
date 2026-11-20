--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A held entity declaration is cut loose once its removed doctype is held by nothing
--FILE--
<?php
function p($l, $n) {
    echo $l, ": parent=", var_export($n->parentNode?->nodeName, true),
        " prev=", var_export($n->previousSibling?->nodeName, true),
        " next=", var_export($n->nextSibling?->nodeName, true),
        " root=", $n->getRootNode()->nodeName,
        " connected=", var_export($n->isConnected, true), "\n";
}
$d = new DOMDocument;
$d->loadXML('<!DOCTYPE r [<!ENTITY a "1"><!ENTITY b "2"><!ENTITY c "3">]><r/>');
$b = $d->doctype->entities->getNamedItem('b');
p('attached', $b);
$d->removeChild($d->doctype);
p('doctype freed', $b);
echo $b->nodeName, " ", var_export($b->ownerDocument === $d, true), "\n";
$d2 = new DOMDocument;
$d2->loadXML('<!DOCTYPE r [<!ENTITY a "1"><!ENTITY e "v">]><r/>');
$dt = $d2->doctype;
$e = $dt->entities->getNamedItem('e');
$d2->removeChild($dt);
p('doctype held', $e);
$d2->appendChild($dt);
unset($dt);
p('re-attached', $e);
$d2->removeChild($d2->doctype);
p('removed again', $e);
$d3 = new DOMDocument;
$d3->loadXML('<!DOCTYPE r [<!ENTITY e "v">]><r/>');
$e3 = $d3->doctype->entities->getNamedItem('e');
$d3->replaceChild($d3->implementation->createDocumentType('q'), $d3->doctype);
p('replaced', $e3);
--EXPECT--
attached: parent='r' prev='a' next='c' root=#document connected=true
doctype freed: parent=NULL prev=NULL next=NULL root=b connected=false
b true
doctype held: parent='r' prev='a' next=NULL root=r connected=false
re-attached: parent='r' prev='a' next=NULL root=#document connected=true
removed again: parent=NULL prev=NULL next=NULL root=e connected=false
replaced: parent=NULL prev=NULL next=NULL root=e connected=false

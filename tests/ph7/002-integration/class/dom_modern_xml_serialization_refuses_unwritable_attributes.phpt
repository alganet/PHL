--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A modern XML serialization refuses an attribute or declaration it could not read back
--FILE--
<?php
function t($l, $f) {
    try { echo $l, ": ", $f(), "\n"; }
    catch (DOMException $e) { echo $l, ": ", $e->getMessage(), "\n"; }
}
function fresh() {
    $d = Dom\XMLDocument::createEmpty();
    return [$d, $d->appendChild($d->createElement('r'))];
}
$X = 'http://www.w3.org/2000/xmlns/';
[$d, $r] = fresh(); $r->setAttributeNS($X, 'xmlns:z', 'urn:z'); t('declaration', fn() => $r->outerHTML);
[$d, $r] = fresh(); $r->setAttributeNS($X, 'xmlns', ''); t('empty default declaration', fn() => $r->outerHTML);
[$d, $r] = fresh(); $r->setAttributeNS($X, 'xmlns:z', ''); t('empty prefixed declaration', fn() => $r->outerHTML);
[$d, $r] = fresh(); $r->setAttributeNS($X, 'xmlns:z', ''); t('...not written by innerHTML', fn() => $r->innerHTML);
[$d, $r] = fresh(); $r->setAttributeNS($X, 'xmlns:z', $X); t('declaration of the xmlns namespace', fn() => $r->outerHTML);
[$d, $r] = fresh(); $r->setAttribute('xmlns', 'urn:q'); t('xmlns in no namespace', fn() => $r->outerHTML);
[$d, $r] = fresh(); $r->setAttribute('xmlns:k', 'urn:q'); t('xmlns:k in no namespace', fn() => $r->outerHTML);
[$d, $r] = fresh(); $r->setAttribute('a:b', '1'); t('colon in a local name', fn() => $r->outerHTML);
[$d, $r] = fresh(); $c = $r->appendChild($d->createElement('c')); $c->setAttributeNS($X, 'xmlns:z', '');
t('a child with an empty declaration', fn() => $r->innerHTML);
[$d, $r] = fresh(); $e = $r->appendChild($d->createElementNS($X, 'xmlns:q'));
t('an element in the xmlns namespace', fn() => $r->innerHTML);
$h = Dom\HTMLDocument::createFromString('<div a:b="1"></div>', LIBXML_NOERROR);
echo $h->body->innerHTML, "\n";
$x = Dom\XMLDocument::createFromString('<r/>');
$x->documentElement->append($x->importNode($h->body->firstChild, true));
t('the same element in an XML document', fn() => $x->documentElement->innerHTML);
--EXPECT--
declaration: <r xmlns:z="urn:z"/>
empty default declaration: <r xmlns=""/>
empty prefixed declaration: empty prefixed declaration: The resulting XML serialization is not well-formed
...not written by innerHTML: 
declaration of the xmlns namespace: declaration of the xmlns namespace: The resulting XML serialization is not well-formed
xmlns in no namespace: xmlns in no namespace: The resulting XML serialization is not well-formed
xmlns:k in no namespace: xmlns:k in no namespace: The resulting XML serialization is not well-formed
colon in a local name: colon in a local name: The resulting XML serialization is not well-formed
a child with an empty declaration: a child with an empty declaration: The resulting XML serialization is not well-formed
an element in the xmlns namespace: an element in the xmlns namespace: The resulting XML serialization is not well-formed
<div a:b="1"></div>
the same element in an XML document: the same element in an XML document: The resulting XML serialization is not well-formed

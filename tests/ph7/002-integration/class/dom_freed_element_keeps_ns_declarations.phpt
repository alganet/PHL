--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A freed element's namespace declarations outlive it for the nodes still held
--EXTENSIONS--
dom
--FILE--
<?php
// the element carrying xmlns:k goes away while a child bound to k is kept
$doc = new DOMDocument();
$doc->appendChild($doc->createElement('shop'));
$crate = $doc->documentElement->appendChild($doc->createElementNS('urn:kind', 'k:crate'));
$apple = $crate->appendChild($doc->createElementNS('urn:kind', 'k:apple'));
$crate->remove();
unset($crate);
var_dump($apple->namespaceURI, $apple->prefix);
$doc->documentElement->appendChild($apple);
echo $doc->saveXML();

// an attribute whose declaration sat on a removed root
$doc = new DOMDocument();
$doc->appendChild($doc->createElement('shop'));
$tag = $doc->createAttributeNS('urn:label', 'l:tag');
$doc->removeChild($doc->documentElement);
var_dump($tag->namespaceURI, $tag->prefix);

// several declarations on one freed element
$doc = new DOMDocument();
$doc->loadXML('<shop><box xmlns:a="urn:a" xmlns:b="urn:b"><a:x/><b:y/></box></shop>');
$box = $doc->documentElement->firstChild;
$x = $box->firstChild;
$y = $box->lastChild;
$box->remove();
unset($box);
foreach ([$x, $y] as $n) {
    $doc->documentElement->appendChild($n);
}
echo $doc->saveXML();
?>
--EXPECT--
string(8) "urn:kind"
string(1) "k"
<?xml version="1.0"?>
<shop><k:apple xmlns:k="urn:kind"/></shop>
string(9) "urn:label"
string(1) "l"
<?xml version="1.0"?>
<shop><a:x xmlns:a="urn:a"/><b:y xmlns:b="urn:b"/></shop>

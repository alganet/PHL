--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Removing an attribute keeps the attribute and its text nodes PHP still holds
--EXTENSIONS--
dom
--FILE--
<?php
$doc = new DOMDocument();
$doc->loadXML('<lamp color="red" size="big" mode="on" xmlns:q="urn:q" q:tag="t1"/>');
$lamp = $doc->documentElement;

// the attribute object itself survives each removal door
$color = $lamp->getAttributeNode('color');
$lamp->removeAttribute('color');
var_dump($color->value, $color->ownerElement);

$size = $lamp->getAttributeNode('size');
$lamp->removeAttributeNS(null, 'size');
var_dump($size->value, $size->ownerElement);

$mode = $lamp->getAttributeNode('mode');
var_dump($lamp->toggleAttribute('mode'));
var_dump($mode->value, $mode->ownerElement);

$tag = $lamp->getAttributeNodeNS('urn:q', 'tag');
$lamp->removeAttributeNS('urn:q', 'tag');
var_dump($tag->value, $tag->namespaceURI);

// the attribute goes, but a held text child of it stays readable
$doc = new DOMDocument();
$doc->loadXML('<!DOCTYPE lamp [<!ENTITY w "watt">]><lamp power="60&w;s"/>');
$lamp = $doc->documentElement;
$power = $lamp->getAttributeNode('power');
$head = $power->firstChild;
$tail = $power->lastChild;
unset($power);
$lamp->removeAttribute('power');
var_dump($head->textContent, $head->parentNode, $tail->textContent);

echo $doc->saveXML($lamp), "\n";
?>
--EXPECT--
string(3) "red"
NULL
string(3) "big"
NULL
bool(false)
string(2) "on"
NULL
string(2) "t1"
string(5) "urn:q"
string(2) "60"
NULL
string(1) "s"
<lamp/>

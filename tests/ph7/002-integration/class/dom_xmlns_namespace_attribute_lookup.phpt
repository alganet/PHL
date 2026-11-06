--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
getAttributeNodeNS() in the xmlns namespace answers a real attribute before a declaration
--EXTENSIONS--
dom
--FILE--
<?php
$xmlnsUri = 'http://www.w3.org/2000/xmlns/';
$doc = new DOMDocument();
$doc->loadXML('<map xmlns:geo="urn:geo"/>');
$map = $doc->documentElement;

// an attribute created in the xmlns namespace and attached as one
$attr = $doc->createAttributeNS($xmlnsUri, 'xmlns:pin');
$map->setAttributeNodeNS($attr);
$found = $map->getAttributeNodeNS($xmlnsUri, 'pin');
var_dump(get_class($found), $found === $attr);
var_dump($map->getAttributeNodeNS($xmlnsUri, 'pin') === $found);

// a plain declaration is still answered as a namespace node
var_dump(get_class($map->getAttributeNodeNS($xmlnsUri, 'geo')));
var_dump($map->getAttributeNodeNS($xmlnsUri, 'none'));
?>
--EXPECT--
string(7) "DOMAttr"
bool(true)
bool(true)
string(16) "DOMNameSpaceNode"
NULL

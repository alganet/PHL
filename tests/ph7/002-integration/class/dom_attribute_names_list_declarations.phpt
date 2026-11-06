--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DOMElement::getAttributeNames() lists every declaration the element carries
--EXTENSIONS--
dom
--FILE--
<?php
// the declaration a namespaced constructor makes
$el = new DOMElement('crate', null, 'urn:store');
echo implode(',', $el->getAttributeNames()), "\n";
$el = new DOMElement('s:crate', null, 'urn:store');
echo implode(',', $el->getAttributeNames()), "\n";

// ...and the ones createElementNS() and setAttributeNS() make
$doc = new DOMDocument();
$doc->loadXML('<store/>');
$box = $doc->createElementNS('urn:box', 'b:box');
echo implode(',', $box->getAttributeNames()), "\n";
$box->setAttributeNS('urn:tag', 't:label', 'fragile');
echo implode(',', $box->getAttributeNames()), "\n";
$doc->documentElement->appendChild($box);
echo implode(',', $box->getAttributeNames()), "\n";

// php 8.4's tree lists only the declarations a document spells
$modern = Dom\XMLDocument::createFromString('<store xmlns:w="urn:w" id="1"/>');
echo implode(',', $modern->documentElement->getAttributeNames()), "\n";
echo implode(',', $modern->createElementNS('urn:box', 'b:box')->getAttributeNames()), "|\n";
?>
--EXPECT--
xmlns
xmlns:s
xmlns:b
xmlns:b,xmlns:t,t:label
xmlns:b,xmlns:t,t:label
xmlns:w,id
|

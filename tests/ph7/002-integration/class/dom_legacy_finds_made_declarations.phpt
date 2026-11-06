--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The 2004 DOM finds a declaration the DOM itself made by its xmlns name
--EXTENSIONS--
dom
--FILE--
<?php
$doc = new DOMDocument();
$doc->loadXML('<desk/>');
$desk = $doc->documentElement;

// setAttributeNS() declared p on the element
$desk->setAttributeNS('urn:pen', 'p:ink', 'blue');
var_dump($desk->hasAttribute('xmlns:p'), $desk->getAttribute('xmlns:p'));
var_dump(get_class($desk->getAttributeNode('xmlns:p')));
var_dump($desk->hasAttributeNS('http://www.w3.org/2000/xmlns/', 'p'));

// ...and it can be removed by that name once nothing uses it
$desk->removeAttributeNS('urn:pen', 'ink');
var_dump($desk->removeAttribute('xmlns:p'));
echo $doc->saveXML($desk), "\n";

// the ones createElementNS() and the constructor make are found too
$tray = $doc->createElementNS('urn:tray', 't:tray');
var_dump($tray->getAttribute('xmlns:t'));
$lamp = new DOMElement('lamp', null, 'urn:lamp');
var_dump($lamp->hasAttribute('xmlns'), $lamp->getAttribute('xmlns'));
?>
--EXPECT--
bool(true)
string(7) "urn:pen"
string(16) "DOMNameSpaceNode"
bool(true)
bool(true)
<desk/>
string(8) "urn:tray"
bool(true)
string(8) "urn:lamp"

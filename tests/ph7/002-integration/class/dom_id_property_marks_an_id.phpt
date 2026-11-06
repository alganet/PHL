--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Writing the id property makes the attribute an ID, even in an XML document
--EXTENSIONS--
dom
--FILE--
<?php
$doc = new DOMDocument();
$doc->loadXML('<desk><drawer/><drawer id="top"/></desk>');
$low = $doc->documentElement->firstChild;
$top = $doc->documentElement->lastChild;

// a parsed id in a document with no DTD is just an attribute
var_dump($doc->getElementById('top'), $top->getAttributeNode('id')->isId());

$low->id = 'low';
var_dump($low->getAttributeNode('id')->isId(), $doc->getElementById('low') === $low);

$low->id = 'bottom';
var_dump($doc->getElementById('low'), $doc->getElementById('bottom') === $low);

// setAttribute() keeps the flag the property gave
$low->setAttribute('id', 'base');
var_dump($doc->getElementById('base') === $low);

$low->setIdAttribute('id', false);
var_dump($doc->getElementById('base'));
?>
--EXPECT--
NULL
bool(false)
bool(true)
bool(true)
NULL
bool(true)
bool(true)
NULL

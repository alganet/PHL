--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
getElementById() answers by the current ID values, not by what was parsed
--EXTENSIONS--
dom
--FILE--
<?php
$doc = new DOMDocument();
$doc->loadXML('<!DOCTYPE crate [<!ATTLIST box tag ID #IMPLIED>]>'
    . '<crate><box tag="red"/><box tag="blue"/><lid/></crate>');
$boxes = $doc->getElementsByTagName('box');
$red = $boxes[0];
$blue = $boxes[1];

var_dump($doc->getElementById('red') === $red);

// a renamed ID answers under its new value only
$red->setAttribute('tag', 'green');
var_dump($doc->getElementById('red'), $doc->getElementById('green') === $red);

$red->getAttributeNode('tag')->value = 'amber';
var_dump($doc->getElementById('green'), $doc->getElementById('amber') === $red);

// a removed element is not found, and another one marked with the value is
$lid = $doc->getElementsByTagName('lid')[0];
$lid->setAttribute('ref', 'blue');
$lid->setIdAttribute('ref', true);
$blue->remove();
var_dump($doc->getElementById('blue') === $lid);
?>
--EXPECT--
bool(true)
NULL
bool(true)
NULL
bool(true)
bool(true)

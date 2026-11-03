--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
?? and ??= read a SimpleXML child that is not there as null
--SKIPIF--
<?php if (!extension_loaded('simplexml')) echo 'skip simplexml extension not available';
--FILE--
<?php
$sx = simplexml_load_string('<r a="1"><c>x</c><c>y</c><e/></r>');
var_dump($sx->d ?? 'default');
var_dump(count($sx->c ?? []), $sx->e ?? 'default');
var_dump($sx->c->deep ?? 'deep', $sx->nope->deeper ?? 'deeper');
var_dump($sx->children()->zz ?? 'child', $sx->attributes()->b ?? 'attribute');
$sx->d ??= 'w';
$sx->c ??= 'q';
echo $sx->asXML();
--EXPECT--
string(7) "default"
int(2)
object(SimpleXMLElement)#2 (0) {
}
string(4) "deep"
string(6) "deeper"
string(5) "child"
string(9) "attribute"
<?xml version="1.0"?>
<r a="1"><c>x</c><c>y</c><e/><d>w</d></r>

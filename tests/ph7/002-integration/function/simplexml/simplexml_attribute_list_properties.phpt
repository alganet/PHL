--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property of a SimpleXML attribute list is the attribute of that name
--SKIPIF--
<?php if (!class_exists('SimpleXMLElement')) die('skip simplexml'); ?>
--FILE--
<?php
// A property of an attribute list is the attribute of that name, in the list's
// namespace -- `$e->attributes()->name` is `$e['name']` -- for a read, isset(),
// empty() and unset() alike; a missing one reads null.
$r = simplexml_load_string('<r xmlns:p="urn:p"><o name="a" z="0" p:q="pq">x</o></r>');
$a = $r->o->attributes();
var_dump((string) $a->name, $a->name instanceof SimpleXMLElement, $a->name->getName());
var_dump($a->missing, $a->q, isset($a->name), isset($a->missing), empty($a->z), empty($a->name));
$pa = $r->o->attributes('urn:p');
var_dump((string) $pa->q, isset($pa->name));
foreach ($r->o->attributes() as $k => $v) {
    echo $k, ' isset=', var_export(isset($a->$k), true), "\n";
}
unset($a->z);
echo $r->asXML();
--EXPECT--
string(1) "a"
bool(true)
string(4) "name"
NULL
NULL
bool(true)
bool(false)
bool(true)
bool(false)
string(2) "pq"
bool(false)
name isset=true
z isset=true
<?xml version="1.0"?>
<r xmlns:p="urn:p"><o name="a" p:q="pq">x</o></r>

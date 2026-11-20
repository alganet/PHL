--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The lexbor library module is loaded, registers nothing of its own, and dom and uri require it
--FILE--
<?php
var_dump(extension_loaded('lexbor'), extension_loaded('LEXBOR'), in_array('lexbor', get_loaded_extensions()));
$r = new ReflectionExtension('lexbor');
var_dump($r->getName(), $r->getFunctions(), $r->getClassNames(), $r->getDependencies(), $r->getINIEntries(), $r->getConstants());
var_dump(get_extension_funcs('lexbor'));
var_dump((new ReflectionExtension('dom'))->getDependencies()['lexbor'] ?? null, (new ReflectionExtension('uri'))->getDependencies());
var_dump(phpversion('lexbor') === phpversion());
--EXPECT--
bool(true)
bool(true)
bool(true)
string(6) "lexbor"
array(0) {
}
array(0) {
}
array(0) {
}
array(0) {
}
array(0) {
}
bool(false)
string(8) "Required"
array(1) {
  ["lexbor"]=>
  string(8) "Required"
}
bool(true)

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A variable named "" is a variable like any other
--DESCRIPTION--
php keeps `${''}` (and `$$n` with $n = '') in the symbol table under the
empty name: it holds a value, takes a reference, unsets, shows in
get_defined_vars() and $GLOBALS, is written through `$GLOBALS['']` and bound
by `global ${''}`. It is not `${' '}`. An object's "" property answers
property_exists(). The empty FUNCTION, class and constant names stay unknown.
--FILE--
<?php
${''} = 1;
var_dump(${''});
${''}++;
var_dump(${''}, isset(${''}));
$n = '';
var_dump($$n);
$$n = 'x';
var_dump(${''}, ${' '} ?? 'a space is another name');
var_dump(array_key_exists('', get_defined_vars()), get_defined_vars()['']);
var_dump(array_key_exists('', $GLOBALS));
$r = &${''}; $r = 'ref'; var_dump(${''});
unset(${''}); var_dump(isset(${''}), ${''} ?? 'gone');
function f() { ${''} = 'local'; return compact(''); }
var_dump(f());
extract(['' => 'ext']); var_dump(${''} ?? 'not extracted');
$GLOBALS[''] = 'viaglobals'; var_dump(${''});
function g() { global ${''}; ${''} = 'g'; }
g(); var_dump(${''});
unset($GLOBALS['']); var_dump(isset(${''}));
$o = new stdClass; $o->{''} = 5;
var_dump(property_exists($o, ''), property_exists('stdClass', ''), $o->{''});
function t($c) { try { var_dump($c()); } catch (\Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } }
$e = '';
t(fn() => $e());
t(fn() => new $e);
t(fn() => constant(''));
t(fn() => [defined(''), function_exists(''), class_exists(''), is_callable('')]);
--EXPECT--
int(1)
int(2)
bool(true)
int(2)
string(1) "x"
string(23) "a space is another name"
bool(true)
string(1) "x"
bool(true)
string(3) "ref"
bool(false)
string(4) "gone"
array(1) {
  [""]=>
  string(5) "local"
}
string(13) "not extracted"
string(10) "viaglobals"
string(1) "g"
bool(false)
bool(true)
bool(false)
int(5)
Error: Call to undefined function ()
Error: Class "" not found
Error: Undefined constant ""
array(4) {
  [0]=>
  bool(false)
  [1]=>
  bool(false)
  [2]=>
  bool(false)
  [3]=>
  bool(false)
}

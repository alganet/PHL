--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
POLICY DIVERGENCE the scope policy: mbstring.http_input, http_output and internal_encoding are removed (PHL half)
--DESCRIPTION--
php 8.5 deprecates all three directives: every write says "Use of
mbstring.<name> is deprecated", so a write that works always deprecates. The
scope policy removes deprecated surface (as it removed the iconv.* trio), so the
names are unknown here: ini_get() answers false and ini_set() refuses. What they
set stays reachable without a deprecation: mb_internal_encoding(),
mb_http_output(), and the input_encoding / internal_encoding / output_encoding
and default_charset directives. php's half is the _zend twin.
--SKIPIF--
<?php
if (function_exists('zend_version')) {
    echo "skip PHL half of the twin pair; php's behaviour is in the _zend twin";
}
?>
--FILE--
<?php
foreach (['mbstring.http_input', 'mbstring.http_output', 'mbstring.internal_encoding'] as $name) {
    var_dump(ini_get($name), ini_set($name, 'ISO-8859-1'));
}
var_dump(mb_internal_encoding(), mb_http_output(), mb_http_input('I'));
?>
--EXPECT--
bool(false)
bool(false)
bool(false)
bool(false)
bool(false)
bool(false)
string(5) "UTF-8"
string(5) "UTF-8"
array(1) {
  [0]=>
  string(5) "UTF-8"
}

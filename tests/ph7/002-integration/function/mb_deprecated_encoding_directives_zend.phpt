--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
POLICY DIVERGENCE the scope policy: mbstring.http_input, http_output and internal_encoding deprecate on every write (php half)
--DESCRIPTION--
The php half of mb_deprecated_encoding_directives.phpt: each write deprecates,
and then latches the encoding it names. PHL removes the three names outright
(the scope policy).
--SKIPIF--
<?php
if (!function_exists('zend_version')) {
    echo "skip php half of the twin pair; PHL's behaviour is in the non-_zend member";
}
?>
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "[$no] $msg\n"; return true; });
foreach (['mbstring.http_input', 'mbstring.http_output', 'mbstring.internal_encoding'] as $name) {
    var_dump(ini_set($name, 'ISO-8859-1') !== false);
}
var_dump(mb_internal_encoding(), mb_http_output(), mb_http_input('I'));
restore_error_handler();
?>
--EXPECT--
[8192] ini_set(): Use of mbstring.http_input is deprecated
bool(true)
[8192] ini_set(): Use of mbstring.http_output is deprecated
bool(true)
[8192] ini_set(): Use of mbstring.internal_encoding is deprecated
bool(true)
string(10) "ISO-8859-1"
string(10) "ISO-8859-1"
array(1) {
  [0]=>
  string(10) "ISO-8859-1"
}

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A directive php reads as a quantity warns about a value that is not one, and still stores it as written
--DESCRIPTION--
php's update handler for a quantity-typed directive (pcre.backtrack_limit,
mbstring.regex_retry_limit, default_socket_timeout and some twenty more) parses
the value as ini_parse_quantity() does. When the parse is not clean it warns
`Invalid "<name>" setting. Invalid quantity ...`, before deciding anything
else, and keeps the string. zend.assertions is one of them: php compares the
two NUMBERS and refuses a run-time change into or out of a negative value.
PHL said nothing about a bad quantity, and refused only the literal "-1".
--INI--
zend.assertions=1
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "W: $msg\n"; return true; });
foreach ([['pcre.backtrack_limit', '12abc'], ['mbstring.regex_retry_limit', 'abc'],
          ['default_socket_timeout', ' 7 '], ['unserialize_max_depth', '0x1F'],
          ['pcre.recursion_limit', '1M'], ['bcmath.scale', '5q'],
          ['zend.assertions', '12abc'], ['zend.assertions', '-3'], ['zend.assertions', '0']] as [$d, $v]) {
    $old = ini_set($d, $v);
    echo "$d: ", var_export($old !== false, true), " now ", var_export(ini_get($d), true), "\n";
}
?>
--EXPECT--
W: Invalid "pcre.backtrack_limit" setting. Invalid quantity "12abc": unknown multiplier "c", interpreting as "12" for backwards compatibility
pcre.backtrack_limit: true now '12abc'
W: Invalid "mbstring.regex_retry_limit" setting. Invalid quantity "abc": no valid leading digits, interpreting as "0" for backwards compatibility
mbstring.regex_retry_limit: true now 'abc'
default_socket_timeout: true now ' 7 '
unserialize_max_depth: true now '0x1F'
pcre.recursion_limit: true now '1M'
W: Invalid "bcmath.scale" setting. Invalid quantity "5q": unknown multiplier "q", interpreting as "5" for backwards compatibility
bcmath.scale: true now '5q'
W: Invalid "zend.assertions" setting. Invalid quantity "12abc": unknown multiplier "c", interpreting as "12" for backwards compatibility
zend.assertions: true now '12abc'
W: zend.assertions may be completely enabled or disabled only in php.ini
zend.assertions: false now '12abc'
zend.assertions: true now '0'

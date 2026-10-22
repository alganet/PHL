--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php's update handlers refuse an out-of-range or empty value, some with a warning, and the directive keeps what it had
--DESCRIPTION--
php's update handlers refuse a value in several ways. arg_separator.output
refuses the empty string (OnUpdateStringUnempty). serialize_precision refuses
anything below -1. session.cookie_lifetime refuses a negative value and says
"CookieLifetime cannot be negative". session.gc_divisor refuses one below 1
and session.gc_probability one below 0, each with a sentence of its own. A
refusal makes ini_set() answer false. PHL took all of these.
--INI--
session.gc_divisor=100
session.gc_probability=1
--FILE--
<?php
$said = [];
set_error_handler(function ($no, $msg) use (&$said) { $said[] = $msg; return true; });
$rows = [];
foreach ([['arg_separator.output', ''], ['serialize_precision', '-2'], ['serialize_precision', '-1'],
          ['session.cookie_lifetime', '-5'], ['session.cookie_lifetime', '60'],
          ['session.gc_divisor', '0'], ['session.gc_divisor', 'abc'], ['session.gc_divisor', '7'],
          ['session.gc_probability', '-1'], ['session.gc_probability', '0'],
          ['bcmath.scale', '-3']] as [$d, $v]) {
    $old = ini_set($d, $v);
    $rows[] = "$d=" . var_export($v, true) . ": " . ($old === false ? 'refused' : 'taken') . ", now " . var_export(ini_get($d), true);
}
restore_error_handler();
echo implode("\n", $rows), "\n", implode("\n", $said), "\n";
?>
--EXPECT--
arg_separator.output='': refused, now '&'
serialize_precision='-2': refused, now '-1'
serialize_precision='-1': taken, now '-1'
session.cookie_lifetime='-5': refused, now '0'
session.cookie_lifetime='60': taken, now '60'
session.gc_divisor='0': refused, now '100'
session.gc_divisor='abc': refused, now '100'
session.gc_divisor='7': taken, now '7'
session.gc_probability='-1': refused, now '1'
session.gc_probability='0': taken, now '0'
bcmath.scale='-3': refused, now '0'
ini_set(): CookieLifetime cannot be negative
ini_set(): session.gc_divisor must be greater than 0
Invalid "session.gc_divisor" setting. Invalid quantity "abc": no valid leading digits, interpreting as "0" for backwards compatibility
ini_set(): session.gc_divisor must be greater than 0
ini_set(): session.gc_probability must be greater than or equal to 0

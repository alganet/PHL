--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_parse_str() is parse_str() converted to the internal encoding, refusing too many fields whole
--SKIPIF--
<?php if (!function_exists('mb_strlen')) die('skip mbstring'); ?>
--INI--
max_input_vars=2
--FILE--
<?php
// parse_str() with each url-decoded name and value converted from the input
// encoding (default_charset here) to the internal one, plus two answers of its
// own: an empty string is false, and too many fields refuse the whole string.
set_error_handler(function ($no, $msg) { echo "W: $msg\n"; return true; });
$show = function ($ok, $r) { echo var_export($ok, true), ' ', bin2hex(serialize($r)), "\n"; };
$q = 'k%E9=%C3%A9%E9&a[%E9]=%FF';
$r = ['x' => 1]; $show(mb_parse_str($q, $r), $r);
mb_substitute_character('none'); $r = []; $show(mb_parse_str($q, $r), $r);
mb_substitute_character('long'); $r = []; $show(mb_parse_str($q, $r), $r);
mb_substitute_character(0x2A); $r = []; $show(mb_parse_str($q, $r), $r);
mb_substitute_character(0x3F);
mb_internal_encoding('ISO-8859-1'); $r = []; $show(mb_parse_str($q, $r), $r);
mb_internal_encoding('UTF-8');
ini_set('default_charset', 'ISO-8859-1'); $r = []; $show(mb_parse_str($q, $r), $r);
ini_set('default_charset', 'UTF-8');
$r = []; $show(mb_parse_str("a%00b=1&c=%00", $r), $r);
$r = ['x' => 1]; $show(mb_parse_str("\0a=1", $r), $r);
$r = ['x' => 1]; $show(mb_parse_str('&&&', $r), $r);
$x = ['keep' => 1]; $ref = &$x; $show(mb_parse_str('z=1', $ref), $x);
$r = 'string'; $show(mb_parse_str('z=1', $r), $r);
$r = ['x' => 1]; $show(mb_parse_str('a=1&b=2&c=3', $r), $r);
$r = []; parse_str('a=1&b=2&c=3', $r); echo count($r), "\n";
echo new ReflectionFunction('mb_parse_str');
--EXPECT--
true 613a323a7b733a323a226b3f223b733a333a22c3a93f223b733a313a2261223b613a313a7b733a313a223f223b733a313a223f223b7d7d
true 613a323a7b733a313a226b223b733a323a22c3a9223b733a313a2261223b613a313a7b693a303b733a303a22223b7d7d
true 613a323a7b733a323a226b3f223b733a333a22c3a93f223b733a313a2261223b613a313a7b733a313a223f223b733a313a223f223b7d7d
true 613a323a7b733a323a226b2a223b733a333a22c3a92a223b733a313a2261223b613a313a7b733a313a222a223b733a313a222a223b7d7d
true 613a323a7b733a323a226b3f223b733a323a22e93f223b733a313a2261223b613a313a7b733a313a223f223b733a313a223f223b7d7d
true 613a323a7b733a333a226bc3a9223b733a363a22c383c2a9c3a9223b733a313a2261223b613a313a7b733a323a22c3a9223b733a323a22c3bf223b7d7d
true 613a323a7b733a313a2261223b733a313a2231223b733a313a2263223b733a313a2200223b7d
false 613a303a7b7d
true 613a303a7b7d
true 613a313a7b733a313a227a223b733a313a2231223b7d
true 613a313a7b733a313a227a223b733a313a2231223b7d
W: mb_parse_str(): Input variables exceeded 2. To increase the limit change max_input_vars in php.ini.
false 613a303a7b7d
W: parse_str(): Input variables exceeded 2. To increase the limit change max_input_vars in php.ini.
2
Function [ <internal:mbstring> function mb_parse_str ] {

  - Parameters [2] {
    Parameter #0 [ <required> string $string ]
    Parameter #1 [ <required> &$result ]
  }
  - Return [ bool ]
}

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A union's string member warns when it takes a NAN
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function label(int|string $value) { return $value; }
function either(string|bool $value) { return $value; }
function produce(): int|string { return NAN; }
class Holder { public int|string $value = 0; }

var_dump(label(NAN));
var_dump(either(NAN));
var_dump(produce());
$holder = new Holder();
$holder->value = NAN;
var_dump($holder->value);
var_dump(label(1.5e300));
--EXPECTF--

Warning: unexpected NAN value was coerced to string in %s on line 2
string(3) "NAN"

Warning: unexpected NAN value was coerced to string in %s on line 3
string(3) "NAN"

Warning: unexpected NAN value was coerced to string in %s on line 4
string(3) "NAN"

Warning: unexpected NAN value was coerced to string in %s on line 11
string(3) "NAN"
string(8) "1.5E+300"

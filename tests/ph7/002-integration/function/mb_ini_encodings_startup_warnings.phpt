--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A bad encoding name in the configuration is said twice at startup, as mbstring reads it twice
--INI--
internal_encoding=nope-i
default_charset=nope-x
display_startup_errors=0
--FILE--
<?php
// php reads the encodings while mbstring starts, and again in its change hook:
// a bad name is said twice, the second pair in the opposite order.
// display_startup_errors is pinned off, as php.ini-production has it: with it
// on, display_errors=1 shows these instead of logging them.
echo mb_internal_encoding(), ' | ', mb_regex_encoding(), "\n";
$r = [];
var_dump(mb_parse_str('a=%E9', $r), bin2hex($r['a']));
--EXPECT--
PHP Warning:  PHP Startup: INI setting contains invalid encoding "nope-x" in Unknown on line 0
PHP Warning:  PHP Startup: Unknown encoding "nope-i" in ini setting in Unknown on line 0
PHP Warning:  PHP Startup: Unknown encoding "nope-i" in ini setting in Unknown on line 0
PHP Warning:  PHP Startup: INI setting contains invalid encoding "nope-x" in Unknown on line 0
UTF-8 | UTF-8
bool(true)
string(2) "e9"

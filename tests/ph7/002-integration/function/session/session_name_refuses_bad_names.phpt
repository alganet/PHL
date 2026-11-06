--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
session_name() changes the session.name directive, so a name the cookie cannot carry is refused with its warning and the old name kept
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start();
foreach (["\t", '', '123', '1.5', 'a=b', 'a,b', 'a;b', 'a.b', 'a[b', 'a b', 'GoodName'] as $name) {
    var_dump(session_name($name));
}
var_dump(session_name(), ini_get('session.name'));
ob_end_flush();
?>
--EXPECTF--

Warning: session_name(): session.name "	" must not be numeric, empty, contain null bytes or any of the following characters "=,;.[ \t\r\n\013\014" in %s on line %d
string(9) "PHPSESSID"

Warning: session_name(): session.name "" must not be numeric, empty, contain null bytes or any of the following characters "=,;.[ \t\r\n\013\014" in %s on line %d
string(9) "PHPSESSID"

Warning: session_name(): session.name "123" must not be numeric, empty, contain null bytes or any of the following characters "=,;.[ \t\r\n\013\014" in %s on line %d
string(9) "PHPSESSID"

Warning: session_name(): session.name "1.5" must not be numeric, empty, contain null bytes or any of the following characters "=,;.[ \t\r\n\013\014" in %s on line %d
string(9) "PHPSESSID"

Warning: session_name(): session.name "a=b" must not be numeric, empty, contain null bytes or any of the following characters "=,;.[ \t\r\n\013\014" in %s on line %d
string(9) "PHPSESSID"

Warning: session_name(): session.name "a,b" must not be numeric, empty, contain null bytes or any of the following characters "=,;.[ \t\r\n\013\014" in %s on line %d
string(9) "PHPSESSID"

Warning: session_name(): session.name "a;b" must not be numeric, empty, contain null bytes or any of the following characters "=,;.[ \t\r\n\013\014" in %s on line %d
string(9) "PHPSESSID"

Warning: session_name(): session.name "a.b" must not be numeric, empty, contain null bytes or any of the following characters "=,;.[ \t\r\n\013\014" in %s on line %d
string(9) "PHPSESSID"

Warning: session_name(): session.name "a[b" must not be numeric, empty, contain null bytes or any of the following characters "=,;.[ \t\r\n\013\014" in %s on line %d
string(9) "PHPSESSID"

Warning: session_name(): session.name "a b" must not be numeric, empty, contain null bytes or any of the following characters "=,;.[ \t\r\n\013\014" in %s on line %d
string(9) "PHPSESSID"
string(9) "PHPSESSID"
string(8) "GoodName"
string(8) "GoodName"

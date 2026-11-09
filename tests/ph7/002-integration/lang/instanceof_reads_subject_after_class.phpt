--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
instanceof reads a plain variable subject after its class operand ran and passed
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class C {}
function t($f) { try { $f(); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } }
t(function () { var_dump($a instanceof $b); });
t(function () { $b = 'C'; var_dump($a instanceof $b); });
t(function () { $b = 5; $a = new C; var_dump($a instanceof $b); });
t(function () { $a = 1; var_dump($a instanceof ($a = new C)); });
t(function () { $a = new C; $b = 'C'; var_dump($a instanceof $b, $a instanceof C, $a instanceof ('C')); });
t(function () { var_dump($a instanceof C); });
t(function () { $o = new C; var_dump($o instanceof $o); });
t(function () { var_dump(@$a instanceof $b); });
set_error_handler(function ($n, $s) { throw new Exception($s); });
try { $b = 'C'; var_dump($a instanceof $b); } catch (Exception $e) { echo "caught: ", $e->getMessage(), "\n"; }
try { var_dump($a instanceof $u); } catch (Exception $e) { echo "caught: ", $e->getMessage(), "\n"; }
--EXPECTF--

Warning: Undefined variable $b in %s on line 4
Error: Class name must be a valid object or a string

Warning: Undefined variable $a in %s on line 5
bool(false)
Error: Class name must be a valid object or a string
bool(true)
bool(true)
bool(true)
bool(true)

Warning: Undefined variable $a in %s on line 9
bool(false)
bool(true)

Warning: Undefined variable $b in %s on line 11
Error: Class name must be a valid object or a string
caught: Undefined variable $a
caught: Undefined variable $u

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A thrown or delegated variable that does not exist warns
--FILE--
<?php
set_error_handler(function ($n, $s, $f, $l) { echo "W: $s @$l\n"; return true; });
function g() { yield from $missing; }
try { foreach (g() as $v) {} } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { throw $nothing; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
$f = fn() => throw $absent;
try { $f(); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
function h() { $a = [3]; yield from $a; }
foreach (h() as $v) { echo $v, "\n"; }
try { throw $e = new Exception("assigned"); } catch (Exception $x) { echo $x->getMessage(), "\n"; }
--EXPECT--
W: Undefined variable $missing @3
Error: Can use "yield from" only with arrays and Traversables
W: Undefined variable $nothing @5
Error: Can only throw objects
W: Undefined variable $absent @6
Error: Can only throw objects
3
assigned

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The end of an @ gives back the level it began with when the level left behind is fatal-only, on a return or a throw
--FILE--
<?php
error_reporting(E_ALL);
function zero_ret() { error_reporting(0); return 1; }
function zero_throw() { error_reporting(0); throw new Exception(); }
function some_ret() { error_reporting(E_WARNING); return 1; }
function full_then_zero() { error_reporting(E_ALL & ~E_DEPRECATED); echo @$undef1; error_reporting(0); return 1; }
function nested() { return @zero_ret(); }
function report($label) { echo str_pad($label, 26), error_reporting(), "\n"; error_reporting(E_ALL); }

@zero_ret(); report("zero, returned");
try { @zero_throw(); } catch (Exception $e) {} report("zero, thrown");
@some_ret(); report("warning level kept");
function inner() { return @zero_throw(); }
try { inner(); } catch (Exception $e) {} report("thrown through a frame");
try { $x = @(zero_throw() + 1); } catch (Exception $e) {} report("thrown mid-expression");
@nested(); report("nested @");
error_reporting(E_ALL & ~E_WARNING);
@(@zero_ret()); report("@@ from a lower level");
@full_then_zero(); report("full level, then zero");
$g = (function () { yield @zero_throw(); })();
try { $g->current(); } catch (Exception $e) {} report("in a generator");
error_reporting(0);
try { @zero_throw(); } catch (Exception $e) {} report("began at zero");

set_error_handler(function ($no, $msg) { echo "handler at ", error_reporting(), ": $msg\n"; return true; });
function warn_zero() { echo $undef2; error_reporting(0); echo $undef3; return 1; }
@warn_zero(); report("handler inside");
--EXPECT--
zero, returned            30719
zero, thrown              30719
warning level kept        2
thrown through a frame    30719
thrown mid-expression     30719
nested @                  30719
@@ from a lower level     30717
full level, then zero     30719
in a generator            30719
began at zero             0
handler at 4437: Undefined variable $undef2
handler at 0: Undefined variable $undef3
handler inside            30719

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A fiber keeps its own error_reporting level across suspend and resume, and starts at its caller's
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
error_reporting(E_ALL);
$f = new Fiber(function () {
    echo "fiber starts at ", error_reporting(), "\n";
    error_reporting(E_WARNING);
    Fiber::suspend();
    echo "fiber resumed at ", error_reporting(), "\n";
    echo $undefined_in_fiber;
    error_reporting(0);
    Fiber::suspend();
    return error_reporting();
});
$f->start();
echo "main after start: ", error_reporting(), "\n";
error_reporting(E_ALL & ~E_NOTICE);
$f->resume();
echo "main after resume: ", error_reporting(), "\n";
$f->resume();
echo "fiber returned ", $f->getReturn(), ", main at ", error_reporting(), "\n";

error_reporting(E_ALL & ~E_DEPRECATED);
$g = new Fiber(function () { echo "second fiber starts at ", error_reporting(), "\n"; throw new Exception("x"); });
error_reporting(E_ALL & ~E_DEPRECATED);
try { @$g->start(); } catch (Exception $e) { echo "caught, main at ", error_reporting(), "\n"; }
--EXPECTF--
fiber starts at 30719
main after start: 30719
fiber resumed at 2

Warning: Undefined variable $undefined_in_fiber in %s on line 8
main after resume: 30711
fiber returned 0, main at 30711
second fiber starts at 22527
caught, main at 22527

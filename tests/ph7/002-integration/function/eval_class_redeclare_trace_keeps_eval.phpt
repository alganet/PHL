--TEST--
A class redeclared inside eval() is a run-time fatal whose trace keeps the eval() frame
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
fatal_error_backtraces=1
--FILE--
<?php
function declare_twice() {
    eval("class Foo {} class Foo {}");
}
declare_twice();
?>
--EXPECTF--

Fatal error: Cannot redeclare class Foo (previously declared in %s(3) : eval()'d code:1) in %s(3) : eval()'d code on line 1
Stack trace:
#0 %s(3): eval()
#1 %s(5): declare_twice()
#2 {main}

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An uncaught modifier CompileError prints as one Fatal error line with no stack trace
--FILE--
<?php
echo "never\n";
abstract class A {
    public function f() {}
    final abstract function g();
}
?>
--EXPECTF--
%AFatal error:%ACannot use the final modifier on an abstract method in %s on line 5

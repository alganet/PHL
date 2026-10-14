--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
new (expr)(args) whose operand folds to anything but a string refuses the program, as it does without arguments
--FILE--
<?php
echo "never\n";
class C { function __construct($a) {} }
function f() { return new ("C")(1); }
$o = new (
    null
)(1, 2);
?>
--EXPECTF--
%AFatal error:%AIllegal class name in %s on line 6
%A

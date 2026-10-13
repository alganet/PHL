--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
new (expr) whose operand folds to anything but a string refuses the program, at the line the operand ends on
--FILE--
<?php
echo "never\n";
function f() { return new ((string) 5); }
$o = new (
    1 +
    2
);
?>
--EXPECTF--
%AFatal error:%AIllegal class name in %s on line 6
%A

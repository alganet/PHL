--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
isset() on anything but a variable, a subscript or a property refuses the program, naming the line the operand starts on
--FILE--
<?php
echo "never\n";
function f($a) {
    return isset($a['k'], $a->p, A::$s, $$a) ? 1 : 0;
}
$r = isset(
    $a,
    $b
    + 1
);
?>
--EXPECTF--
%AFatal error:%ACannot use isset() on the result of an expression (you can use "null !== expression" instead) in %s on line 8
%A

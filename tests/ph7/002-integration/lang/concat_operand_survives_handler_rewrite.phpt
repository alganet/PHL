--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A concatenation operand borrowing a variable's bytes survives a conversion that rewrites the variable
--FILE--
<?php
// converting an array runs the error handler, which rewrites the variable a
// concatenation operand was reading from; the operand must not read freed bytes
$mode = 0;
set_error_handler(function () use (&$v, &$mode) {
    if ($mode == 1) { $v = str_repeat("n", 300); }
    if ($mode == 2) { $v = null; }
    return true;
});
$arr = [1];
foreach ([1, 2] as $mode) {
    $v = str_repeat("b", 200);
    $r = $v . $arr;
    $v = str_repeat("c", 200);
    $r = "<" . $v . $arr . ">";
    $v = str_repeat("d", 200);
    $r = "x{$arr}{$v}y";
    $v = str_repeat("e", 200);
    $r = "x{$v}{$arr}y";
    echo "mode $mode done\n";
}
--EXPECT--
mode 1 done
mode 2 done

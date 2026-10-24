--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A literal in a closure use list is a parse error that wants a variable or an ampersand
--FILE--
<?php
echo "never\n";
$a = 1;
$b = 2;
$f = function () use (1) {
    return 1;
};
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected integer "1", expecting variable or "&" or token "&" in %s on line 5%A

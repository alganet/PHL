--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty closure use list is a parse error that names the closing parenthesis
--FILE--
<?php
echo "never\n";
$a = 1;
$b = 2;
$f = function () use () {
    return 1;
};
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token ")", expecting variable or "&" or token "&" in %s on line 5%A

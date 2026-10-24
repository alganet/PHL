--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two closure imports with no comma between them are a parse error at the second
--FILE--
<?php
echo "never\n";
$a = 1;
$b = 2;
$f = function () use ($a $b) {
    return 1;
};
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected variable "$b", expecting ")" in %s on line 5%A

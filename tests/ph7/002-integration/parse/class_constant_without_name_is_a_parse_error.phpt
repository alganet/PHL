--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class constant with no name is php syntax error at the token in its place
--FILE--
<?php
echo "never\n";
class C {
    const $X = 1;
}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected variable "$X" in %s on line 4%A

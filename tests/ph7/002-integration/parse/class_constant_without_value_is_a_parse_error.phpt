--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class constant with no value is a parse error at the token where the = belongs
--FILE--
<?php
echo "never\n";
class C {
    const LIMIT;
}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token ";" in %s on line 4%A

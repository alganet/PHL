--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A typed class constant with no value is a parse error that expects the =
--FILE--
<?php
echo "never\n";
class C {
    const int LIMIT;
}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token ";", expecting "=" in %s on line 4%A

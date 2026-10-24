--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum case declares one name, and a comma after it is a parse error
--FILE--
<?php
echo "never\n";
enum E {
    case A, B;
}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token ",", expecting ";" in %s on line 4%A

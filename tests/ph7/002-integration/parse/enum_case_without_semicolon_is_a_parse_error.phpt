--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum case the closing brace follows directly is a parse error that wants its semicolon
--FILE--
<?php
echo "never\n";
enum E {
    case A
}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token "}", expecting ";" in %s on line 5%A

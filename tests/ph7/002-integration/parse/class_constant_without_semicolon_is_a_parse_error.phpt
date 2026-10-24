--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class constant the closing brace follows directly is a parse error that wants its semicolon
--FILE--
<?php
echo "never\n";
class C {
    const LIMIT = 10
}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token "}", expecting "," or ";" in %s on line 5%A

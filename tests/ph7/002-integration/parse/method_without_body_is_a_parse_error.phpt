--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A method with neither a body nor a semicolon is a parse error that wants one of them
--FILE--
<?php
echo "never\n";
class C {
    public function run(): int
}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token "}", expecting ";" or "{" in %s on line 5%A

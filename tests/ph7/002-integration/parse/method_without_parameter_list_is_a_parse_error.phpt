--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A method name no parameter list follows is a parse error that wants the parenthesis
--FILE--
<?php
echo "never\n";
class C {
    public function run {}
}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token "{", expecting "(" in %s on line 4%A

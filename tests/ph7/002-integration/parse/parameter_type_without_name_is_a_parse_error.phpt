--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter with a type and no name is a parse error at the closing parenthesis
--FILE--
<?php
echo "never\n";
function f(?int) {}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token ")", expecting variable in %s on line 3%A

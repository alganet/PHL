--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A '$' no name follows is named as php's token "$" in a syntax error, not as a variable
--FILE--
<?php
echo "never\n";
function f() {
    static $$n;
}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token "$", expecting "::" in %s on line 4%A

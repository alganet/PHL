--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A variable-variable after global ends at its name, and a subscript after it is a parse error
--FILE--
<?php
echo "never\n";
function f() {
    global $$name["k"];
}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token "[", expecting "," or ";" in %s on line 4%A

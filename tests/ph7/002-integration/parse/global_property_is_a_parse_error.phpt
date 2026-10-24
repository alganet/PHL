--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A global statement takes a variable, not a property of one, and the file never runs
--FILE--
<?php
echo "never\n";
function f() {
    global $app->db;
}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token "->", expecting "," or ";" in %s on line 4%A

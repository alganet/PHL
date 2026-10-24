--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property declared with a '$' and no name is php's syntax error at that '$'
--FILE--
<?php
echo "never\n";
class C {
    public $a, $$b;
}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token "$", expecting variable in %s on line 4%A

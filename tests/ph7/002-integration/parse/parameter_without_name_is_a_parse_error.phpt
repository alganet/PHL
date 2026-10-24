--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter whose $ names nothing is php syntax error at that $
--FILE--
<?php
echo "never\n";
function f(int $$a) {}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token "$", expecting variable in %s on line 3%A

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A foreach header with no as is a parse error at its closing parenthesis
--FILE--
<?php
echo "never\n";
$items = [1];
foreach ($items) {}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token ")" in %s on line 4%A

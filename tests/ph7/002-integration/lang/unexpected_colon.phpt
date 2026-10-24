--CREDITS--
SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray colon after an echo operand is php's parse error, expecting "," or ";"
--FILE--
<?php
echo 1 : 2;
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token ":", expecting "," or ";" in %s on line 2%A
--CLEAN--
<?php

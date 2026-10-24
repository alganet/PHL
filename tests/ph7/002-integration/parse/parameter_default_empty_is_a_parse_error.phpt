--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter whose default value is empty is a parse error at the token in its place
--FILE--
<?php
echo "never\n";
function f($limit = ) {}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token ")" in %s on line 3%A

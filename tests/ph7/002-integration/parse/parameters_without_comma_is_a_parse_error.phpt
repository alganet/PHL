--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two parameters with no comma between them are a parse error at the second
--FILE--
<?php
echo "never\n";
function f($a $b) {}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected variable "$b", expecting ")" in %s on line 3%A

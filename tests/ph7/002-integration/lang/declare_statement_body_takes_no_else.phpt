--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A declare's unbraced body is one statement: an `else` there is unexpected, with no "expecting end of file" since the file's statement list is not what is open
--FILE--
<?php
declare(ticks=1) else echo "x\n";
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token "else" in %s on line 2

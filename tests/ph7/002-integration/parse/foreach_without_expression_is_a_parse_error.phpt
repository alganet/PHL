--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A foreach header with nothing before as is a parse error at the as
--FILE--
<?php
echo "never\n";
$items = [1];
foreach (as $item) {}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token "as" in %s on line 4%A

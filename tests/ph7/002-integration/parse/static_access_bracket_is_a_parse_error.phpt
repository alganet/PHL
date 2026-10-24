--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A double colon followed by a bracket is a parse error, not a static read
--FILE--
<?php
echo "never\n";
$obj = new stdClass;
$x = $obj::[0];
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token "[" in %s on line 4%A

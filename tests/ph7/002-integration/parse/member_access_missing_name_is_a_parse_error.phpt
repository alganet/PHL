--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An arrow with nothing after it is a parse error at what follows
--FILE--
<?php
echo "never\n";
$obj = new stdClass;
$x = $obj->;
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token ";", expecting identifier or variable or "{" or "$" in %s on line 4%A

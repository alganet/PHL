--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An arrow followed by a literal is a parse error, not a property read
--FILE--
<?php
echo "never\n";
$obj = new stdClass;
$x = $obj->5;
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected integer "5", expecting identifier or variable or "{" or "$" in %s on line 4%A

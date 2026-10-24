--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum case with no name is php syntax error at the token in its place
--FILE--
<?php
echo "never\n";
enum E {
    case $A;
}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected variable "$A" in %s on line 4%A

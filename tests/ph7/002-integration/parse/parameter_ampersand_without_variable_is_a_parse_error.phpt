--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference ampersand no variable follows is the token php names
--FILE--
<?php
echo "never\n";
function f(&) {}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token "&", expecting variable in %s on line 3%A

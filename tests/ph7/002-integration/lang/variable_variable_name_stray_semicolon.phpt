--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `;` before the `}` of a braced variable name ${...} is a parse error, not the end of the name
--FILE--
<?php
echo "never printed: this is a parse error\n";
${"a";} = 1;
--EXPECTF--
PHP Parse error:  syntax error, unexpected token ";" in %s on line 3

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A curly-brace offset inside a call's argument list names the list's `)` as what php wanted
--FILE--
<?php
echo "never printed: this is a parse error\n";
f(1, $a{0}, 2);
--EXPECTF--
PHP Parse error:  syntax error, unexpected token "{", expecting ")" in %s on line 3

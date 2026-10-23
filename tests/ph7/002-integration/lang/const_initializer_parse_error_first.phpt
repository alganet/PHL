--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A constant initializer that is both ungrammatical and not a constant expression is the parse error: php parses before it compiles
--FILE--
<?php
echo "never printed: this is a parse error\n";
const C = $a{0};
--EXPECTF--
PHP Parse error:  syntax error, unexpected token "{", expecting "," or ";" in %s on line 3

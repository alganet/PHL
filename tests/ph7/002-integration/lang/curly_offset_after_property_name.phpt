--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A curly-brace offset after a property name, a class constant or a string literal is the same refusal as after a variable, not a grouping brace
--FILE--
<?php
echo "never printed: this is a parse error\n";
echo $o->p{0};
--EXPECTF--
PHP Parse error:  syntax error, unexpected token "{", expecting "," or ";" in %s on line 3

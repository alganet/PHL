--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray token in a short [...] destructuring names its `]`
--FILE--
<?php
echo "never printed: this is a parse error\n";
[$a, [$b{0}]] = [1, [2]];
--EXPECTF--
PHP Parse error:  syntax error, unexpected token "{", expecting "]" in %s on line 3

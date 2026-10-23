--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `;` before the `)` of unset() is the same parse error, not an unclosed `(`: php meets the `;` before the end of the file
--FILE--
<?php
echo "never printed: this is a parse error\n";
unset($a, $b; echo 1;
--EXPECTF--
PHP Parse error:  syntax error, unexpected token ";", expecting "->" or "?->" or "[" in %s on line 3

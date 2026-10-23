--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray token inside a braced variable name ${...} names no "expecting" tail, whatever statement the name sits in: php wants an operator or the `}` there
--FILE--
<?php
echo "never printed: this is a parse error\n";
echo ${"a" "b"};
--EXPECTF--
PHP Parse error:  syntax error, unexpected double-quoted string "b" in %s on line 3

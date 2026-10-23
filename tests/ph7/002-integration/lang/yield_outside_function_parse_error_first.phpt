--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A yield outside any function whose operand is ungrammatical is the parse error, not the yield-scope fatal
--FILE--
<?php
echo "never printed: this is a parse error\n";
yield $a{0};
--EXPECTF--
PHP Parse error:  syntax error, unexpected token "{" in %s on line 3

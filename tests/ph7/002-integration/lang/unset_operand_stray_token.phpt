--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray token after an unset() operand names the dereferences php still accepts there: "->", "?->" or "["
--FILE--
<?php
echo "never printed: this is a parse error\n";
unset($a[0] 1);
--EXPECTF--
PHP Parse error:  syntax error, unexpected integer "1", expecting "->" or "?->" or "[" in %s on line 3

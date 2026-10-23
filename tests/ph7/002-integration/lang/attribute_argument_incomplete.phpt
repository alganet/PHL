--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An incomplete attribute argument meets the `)`, not the end of the file: the group's own tokens are what the parser reads
--FILE--
<?php
echo "never printed: this is a parse error\n";
#[A(1 + )] function f() {}
--EXPECTF--
PHP Parse error:  syntax error, unexpected token ")" in %s on line 3

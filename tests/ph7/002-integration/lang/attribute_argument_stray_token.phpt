--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray token in an attribute argument names the argument list's `)`, a variable by its whole name
--FILE--
<?php
echo "never printed: this is a parse error\n";
#[A(1), B(2 $c)] function f() {}
--EXPECTF--
PHP Parse error:  syntax error, unexpected variable "$c", expecting ")" in %s on line 3

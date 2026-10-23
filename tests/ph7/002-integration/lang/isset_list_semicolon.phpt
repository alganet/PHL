--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `;` before the `)` of isset() names its `)`, as a call's argument list does
--FILE--
<?php
echo "never printed: this is a parse error\n";
var_dump(isset($a;
--EXPECTF--
PHP Parse error:  syntax error, unexpected token ";", expecting ")" in %s on line 3

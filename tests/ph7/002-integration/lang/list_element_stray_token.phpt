--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray token in a list() element names the list's `)` as what php wanted
--FILE--
<?php
echo "never printed: this is a parse error\n";
list($a 1) = [1];
--EXPECTF--
PHP Parse error:  syntax error, unexpected integer "1", expecting ")" in %s on line 3

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property default that is both ungrammatical and not a constant expression is the parse error, naming the declaration list's tail
--FILE--
<?php
echo "never printed: this is a parse error\n";
class A { public $p = $a $b, $q; }
--EXPECTF--
PHP Parse error:  syntax error, unexpected variable "$b", expecting "," or ";" in %s on line 3

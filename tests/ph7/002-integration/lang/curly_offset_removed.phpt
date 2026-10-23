--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php 8 removed curly-brace offsets: $a{0} is a parse error, not a subscript, naming what the statement wanted next
--FILE--
<?php
$a = [1, 2];
echo $a{0};
?>
--EXPECTF--
PHP Parse error:  syntax error, unexpected token "{", expecting "," or ";" in %s on line 3
--CLEAN--
<?php

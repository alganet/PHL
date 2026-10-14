--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A namespace head followed by a stray token names it as php does, a variable with its name
--FILE--
<?php
$codes = [
    'namespace $x;',
    'namespace A $x;',
    'namespace A\B $x {}',
    'namespace "a";',
    "namespace 'a';",
    'namespace A 1.5;',
];
foreach ($codes as $code) {
    try {
        eval($code);
    } catch (ParseError $e) {
        echo $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
syntax error, unexpected variable "$x", expecting "{"
syntax error, unexpected variable "$x", expecting "{"
syntax error, unexpected variable "$x", expecting "{"
syntax error, unexpected double-quoted string "a", expecting "{"
syntax error, unexpected single-quoted string "a", expecting "{"
syntax error, unexpected floating-point number "1.5", expecting "{"

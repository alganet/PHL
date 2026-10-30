--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An octal literal with an 8 or a 9 is php's "Invalid numeric literal", and an exponent needs its digits
--FILE--
<?php
foreach (['$a = 08;', '$a = 0778;', '$a = 0_9;', 'switch (1) { case 09: }', '$a = 1e;', '$a = 1.5e + 1;', '$a = 1e+;'] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": compiled\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
var_dump(08.5, 08e1, 0_7, 017_7, 1e5, 1E-2, 00);
?>
--EXPECT--
"$a = 08;": Invalid numeric literal
"$a = 0778;": Invalid numeric literal
"$a = 0_9;": Invalid numeric literal
"switch (1) { case 09: }": Invalid numeric literal
"$a = 1e;": syntax error, unexpected identifier "e"
"$a = 1.5e + 1;": syntax error, unexpected identifier "e"
"$a = 1e+;": syntax error, unexpected identifier "e"
float(8.5)
float(80)
int(7)
int(127)
float(100000)
float(0.01)
int(0)

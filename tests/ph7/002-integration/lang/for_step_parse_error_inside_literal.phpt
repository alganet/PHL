--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A syntax error inside a `for` step clause is reported ahead of the body's
--DESCRIPTION--
php parses the step clause of a `for` before the body it compiles after, so a
syntax error inside the step -- inside an array literal, a call's argument list
or an interpolated string included -- is the error reported, not one in the
body. This engine read the step ahead only as an expression tree, which leaves
those three unparsed, and named the body's error instead.
--FILE--
<?php
/* php parses a `for` step clause before the body it compiles after, so a syntax
 * error inside the step is the one reported -- one inside an array literal, a
 * call's argument list or an interpolated string as much as a bare one. */
$cases = [
    'array literal'   => 'for (;;[1 2]) { $x = ; }',
    'call arguments'  => 'for (;;f(1 2)) { $x = ; }',
    'interpolation'   => 'for (;;$a = "{$b c}") { $x = ; }',
    'bare'            => 'for (;;1 2) { $x = ; }',
    'body only'       => 'for (;;[1, 2]) { $x = ; }',
];
foreach ($cases as $name => $code) {
    try {
        eval($code);
    } catch (ParseError $e) {
        echo "$name: ", $e->getMessage(), "\n";
    }
}
for ($i = 0; $i < 2; $i++, [$a, $b] = [$i, 2 * $i]) {
    echo $i;
}
echo " $a $b\n";
?>
--EXPECT--
array literal: syntax error, unexpected integer "2", expecting "]"
call arguments: syntax error, unexpected integer "2", expecting ")"
interpolation: syntax error, unexpected identifier "c", expecting "->" or "?->" or "["
bare: syntax error, unexpected integer "2", expecting ")"
body only: syntax error, unexpected token ";"
01 2 4

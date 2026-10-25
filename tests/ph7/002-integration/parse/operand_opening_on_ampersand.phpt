--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An operand opening on & where no reference is taken is refused at the &
--FILE--
<?php
foreach ([
    'echo &$a;',
    'return &$a;',
    'if (&$a) {}',
    'switch (&$a) {}',
    'for (;; &$a) {}',
    'for (;; $i, &$a) {}',
    'for (& ;;) {}',
    '$x = $a ? &$b : 1;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$a = 1; $b = 2;
$x = [&$a, "k" => &$b];
$y = array(&$a, 1 => &$b);
$z = &$a;
foreach ([1] as &$v) {}
$x[0] = 5; $y[1] = 6;
echo $a, $b, $z, "\n";
--EXPECT--
"echo &$a;": syntax error, unexpected token "&" @1
"return &$a;": syntax error, unexpected token "&", expecting ";" @1
"if (&$a) {}": syntax error, unexpected token "&" @1
"switch (&$a) {}": syntax error, unexpected token "&" @1
"for (;; &$a) {}": syntax error, unexpected token "&", expecting ")" @1
"for (;; $i, &$a) {}": syntax error, unexpected token "&" @1
"for (& ;;) {}": syntax error, unexpected token "&", expecting ";" @1
"$x = $a ? &$b : 1;": syntax error, unexpected token "&" @1
565

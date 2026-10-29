--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parse error in eval() stays a catchable ParseError when a compile fatal follows it
--FILE--
<?php
foreach ([
    '$x = ; goto nowhere;',
    'FOO = 1 : ; goto a ;',
    '$x = ; class A { abstract function f(); }',
    'class A { abstract function f(); function g() { $x = ; } }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
echo "done\n";
--EXPECT--
"$x = ; goto nowhere;": syntax error, unexpected token ";" @1
"FOO = 1 : ; goto a ;": syntax error, unexpected token "=" @1
"$x = ; class A { abstract function f(); }": syntax error, unexpected token ";" @1
"class A { abstract function f(); function g() { $x = ; } }": syntax error, unexpected token ";" @1
done

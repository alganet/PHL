--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`static :` is a named argument's label only where an argument opens; elsewhere the colon wants the `::`
--FILE--
<?php
foreach ([
    'echo static : 1;',
    '$x = static : 1;',
    '$x = [static : 1];',
    '$x = $a ? static : 1;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
function f($static) { return $static; }
echo f(static: 7), "\n";
--EXPECT--
"echo static : 1;": syntax error, unexpected token ":", expecting "::" @1
"$x = static : 1;": syntax error, unexpected token ":", expecting "::" @1
"$x = [static : 1];": syntax error, unexpected token ":", expecting "::" @1
"$x = $a ? static : 1;": syntax error, unexpected token ":", expecting "::" @1
7

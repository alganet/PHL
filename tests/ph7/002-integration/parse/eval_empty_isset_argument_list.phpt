--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
eval() and empty() take one expression, isset() at least one
--FILE--
<?php
foreach ([
    'eval();',
    'echo eval(), "x\n";',
    'f(eval());',
    'eval(1, 2);',
    'empty($a, $b);',
    'isset();',
    'isset ( ) -> d $c ;',
    'eval() -> d;',
    'var_dump(isset($q, $r), empty([1])); eval("echo 5;"); echo "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"eval();": syntax error, unexpected token ")" @1
"echo eval(), \"x\\n\";": syntax error, unexpected token ")" @1
"f(eval());": syntax error, unexpected token ")" @1
"eval(1, 2);": syntax error, unexpected token "," @1
"empty($a, $b);": syntax error, unexpected token "," @1
"isset();": syntax error, unexpected token ")" @1
"isset ( ) -> d $c ;": syntax error, unexpected token ")" @1
"eval() -> d;": syntax error, unexpected token ")" @1
bool(false)
bool(false)
5

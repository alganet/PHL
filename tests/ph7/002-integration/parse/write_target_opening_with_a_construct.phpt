--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A write target opening with a construct no variable starts with is named at that construct
--FILE--
<?php
foreach ([
    '--print 1;',
    'f(++fn() => 1);',
    '--static fn() => 1;',
    '--include "x";',
    '--isset($a);',
    '--die(1);',
    '--`ls`;',
    '--yield from $a;',
    '$a =& eval("1");',
    'unset(print 1);',
    'foreach ($a as isset($b)) {}',
    '$x = [&isset($a)];',
    '--array(1);',
] as $src) {
    try {
        eval($src);
    } catch (Error $e) {
        echo json_encode($src), ": ", get_class($e), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"--print 1;": ParseError: syntax error, unexpected token "print" @1
"f(++fn() => 1);": ParseError: syntax error, unexpected token "fn" @1
"--static fn() => 1;": ParseError: syntax error, unexpected token "fn", expecting "::" @1
"--include \"x\";": ParseError: syntax error, unexpected token "include" @1
"--isset($a);": ParseError: syntax error, unexpected token "isset" @1
"--die(1);": ParseError: syntax error, unexpected token "exit" @1
"--`ls`;": ParseError: syntax error, unexpected token "`" @1
"--yield from $a;": ParseError: syntax error, unexpected token "yield from" @1
"$a =& eval(\"1\");": ParseError: syntax error, unexpected token "eval" @1
"unset(print 1);": ParseError: syntax error, unexpected token "print" @1
"foreach ($a as isset($b)) {}": ParseError: syntax error, unexpected token "isset" @1
"$x = [&isset($a)];": ParseError: syntax error, unexpected token "isset" @1
"--array(1);": ParseError: syntax error, unexpected token ";", expecting "->" or "?->" or "[" @1

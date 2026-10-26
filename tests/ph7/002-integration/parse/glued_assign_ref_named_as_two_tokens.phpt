--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A refused =& is named as php reads it, an = then an &
--FILE--
<?php
foreach ([
    'function f($b = & null) {}',
    'class C { public $p =& null; }',
    'class C { const K = & 1; }',
    'const K = &1;',
    'function g() { static $s = & $a; }',
    'list($a) =& $b;',
    'echo =& $a;',
    '$a ? =& $b : 1;',
    'for (=& $a;;) {}',
    'foreach ($a as =& $v) {}',
    'unset($a =& $b);',
    '$s = "{$a =& $b}";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function f($b = & null) {}": syntax error, unexpected token "&" @1
"class C { public $p =& null; }": syntax error, unexpected token "&" @1
"class C { const K = & 1; }": syntax error, unexpected token "&" @1
"const K = &1;": syntax error, unexpected token "&" @1
"function g() { static $s = & $a; }": syntax error, unexpected token "&" @1
"list($a) =& $b;": syntax error, unexpected token "&" @1
"echo =& $a;": syntax error, unexpected token "=" @1
"$a ? =& $b : 1;": syntax error, unexpected token "=" @1
"for (=& $a;;) {}": syntax error, unexpected token "=", expecting ";" @1
"foreach ($a as =& $v) {}": syntax error, unexpected token "=" @1
"unset($a =& $b);": syntax error, unexpected token "=", expecting "->" or "?->" or "[" @1
"$s = \"{$a =& $b}\";": syntax error, unexpected token "=", expecting "->" or "?->" or "[" @1

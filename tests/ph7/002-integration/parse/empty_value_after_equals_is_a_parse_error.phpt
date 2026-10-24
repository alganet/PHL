--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty value after = in a constant, enum case or static declaration is php's parse error
--DESCRIPTION--
php's grammar wants an expression after the `=`; what stands there instead is
the token it names.
--FILE--
<?php
foreach ([
    'enum EvA: int { case A = ; }',
    'enum EvB: int { case A = }',
    'class EvC { const C = ; }',
    'class EvD { const C = }',
    'class EvE { const C = 1, D = ; }',
    'interface EvF { const C = ; }',
    'trait EvG { const C = ; }',
    'const EVX = ;',
    'const EVY = 1, EVZ = ;',
    'function evf() { static $x = ; }',
    'function evg() { static $x = 1, $y = ; }',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
var_dump(defined('EVY'), function_exists('evf'));
?>
--EXPECT--
"enum EvA: int { case A = ; }": syntax error, unexpected token ";" @1
"enum EvB: int { case A = }": syntax error, unexpected token "}" @1
"class EvC { const C = ; }": syntax error, unexpected token ";" @1
"class EvD { const C = }": syntax error, unexpected token "}" @1
"class EvE { const C = 1, D = ; }": syntax error, unexpected token ";" @1
"interface EvF { const C = ; }": syntax error, unexpected token ";" @1
"trait EvG { const C = ; }": syntax error, unexpected token ";" @1
"const EVX = ;": syntax error, unexpected token ";" @1
"const EVY = 1, EVZ = ;": syntax error, unexpected token ";" @1
"function evf() { static $x = ; }": syntax error, unexpected token ";" @1
"function evg() { static $x = 1, $y = ; }": syntax error, unexpected token ";" @1
bool(false)
bool(false)

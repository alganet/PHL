--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A new or clone after an operand, or before nothing it takes, is php's syntax error
--FILE--
<?php
foreach ([
    '$x new match(1){};',
    '$a ?? E new throw ( "x" ) ;',
    '$r = clone public $o;',
    '1 clone $a;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$o = clone new stdClass;
$p = null ?: new stdClass;
$q = false ? 1 : clone $o;
echo get_class($o), get_class($p), get_class($q), "\n";
--EXPECT--
"$x new match(1){};": syntax error, unexpected token "new" @1
"$a ?? E new throw ( \"x\" ) ;": syntax error, unexpected token "new" @1
"$r = clone public $o;": syntax error, unexpected token "public" @1
"1 clone $a;": syntax error, unexpected token "clone" @1
stdClassstdClassstdClass

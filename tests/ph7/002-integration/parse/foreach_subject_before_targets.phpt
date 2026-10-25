--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A foreach's iterated expression is judged before its targets
--FILE--
<?php
foreach ([
    'foreach ( $arr $v $k => & as ) { }',
    'foreach ($a $b as) {}',
    'foreach ($a as) {}',
    'foreach ([function() { return 1; }] as $f) echo $f(); foreach (match(1) { 1 => [3] } as $v) echo $v; echo "\n";',
    'foreach ([new class { public $p = 2; }] as $o) echo $o->p; foreach ([1, 2] as $k => $v) echo $k, $v; echo "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"foreach ( $arr $v $k => & as ) { }": syntax error, unexpected variable "$v" @1
"foreach ($a $b as) {}": syntax error, unexpected variable "$b" @1
"foreach ($a as) {}": syntax error, unexpected token ")" @1
13
20112

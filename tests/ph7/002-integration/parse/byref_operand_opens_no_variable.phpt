--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
After a by-reference `&` in an array entry or a foreach value, a token that opens no variable is named bare
--FILE--
<?php
foreach ([
    '$a = [ & -1 ];',
    '$a = [ & clone $x ];',
    '$a = [ 1 => & (int) $x ];',
    '$a = array( & @$x );',
    '$a = [ & function ( ;',
    '$a = [ 1 => & fn ( ;',
    '$a = [ & match ( ;',
    '$a = [ & 1.5 ( ;',
    'foreach ($y as & clone $x) {}',
    'foreach ($y as & function () {}) {}',
    'foreach ($y as & function ( ;',
    'foreach ($y as $k => & fn ( ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$x = 1;
$y = [1, 2];
$a = [ & $x, 'k' => & $y[0] ];
$a[0] = 5;
$a['k'] = 7;
foreach ($y as & $v) {
    $v *= 10;
}
unset($v);
echo $x, " ", implode(",", $y), "\n";
--EXPECT--
"$a = [ & -1 ];": syntax error, unexpected token "-" @1
"$a = [ & clone $x ];": syntax error, unexpected token "clone" @1
"$a = [ 1 => & (int) $x ];": syntax error, unexpected token "(int)" @1
"$a = array( & @$x );": syntax error, unexpected token "@" @1
"$a = [ & function ( ;": syntax error, unexpected token "function" @1
"$a = [ 1 => & fn ( ;": syntax error, unexpected token "fn" @1
"$a = [ & match ( ;": syntax error, unexpected token "match" @1
"$a = [ & 1.5 ( ;": syntax error, unexpected floating-point number "1.5" @1
"foreach ($y as & clone $x) {}": syntax error, unexpected token "clone" @1
"foreach ($y as & function () {}) {}": syntax error, unexpected token "function" @1
"foreach ($y as & function ( ;": syntax error, unexpected token "function" @1
"foreach ($y as $k => & fn ( ;": syntax error, unexpected token "fn" @1
5 70,20

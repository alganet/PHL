--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A match arm's result opening on `&` is php's syntax error at the `&`: a result is an expression, not a reference
--FILE--
<?php
foreach ([
    '$x = match ( 1 ) { 1 => & 1 } ;',
    '$x = match ( 1 ) { 1 , 2 => & $a } ;',
    '$x = match ( 1 ) { 1 => 2 , default => & $a } ;',
    '$a = 3; $x = match ( 1 ) { 1 => $a & 1 } ;',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": compiled\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"$x = match ( 1 ) { 1 => & 1 } ;": syntax error, unexpected token "&"
"$x = match ( 1 ) { 1 , 2 => & $a } ;": syntax error, unexpected token "&"
"$x = match ( 1 ) { 1 => 2 , default => & $a } ;": syntax error, unexpected token "&"
"$a = 3; $x = match ( 1 ) { 1 => $a & 1 } ;": compiled

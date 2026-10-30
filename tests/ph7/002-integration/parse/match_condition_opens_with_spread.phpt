--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A spread or a `(void)` opening a match condition is php's error there, wanting the arm list's `}` or the `=>`
--FILE--
<?php
foreach ([
    '$x = match ( $a ) { ... 1 => 2 } ;',
    '$x = match ( $a ) { 1 , ... 2 => 3 } ;',
    '$x = match ( $a ) { 1 => 2 , ... default => 4 } ;',
    '$x = match ( $a ) { (void) 1 => 2 } ;',
    '$x = match ( $a ) { 1 , (void) 2 => 3 } ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"$x = match ( $a ) { ... 1 => 2 } ;": syntax error, unexpected token "...", expecting "}"
"$x = match ( $a ) { 1 , ... 2 => 3 } ;": syntax error, unexpected token "...", expecting "=>"
"$x = match ( $a ) { 1 => 2 , ... default => 4 } ;": syntax error, unexpected token "...", expecting "}"
"$x = match ( $a ) { (void) 1 => 2 } ;": syntax error, unexpected token "(void)", expecting "}"
"$x = match ( $a ) { 1 , (void) 2 => 3 } ;": syntax error, unexpected token "(void)", expecting "=>"

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A match subject or arm list the file ends in reports its own parse error before the unclosed bracket
--FILE--
<?php
foreach ([
    '$x = match($a 1',
    '$x = match($a',
    '$x = match($a) { 1 => 2 3',
    '$x = match($a) { 1 => 2, default => 3',
    '$x = match($a) { 1 => 2, 1 2 => 3',
    '$x = match($a) { default => 1, default => 2',
    '$x = match($a) { 1 => 2 }; $y = match($b) { 3 =>',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
echo match(2) { 1 => 'a', 2 => 'b' }, "\n";
?>
--EXPECT--
"$x = match($a 1": syntax error, unexpected integer "1" @1
"$x = match($a": Unclosed '(' @1
"$x = match($a) { 1 => 2 3": syntax error, unexpected integer "3", expecting "}" @1
"$x = match($a) { 1 => 2, default => 3": Unclosed '{' @1
"$x = match($a) { 1 => 2, 1 2 => 3": syntax error, unexpected integer "2", expecting "=>" @1
"$x = match($a) { default => 1, default => 2": Unclosed '{' @1
"$x = match($a) { 1 => 2 }; $y = match($b) { 3 =>": Unclosed '{' @1
b

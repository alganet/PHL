--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A name and a `:` after an argument's spread is no named argument: the `:` is php's error, wanting the `)`
--FILE--
<?php
foreach ([
    'f( ... b : 2 );',
    'f( 1, ... b : 2 );',
    'new A( 1 , ... b : 2 , ... $c ) ;',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": compiled\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    } catch (Error $e) {
        echo json_encode($src), ": ", get_class($e), "\n";
    }
}
function g(...$a) { return count($a); }
echo g(...[1, 2], ...[3]), "\n";
?>
--EXPECT--
"f( ... b : 2 );": syntax error, unexpected token ":", expecting ")"
"f( 1, ... b : 2 );": syntax error, unexpected token ":", expecting ")"
"new A( 1 , ... b : 2 , ... $c ) ;": syntax error, unexpected token ":", expecting ")"
3

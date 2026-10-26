--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ( after a block or a body opens a group, not a call's arguments
--FILE--
<?php
foreach ([
    'try { } ( catch A $e ) { }',
    'if (1) { } ( default A );',
    '{ } ( catch A );',
    '$o = new stdClass; $o->{"m"}( catch A );',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class C { static function f($x) { return $x; } }
$n = "f";
echo C::{$n}(5), "\n";
--EXPECT--
"try { } ( catch A $e ) { }": syntax error, unexpected token "catch" @1
"if (1) { } ( default A );": syntax error, unexpected token "default" @1
"{ } ( catch A );": syntax error, unexpected token "catch" @1
"$o = new stdClass; $o->{\"m\"}( catch A );": syntax error, unexpected identifier "A", expecting ":" @1
5

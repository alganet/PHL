--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Empty braces after a member operator name their closing brace
--FILE--
<?php
foreach ([
    '$a->{};',
    '$a::{};',
    '$a->{ };',
    '$a?->{};',
    'f($a->{});',
    '$o = new stdClass; $o->{"k"} = 2; echo $o->k, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a->{};": syntax error, unexpected token "}" @1
"$a::{};": syntax error, unexpected token "}" @1
"$a->{ };": syntax error, unexpected token "}" @1
"$a?->{};": syntax error, unexpected token "}" @1
"f($a->{});": syntax error, unexpected token "}" @1
2

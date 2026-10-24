--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A DNF type group and a bare intersection are judged by php's grammar
--DESCRIPTION--
A group's members are type names joined by `&`, at least two, and the group is
only ever part of a union; a bare intersection never mixes with one.
--FILE--
<?php
foreach ([
    'function dnf1(( ) $x) {}',
    'function dnf2((public $x) {}',
    'function dnf3((A&B $x) {}',
    'function dnf4((A|B) $x) {}',
    'function dnf5((A) $x) {}',
    'function dnf6((A&) $x) {}',
    'function dnf7(((A&B)) $x) {}',
    'function dnf8((A&B) $x) {}',
    'function dnf9((A&B)&C $x) {}',
    'function dnf10(A&B|C $x) {}',
    'function dnf11(A|B&C $x) {}',
    'function dnf12(): A&B|C {}',
    'function dnf13(): (A&B) {}',
    'class DnfK { public (A&B) $p; }',
    'function dnf14((A&B)|C $x, A|(B&C) $y, (A&B)|null $z, A&B $w) {}',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
?>
--EXPECT--
"function dnf1(( ) $x) {}": syntax error, unexpected token ")" @1
"function dnf2((public $x) {}": syntax error, unexpected token "public" @1
"function dnf3((A&B $x) {}": syntax error, unexpected variable "$x", expecting token "&" or ")" @1
"function dnf4((A|B) $x) {}": syntax error, unexpected token "|", expecting token "&" @1
"function dnf5((A) $x) {}": syntax error, unexpected token ")", expecting token "&" @1
"function dnf6((A&) $x) {}": syntax error, unexpected token ")" @1
"function dnf7(((A&B)) $x) {}": syntax error, unexpected token "(" @1
"function dnf8((A&B) $x) {}": syntax error, unexpected variable "$x", expecting "|" @1
"function dnf9((A&B)&C $x) {}": syntax error, unexpected token "&", expecting "|" @1
"function dnf10(A&B|C $x) {}": syntax error, unexpected token "|", expecting variable @1
"function dnf11(A|B&C $x) {}": syntax error, unexpected token "&", expecting variable @1
"function dnf12(): A&B|C {}": syntax error, unexpected token "|", expecting "{" @1
"function dnf13(): (A&B) {}": syntax error, unexpected token "{", expecting "|" @1
"class DnfK { public (A&B) $p; }": syntax error, unexpected variable "$p", expecting "|" @1
"function dnf14((A&B)|C $x, A|(B&C) $y, (A&B)|null $z, A&B $w) {}": ran

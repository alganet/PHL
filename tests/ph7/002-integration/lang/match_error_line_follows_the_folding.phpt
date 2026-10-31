--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unhandled match stands on the line php's condition folding leaves it on
--FILE--
<?php
const MINE = 3;
function f() { return 9; }
$x = 7;
$cases = [
    'a folded constant stands on the subject' => fn() => match (
        $x
    ) {
        false => 1,
    },
    'an engine constant folds too' => fn() => match (
        $x
    ) {
        PHP_INT_MAX => 1,
    },
    'a folded expression' => fn() => match (
        $x
    ) {
        1 + 2 => 1,
    },
    'a literal keeps its own line' => fn() => match (
        $x
    ) {
        5 => 1,
    },
    'a user constant is compiled where it stands' => fn() => match (
        $x
    ) {
        MINE => 1,
    },
    'a jump table stands on the subject' => fn() => match (
        $x
    ) {
        1 => 1,
        2 => 2,
    },
    'the last operand of the subject' => fn() => match (f(
        1,
        2
    )) {
        'a' => 1, 'b' => 2,
    },
    'the last operand of the last condition' => fn() => match ($x) {
        1 => 1,
        f(
            1
        ) => 2,
    },
    'folding stops at the first condition that is no int or string' => fn() => match ($x) {
        false,
        1 + 2 => 1,
    },
    'joined string literals' => fn() => match ($x) {
        "x"
        . "y" => 1,
    },
    'the whole subject on the keyword line' => fn() => match ($x and true or true) {
        false => $x,
    },
];
foreach ($cases as $what => $case) {
    try {
        $case();
    } catch (\UnhandledMatchError $e) {
        echo $what, ': line ', $e->getLine(), "\n";
    }
}
?>
--EXPECT--
a folded constant stands on the subject: line 7
an engine constant folds too: line 12
a folded expression: line 17
a literal keeps its own line: line 24
a user constant is compiled where it stands: line 29
a jump table stands on the subject: line 32
the last operand of the subject: line 39
the last operand of the last condition: line 46
folding stops at the first condition that is no int or string: line 51
joined string literals: line 55
the whole subject on the keyword line: line 57

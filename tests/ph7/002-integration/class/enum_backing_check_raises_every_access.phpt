--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum's backing values are checked at every constant fetch until they pass
--FILE--
<?php
function show(callable $f) {
    try {
        var_dump($f());
    } catch (Throwable $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
}

enum Twice: int {
    case First = 7;
    case Second = 7;
    const LIMIT = 3;
}

// cases() makes the cases without checking them
show(fn() => count(Twice::cases()));
// a case fetch, a plain constant fetch and from() check every case, every time
show(fn() => Twice::First);
show(fn() => Twice::First);
show(fn() => Twice::LIMIT);
show(fn() => Twice::from(7));
// from() refuses a wrong argument type before it looks at the cases
show(fn() => Twice::tryFrom('seven'));
// constant() reads one case without the whole-enum check
show(fn() => constant('Twice::Second'));

const HALF = 4.0;
enum Odd: int {
    case Whole = HALF;
    case Text = 'x';
}
show(fn() => Odd::cases()[1]->value);
show(fn() => Odd::Whole);
show(fn() => Odd::Whole);

enum Letters: string {
    case A = 'a';
    case B = 'b';
}
show(fn() => Letters::B);
show(fn() => Letters::from('a'));
show(fn() => Letters::tryFrom(1));
?>
--EXPECT--
int(2)
Error: Duplicate value in enum Twice for cases First and Second
Error: Duplicate value in enum Twice for cases First and Second
Error: Duplicate value in enum Twice for cases First and Second
Error: Duplicate value in enum Twice for cases First and Second
TypeError: Twice::tryFrom(): Argument #1 ($value) must be of type int, string given
enum(Twice::Second)
string(1) "x"
TypeError: Enum case type float does not match enum backing type int
TypeError: Enum case type float does not match enum backing type int
enum(Letters::B)
enum(Letters::A)
NULL

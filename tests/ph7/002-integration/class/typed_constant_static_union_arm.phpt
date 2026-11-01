--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static arm of a typed class constant's union is the class it is read through
--FILE--
<?php
enum Suit {
    case Hearts;
    const static|stdClass FIRST = Suit::Hearts;
    const static|int|null COUNT = 1;
}
var_dump(Suit::FIRST, Suit::COUNT);

class Box {
    const static|int SIZE = 4;
}
var_dump(Box::SIZE);

enum Other {
    case Only;
    const static|stdClass BORROWED = Suit::Hearts;
}
try {
    var_dump(Other::BORROWED);
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
--EXPECT--
enum(Suit::Hearts)
int(1)
int(4)
Cannot assign Suit to class constant Other::BORROWED of type stdClass|static

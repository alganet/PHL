--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Generators delegating to one shared generator answer current() and key() from its live position
--FILE--
<?php
function source() {
    yield "a" => 1;
    yield "b" => 2;
    yield "c" => 3;
    return "done";
}
function relay($g) {
    $r = yield from $g;
    echo "relay got $r\n";
}
function relay2($g) {
    yield from relay($g);
}
$s = source();
$x = relay($s);
$y = relay2($s);
var_dump($x->key(), $x->current(), $y->key(), $y->current());
$x->next();
// $y has not moved, but the generator it delegates to has
var_dump($y->key(), $y->current());
$y->next();
var_dump($x->key(), $x->current(), $s->key(), $s->current());
?>
--EXPECT--
string(1) "a"
int(1)
string(1) "a"
int(1)
string(1) "b"
int(2)
string(1) "c"
int(3)
string(1) "c"
int(3)

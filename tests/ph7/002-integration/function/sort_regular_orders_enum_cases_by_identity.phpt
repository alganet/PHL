--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SORT_REGULAR orders enum cases by identity so equal cases group
--FILE--
<?php
// SORT_REGULAR calls two different enum cases uncomparable, so php's sorts
// order them by identity instead: equal cases group (array_unique keeps one)
// and any other value sorts ahead of a case
enum Role: string {
    case Admin = 'admin';
    case Editor = 'editor';
    case Viewer = 'viewer';
}
enum Suit { case Hearts; case Spades; case Clubs; }
$roles = [Role::Admin, Role::Editor, Role::Viewer];
$suits = [Suit::Hearts, Suit::Spades, Suit::Clubs];

function names(array $a): string {
    return json_encode(array_map(fn($v) => $v instanceof UnitEnum ? $v->name : $v, $a));
}

$granted = [Role::Editor, Role::Admin, Role::Editor, Role::Viewer, Role::Admin];
echo names(array_unique($granted, SORT_REGULAR)), "\n";

$hand = [Suit::Clubs, Suit::Hearts, Suit::Clubs, Suit::Spades];
$ref = Suit::Hearts;
$hand[] = &$ref;
echo names(array_unique($hand, SORT_REGULAR)), "\n";

$a = [Suit::Clubs, Suit::Hearts, Suit::Spades];
sort($a); echo names($a), "\n";
rsort($a); echo names($a), "\n";
$a = ['c' => Suit::Clubs, 'h' => Suit::Hearts, 's' => Suit::Spades];
asort($a); echo names($a), "\n";
arsort($a); echo names($a), "\n";

$mixed = [Suit::Spades, 3, Suit::Clubs, "x", null, Suit::Hearts, 1.5, Suit::Spades];
sort($mixed); echo names($mixed), "\n";
rsort($mixed); echo names($mixed), "\n";
echo names(array_unique($mixed, SORT_REGULAR)), "\n";

$col = [Suit::Spades, Suit::Hearts, Suit::Clubs];
$val = [1, 2, 3];
array_multisort($col, $val);
echo names($col), ' ', names($val), "\n";

// comparison operators are untouched: two cases stay uncomparable
var_dump(Suit::Hearts < Suit::Spades, Suit::Hearts > Suit::Spades, Suit::Hearts == Suit::Spades);
--EXPECT--
{"0":"Editor","1":"Admin","3":"Viewer"}
{"0":"Clubs","1":"Hearts","3":"Spades"}
["Hearts","Spades","Clubs"]
["Clubs","Spades","Hearts"]
{"h":"Hearts","s":"Spades","c":"Clubs"}
{"c":"Clubs","s":"Spades","h":"Hearts"}
[null,1.5,3,"x","Hearts","Spades","Spades","Clubs"]
["Clubs","Spades","Spades","Hearts","x",3,1.5,null]
{"0":"Clubs","1":"Spades","3":"Hearts","4":"x","5":3,"6":1.5,"7":null}
["Hearts","Spades","Clubs"] [2,1,3]
bool(false)
bool(false)
bool(false)

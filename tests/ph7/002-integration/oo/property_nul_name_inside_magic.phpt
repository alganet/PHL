--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A NUL-prefixed property name inside its own magic accessor is refused
--FILE--
<?php
class A {
    public $log = [];
    function __get($p) { $this->log[] = "get " . bin2hex($p); if ($p === "\0x") { return $this->$p; } return 1; }
    function __set($p, $v) { $this->log[] = "set " . bin2hex($p); if ($p === "\0x") { $this->$p = $v; } }
    function __isset($p) { $this->log[] = "isset " . bin2hex($p); return isset($this->$p); }
    function __unset($p) { $this->log[] = "unset " . bin2hex($p); if ($p === "\0x") { unset($this->$p); } }
}
$a = new A;
foreach ([
    'outer get' => fn() => $a->{"\0y"},
    'outer set' => fn() => $a->{"\0y"} = 1,
    'outer isset' => fn() => isset($a->{"\0y"}),
    'outer unset' => function () use ($a) { unset($a->{"\0y"}); },
    'inner get' => fn() => $a->{"\0x"},
    'inner set' => fn() => $a->{"\0x"} = 2,
    'inner unset' => function () use ($a) { unset($a->{"\0x"}); },
] as $k => $f) {
    try { var_dump($f()); echo "$k ok\n"; } catch (Error $e) { echo "$k: ", $e->getMessage(), "\n"; }
}
print_r($a->log);
class B { function __get($p) { return (new B2)->$p; } }
class B2 { function __get($p) { return "b2 " . bin2hex($p); } }
var_dump((new B)->{"\0z"});
--EXPECT--
int(1)
outer get ok
int(1)
outer set ok
bool(false)
outer isset ok
NULL
outer unset ok
inner get: Cannot access property starting with "\0"
inner set: Cannot access property starting with "\0"
inner unset: Cannot access property starting with "\0"
Array
(
    [0] => get 0079
    [1] => set 0079
    [2] => isset 0079
    [3] => unset 0079
    [4] => get 0078
    [5] => set 0078
    [6] => unset 0078
)
string(7) "b2 007a"

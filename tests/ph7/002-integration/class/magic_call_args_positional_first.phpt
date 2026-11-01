--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
__call receives its positional arguments before the named ones
--FILE--
<?php
class Trampoline {
    public function __call($name, $args) { echo "$name ", json_encode($args), "\n"; }
}
$o = new Trampoline;
$o->written(1, b: 2, c: 3);
$o->named(a: 1);
$o->spread(...[1, 2], ...['x' => 3]);
$o->namedFirst(...['a' => 1], ...[2]);
call_user_func([$o, 'callback'], 5, k: 6);
--EXPECT--
written {"0":1,"b":2,"c":3}
named {"a":1}
spread {"0":1,"1":2,"x":3}
namedFirst {"0":2,"a":1}
callback {"0":5,"k":6}

--TEST--
A magic call whose arguments are spread with string keys packs them as named arguments every time
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
class M {
    public function __call($name, $args) { return $name . '=' . json_encode($args); }
    public static function __callStatic($name, $args) { return 'S:' . $name . '=' . json_encode($args); }
}
$o = new M;
$named = ['p' => 3, 'q' => 4];
for ($i = 0; $i < 3; $i++) {
    echo $o->a(1, ...$named), "\n";
    echo M::b(...[1, 2], ...$named), "\n";
    echo [$o, 'c'](...$named), "\n";
    echo call_user_func([$o, 'd'], 0, ...$named), "\n";
    echo (new class { public function __call($n, $a) { return "$n:" . json_encode($a); } })->e(...$named), "\n";
}
?>
--EXPECT--
a={"0":1,"p":3,"q":4}
S:b={"0":1,"1":2,"p":3,"q":4}
c={"p":3,"q":4}
d={"0":0,"p":3,"q":4}
e:{"p":3,"q":4}
a={"0":1,"p":3,"q":4}
S:b={"0":1,"1":2,"p":3,"q":4}
c={"p":3,"q":4}
d={"0":0,"p":3,"q":4}
e:{"p":3,"q":4}
a={"0":1,"p":3,"q":4}
S:b={"0":1,"1":2,"p":3,"q":4}
c={"p":3,"q":4}
d={"0":0,"p":3,"q":4}
e:{"p":3,"q":4}

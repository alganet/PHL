--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A private hooked property's hooks are not a subclass's same-named ones
--FILE--
<?php
// A private hooked property keeps its own hooks when a subclass declares
// a property of the same name with hooks of its own: the parent's methods
// read and write the parent's property through the parent's hooks, and a
// subclass's hook running does not stand in for the parent's.
class P {
    private int $x = 1 { get => $this->x + 1000; set => $value * 2; }
    function r() {
        var_dump($this->x);
        $this->x = 5; var_dump($this->x);
        $this->x++; var_dump($this->x);
        $this->x += 3; var_dump($this->x);
        $this->x ??= 9; var_dump($this->x);
        var_dump(get_object_vars($this));
        foreach ($this as $k => $v) echo "$k=$v\n";
        echo json_encode($this), "\n";
        var_export($this); echo "\n";
    }
}
class C extends P { public int $x = 2 { get => $this->x * 10; set => $value + 100; } }
$c = new C;
$c->r();
var_dump($c->x);
$c->x = 3;
var_dump($c->x);
var_dump($c);

trait T { private int $y = 1 { get => $this->y + 500; } function ty() { var_dump($this->y); } }
class U { use T; }
class V extends U { public int $y = 4 { get => $this->y - 1; } }
(new V)->ty();

// A protected property is overridden, so the subclass's hook is the one.
class Pr { protected int $z = 1 { get => $this->z + 1; } function r() { var_dump($this->z); } }
class Ch extends Pr { protected int $z = 2 { get => $this->z + 50; } }
(new Ch)->r();

// Inside the subclass's hook for its own $w, the parent's private $w is
// another property, and reading it runs the parent's hook.
class P2 { private int $w = 1 { get => $this->w + 1000; } function pw() { return $this->w; } }
class C2 extends P2 { public int $w = 2 { get => $this->pw() + $this->w; } }
var_dump((new C2)->w);
--EXPECT--
int(1001)
int(1010)
int(3022)
int(7050)
int(7050)
array(1) {
  ["x"]=>
  int(7050)
}
x=7050
{"x":20}
\C::__set_state(array(
   'x' => 7050,
   'x' => 20,
))
int(20)
int(1030)
object(C)#1 (2) {
  ["x":"P":private]=>
  int(6050)
  ["x"]=>
  int(103)
}
int(501)
int(52)
int(1003)

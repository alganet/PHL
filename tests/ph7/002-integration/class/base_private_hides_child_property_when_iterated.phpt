--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A base class's private property hides a child's same-named property from the base's foreach and get_object_vars
--FILE--
<?php
class A {
    private $v1 { get => 'A1'; }
    private $b2 = 'A2';
    private $v3 { get => 'A3'; }
    protected $v4 { get => 'A4'; }
    private $v5 { set($x) { } }
    public function each() { $o = []; foreach ($this as $k => $v) $o[] = "$k=$v"; return implode(',', $o); }
    public function vars() { return json_encode(get_object_vars($this)); }
}
class B extends A {
    public $v1 = 'B1';
    public $b2 { get => 'B2'; }
    public $v3 { get => 'B3'; }
    public $v4 { get => 'B4'; }
    public $v5 = 'B5';
}
$b = new B;
echo $b->each(), "\n", $b->vars(), "\n";
$o = []; foreach ($b as $k => $v) $o[] = "$k=$v"; echo implode(',', $o), "\n";
echo json_encode(get_object_vars($b)), "\n";

#[AllowDynamicProperties]
class A2 {
    private int $u;
    private $x = 'Ax';
    private $y = 'Ay';
    public function each() { $o = []; foreach ($this as $k => $v) $o[] = "$k=" . json_encode($v); return implode(',', $o); }
    public function vars() { return json_encode(get_object_vars($this)); }
    public function drop() { unset($this->y); }
}
#[AllowDynamicProperties]
class B2 extends A2 {
    public $u = 'Bu';
    public $x = 'Bx';
    public $y = 'By';
    public function beach() { $o = []; foreach ($this as $k => $v) $o[] = "$k=" . json_encode($v); return implode(',', $o); }
}
$b = new B2;
$b->dyn = 'D';
echo $b->each(), "\n", $b->vars(), "\n", $b->beach(), "\n";
$b->drop();
echo $b->each(), "\n", $b->vars(), "\n";
--EXPECT--
v1=A1,b2=A2,v3=A3,v4=B4
{"v1":"A1","b2":"A2","v3":"A3","v4":"B4"}
v4=B4,v1=B1,b2=B2,v3=B3,v5=B5
{"v4":"B4","v1":"B1","b2":"B2","v3":"B3","v5":"B5"}
x="Ax",y="Ay",dyn="D"
{"x":"Ax","y":"Ay","dyn":"D"}
u="Bu",x="Bx",y="By",dyn="D"
x="Ax",dyn="D"
{"x":"Ax","dyn":"D"}

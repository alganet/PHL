--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A readonly property read as an unset() key is a read; one the unset reaches through is refused
--FILE--
<?php
// A readonly property read as the KEY of an unset() is a plain read; one the
// unset reaches THROUGH is php's indirect modification of the property.
class C {
    public function __construct(
        public readonly string $k = 'x',
        public readonly array $arr = ['x' => ['y' => 1], 'z' => 2],
        public readonly ?C $inner = null,
    ) {}
    public function keyed(): array { $a = ['x' => 1, 'w' => 2]; unset($a[$this->k]); return $a; }
    public function keyedDeep(): array { $a = ['x' => ['x' => 1, 'q' => 2]]; unset($a[$this->k][$this->k]); return $a; }
    public function keyedTwo(): array { $a = ['x' => 1, 'w' => 2]; unset($a[$this->k], $a[$this->arr['z'] === 2 ? 'w' : 'n']); return $a; }
    public function through(): void { unset($this->arr['z']); }
    public function throughDeep(): void { unset($this->arr['x']['y']); }
    public function throughKeyed(): void { unset($this->arr[$this->k]); }
    public function throughInner(): void { unset($this->inner->arr['z']); }
}
$c = new C('x', inner: new C());
foreach (['keyed', 'keyedDeep', 'keyedTwo', 'through', 'throughDeep', 'throughKeyed', 'throughInner'] as $m) {
    try {
        echo $m, ': ', json_encode($c->$m()), "\n";
    } catch (Error $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
}
$g = ['x' => 1];
unset($g[$c->k], $g[$c->inner->k]);
var_dump($g, $c->arr['z']);
--EXPECT--
keyed: {"w":2}
keyedDeep: {"x":{"q":2}}
keyedTwo: []
through: Error: Cannot indirectly modify readonly property C::$arr
throughDeep: Error: Cannot indirectly modify readonly property C::$arr
throughKeyed: Error: Cannot indirectly modify readonly property C::$arr
throughInner: Error: Cannot indirectly modify readonly property C::$arr
array(0) {
}
int(2)

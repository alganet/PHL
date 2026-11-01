--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A subscript write through a get hook reaches the object it returns
--FILE--
<?php
class Coll implements ArrayAccess {
    public array $d = [];
    public function offsetExists(mixed $o): bool { return isset($this->d[$o]); }
    public function offsetGet(mixed $o): mixed { return $this->d[$o] ?? null; }
    public function offsetSet(mixed $o, mixed $v): void { echo "set\n"; if ($o === null) $this->d[] = $v; else $this->d[$o] = $v; }
    public function offsetUnset(mixed $o): void { echo "unset\n"; unset($this->d[$o]); }
}
class C {
    private Coll $c;
    public function __construct() { $this->c = new Coll; }
    public $coll { get { echo "get\n"; return $this->c; } }
    public array $arr = [] { get { echo "aget\n"; return $this->arr; } }
    public $obj { get => new ArrayObject([]); }
}
$c = new C;
$c->coll[] = 'a';
$c->coll['k'] = 'b';
unset($c->coll['k']);
echo json_encode($c->coll->d), "\n";
try { $c->arr[] = 1; } catch (Error $e) { echo $e->getMessage(), "\n"; }
$c->obj['x'] = 1;
echo "done\n";
--EXPECT--
get
set
get
set
get
unset
get
["a"]
aget
Indirect modification of C::$arr is not allowed
done

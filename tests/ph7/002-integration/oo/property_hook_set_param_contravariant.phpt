--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A set hook's parameter type is contravariant to its property's
--DESCRIPTION--
A set hook's explicit parameter must accept every value the property can hold:
a WIDER type is fine -- `int $x { set(int|string $v) }`, `set(mixed $v)`,
`set(?int $v)`, `ArrayObject $x { set(Countable $v) }`, `self` against the
class's own name -- and the widened values reach the hook body.
--FILE--
<?php
class PhcC {
    public int $a { set(int|string $v) { $this->a = (int) $v; } }
    public int $b { set(mixed $v) { $this->b = is_int($v) ? $v : 0; } }
    public int $c { set(?int $v) { $this->c = $v ?? -1; } }
    public ArrayObject $d { set(Countable $v) { $this->d = new ArrayObject([count($v)]); } }
    public self $e { set(PhcC $v) { $this->e = $v; } }
    public iterable $f { set(array|Traversable $v) { $this->f = $v; } }
}
$o = new PhcC;
$o->a = "42";
$o->b = "x";
$o->c = null;
$o->d = new ArrayIterator([1, 2, 3]);
$o->e = $o;
$o->f = [7];
var_dump($o->a, $o->b, $o->c, $o->d[0], $o->e === $o, $o->f);
?>
--EXPECT--
int(42)
int(0)
int(-1)
int(3)
bool(true)
array(1) {
  [0]=>
  int(7)
}

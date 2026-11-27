--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static method called through an object does not keep it alive
--FILE--
<?php
/* A static method called through an object takes no reference to it that
 * outlives the call: the object goes when its last holder does. */
class T { function __construct(public $n) {} function __destruct() { echo "destruct {$this->n}\n"; }
  static function sm() { return isset($this) ? 'this' : 'nothis'; } function im() { return 2; }
  static function gen() { yield static::class; } static function rec($o) { return $o->n; } }
class U extends T {}
$a = new T('a'); echo $a->sm(), "\n"; unset($a); echo "after a\n";
$b = new T('b'); $b->im(); unset($b); echo "after b\n";
$c = new T('c'); call_user_func([$c, 'sm']); unset($c); echo "after c\n";
$e = new T('e'); array_map([$e, 'sm'], [1]); unset($e); echo "after e\n";
$g = new U('g'); foreach ($g->gen() as $v) echo $v, "\n"; unset($g); echo "after g\n";
(new T('h'))->sm(); echo "after h\n";
$i = new T('i'); echo $i->rec($i), "\n"; unset($i); echo "after i\n";
$j = new T('j'); $cl = Closure::fromCallable([$j, 'sm']); unset($cl); unset($j); echo "after j\n";
echo "end\n";
--EXPECT--
nothis
destruct a
after a
destruct b
after b
destruct c
after c
destruct e
after e
U
destruct g
after g
destruct h
after h
i
destruct i
after i
destruct j
after j
end

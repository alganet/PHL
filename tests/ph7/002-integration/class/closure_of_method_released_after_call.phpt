--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Calling a Closure of a method does not keep the Closure or its object alive
--FILE--
<?php
/* Calling a Closure of a method holds it only for the call: the object it
 * binds goes with its last holder, as in php. */
class T { function __construct(public $n) {} function __destruct() { echo "destruct {$this->n}\n"; }
  function boom() { throw new RuntimeException("boom {$this->n}"); }
  function gen() { yield $this->n; yield 2; }
  function rec($i) { global $rf; return $i > 0 ? $rf($i - 1) + 1 : 0; }
  function drop() { global $df; $df = null; return "dropped while running {$this->n}"; }
  static function s() { return 's'; } }
$o = new T('throw'); $f = $o->boom(...); try { $f(); } catch (RuntimeException $e) { echo $e->getMessage(), "\n"; } unset($e, $f, $o); echo "after throw\n";
$o = new T('gen'); $f = $o->gen(...); $g = $f(); unset($f, $o); foreach ($g as $v) echo "y $v\n"; unset($g); echo "after gen\n";
$o = new T('rec'); $rf = $o->rec(...); echo $rf(3), "\n"; unset($rf, $o); echo "after rec\n";
$o = new T('drop'); $df = $o->drop(...); unset($o); echo $df(), "\n"; echo "after drop\n";
$o = new T('named'); $f = Closure::fromCallable([$o, 'rec']); $rf = fn($i) => 0; echo $f(i: 2), "\n"; unset($f, $o); echo "after named\n";
$o = new T('static-fcc'); $f = $o->s(...); $f(); unset($f, $o); echo "after static-fcc\n";
function t() { $o = new T('in-function'); $f = $o->rec(...); $GLOBALS['rf'] = fn($i) => 0; $f(1); unset($f, $o); echo "after in-function\n"; }
t();
echo "end\n";
--EXPECT--
boom throw
destruct throw
after throw
y gen
y 2
destruct gen
after gen
3
destruct rec
after rec
destruct drop
dropped while running drop
after drop
1
destruct named
after named
destruct static-fcc
after static-fcc
destruct in-function
after in-function
end

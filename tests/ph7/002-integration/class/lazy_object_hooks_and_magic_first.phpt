--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A lazy object's hooks and magic methods answer before its backing store is initialized
--FILE--
<?php
#[AllowDynamicProperties]
class C {
    public int $b = 1;
    public $v { get { return 'virtual'; } }
    public $h { get { echo "h get\n"; return $this->h; } set($x) { echo "h set\n"; $this->h = $x; } }
    public function __get($n) { echo "__get($n)\n"; return "magic $n"; }
    public function __isset($n) { echo "__isset($n)\n"; return true; }
    public function __unset($n) { echo "__unset($n)\n"; }
    public function __set($n, $val) { echo "__set($n)\n"; $this->$n = $val; }
}
$r = new ReflectionClass(C::class);
foreach (['newLazyGhost' => function ($o) { echo "init ghost\n"; },
          'newLazyProxy' => function ($o) { echo "init proxy\n"; return new C; }] as $make => $init) {
    echo "== $make\n";
    $o = $r->$make($init);
    // none of these reach the backing store: nothing is initialized
    var_dump($o->v, $o->magic, isset($o->other), $o->other2 ?? 'd');
    unset($o->gone);
    var_dump($r->isUninitializedLazyObject($o));
    // a hook's own backing access does
    $o->h = 5;
    var_dump($r->isUninitializedLazyObject($o), $o->h);

}

// inside __set the name reaches the backing store, which initializes (and a
// proxy's own magic still answers for a name only it was asked about)
#[AllowDynamicProperties]
class D {
    public int $b = 1;
    public function __get($n) { echo "__get($n) on ", spl_object_id($this), "\n"; return "magic $n"; }
    public function __set($n, $val) { echo "__set($n) on ", spl_object_id($this), "\n"; $this->$n = $val; }
}
$rd = new ReflectionClass(D::class);
$o = $rd->newLazyProxy(function ($o) { echo "init proxy\n"; return new D; });
echo "proxy is ", spl_object_id($o), "\n";
$o->dyn = 7;
var_dump($o->dyn, $rd->initializeLazyObject($o));
$g = $rd->newLazyGhost(function ($o) { echo "init ghost\n"; });
$g->dyn = 7;
var_dump($g->dyn, $g);

--EXPECT--
== newLazyGhost
__get(magic)
__isset(other)
__isset(other2)
__get(other2)
string(7) "virtual"
string(11) "magic magic"
bool(true)
string(12) "magic other2"
__unset(gone)
bool(true)
h set
init ghost
h get
bool(false)
int(5)
== newLazyProxy
__get(magic)
__isset(other)
__isset(other2)
__get(other2)
string(7) "virtual"
string(11) "magic magic"
bool(true)
string(12) "magic other2"
__unset(gone)
bool(true)
h set
init proxy
h get
bool(false)
int(5)
proxy is 7
__set(dyn) on 7
init proxy
__get(dyn) on 7
string(9) "magic dyn"
object(D)#5 (2) {
  ["b"]=>
  int(1)
  ["dyn"]=>
  int(7)
}
__set(dyn) on 4
init ghost
int(7)
object(D)#4 (2) {
  ["b"]=>
  int(1)
  ["dyn"]=>
  int(7)
}

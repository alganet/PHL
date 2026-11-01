--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A quiet read of a lazy object asks __get before initializing it
--FILE--
<?php
#[AllowDynamicProperties]
class G { public $_; public function __get($n) { echo "get($n)\n"; return ['k' => 'v']; } }
#[AllowDynamicProperties]
class N { public $_; }
foreach ([G::class, N::class] as $cls) {
    $rc = new ReflectionClass($cls);
    foreach (['proxy', 'ghost'] as $kind) {
        echo "-- $cls $kind\n";
        $o = $kind === 'proxy'
            ? $rc->newLazyProxy(function () use ($cls) { echo "init\n"; return new $cls; })
            : $rc->newLazyGhost(function ($o) { echo "init\n"; });
        var_dump($o->p ?? 'd');
        var_dump($o->q['k'] ?? 'd');
        var_dump(isset($o->r['k']));
        var_dump($rc->isUninitializedLazyObject($o));
    }
}
#[AllowDynamicProperties]
class I {
    public $_;
    public function __isset($n) { echo "isset($n)\n"; var_dump(isset($this->$n['k'])); return false; }
    public function __get($n) { echo "get($n)\n"; return ['k' => 1]; }
}
echo "-- nested\n";
$o = (new ReflectionClass(I::class))->newLazyProxy(function () { echo "init\n"; return new I; });
var_dump(isset($o->p['k']));
--EXPECT--
-- G proxy
get(p)
array(1) {
  ["k"]=>
  string(1) "v"
}
get(q)
string(1) "v"
get(r)
bool(true)
bool(true)
-- G ghost
get(p)
array(1) {
  ["k"]=>
  string(1) "v"
}
get(q)
string(1) "v"
get(r)
bool(true)
bool(true)
-- N proxy
init
string(1) "d"
string(1) "d"
bool(false)
bool(false)
-- N ghost
init
string(1) "d"
string(1) "d"
bool(false)
bool(false)
-- nested
isset(p)
get(p)
bool(true)
bool(false)

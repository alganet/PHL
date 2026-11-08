--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An autoloader resolved to __call is a different record from the hidden method of the same name
--FILE--
<?php
class L {
    public function __call($m, $a) { echo "__call $m ", $a[0], "\n"; }
    protected function autoload($c) { echo "protected $c\n"; }
    public static function __callStatic($m, $a) { echo "__callStatic $m ", $a[0], "\n"; }
    protected static function sload($c) { echo "static protected $c\n"; }
    function reg($cb) { return spl_autoload_register($cb); }
    function unreg($cb) { return spl_autoload_unregister($cb); }
}
$l = new L;
$l->reg([$l, 'autoload']);
var_dump(spl_autoload_unregister([$l, 'autoload']));     // tramp vs method: false
var_dump(spl_autoload_register([$l, 'autoload']));       // adds the tramp
var_dump(count(spl_autoload_functions()));
var_dump(spl_autoload_register([$l, 'AUTOLOAD']));       // tramp with other spelling: new record
var_dump(count(spl_autoload_functions()));
var_dump(spl_autoload_functions());
class_exists('A');
var_dump($l->unreg([$l, 'autoload']));                    // method record from inside: true
var_dump(spl_autoload_unregister([$l, 'autoload']));      // tramp from outside: true
var_dump(spl_autoload_unregister([$l, 'Autoload']));      // no such tramp spelling: false
var_dump(count(spl_autoload_functions()));
$l->reg('L::sload'); spl_autoload_register('L::sload');
var_dump(count(spl_autoload_functions()));
class_exists('B');
var_dump(spl_autoload_unregister(['L', 'sload']), $l->unreg(['L', 'sload']));
--EXPECT--
bool(false)
bool(true)
int(2)
bool(true)
int(3)
array(3) {
  [0]=>
  array(2) {
    [0]=>
    object(L)#1 (0) {
    }
    [1]=>
    string(8) "autoload"
  }
  [1]=>
  array(2) {
    [0]=>
    object(L)#1 (0) {
    }
    [1]=>
    string(8) "autoload"
  }
  [2]=>
  array(2) {
    [0]=>
    object(L)#1 (0) {
    }
    [1]=>
    string(8) "AUTOLOAD"
  }
}
protected A
__call autoload A
__call AUTOLOAD A
bool(true)
bool(true)
bool(false)
int(1)
int(3)
__call AUTOLOAD B
static protected B
__callStatic sload B
bool(true)
bool(true)

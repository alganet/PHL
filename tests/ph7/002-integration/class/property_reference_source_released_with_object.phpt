--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property that was the source of a reference releases its value with its object
--FILE--
<?php
class L { public $p = [1, 2, 3, 4, 5, 6, 7, 8]; public $s = 1; }

function viaVariable() { $o = new L; $r = &$o->p; }
function viaScalar() { $o = new L; $r = &$o->s; }
function viaForeach() { $o = new L; foreach ($o->p as &$v) {} }
function viaProperty() { $a = new L; $b = new L; $b->p = &$a->p; }

foreach (['viaVariable', 'viaScalar', 'viaForeach', 'viaProperty'] as $f) {
    for ($i = 0; $i < 100; $i++) { $f(); }
    $before = memory_get_usage();
    for ($i = 0; $i < 2000; $i++) { $f(); }
    echo $f, ': ', memory_get_usage() - $before < 65536 ? 'released' : 'leaked', "\n";
}

// The other end of the reference keeps the value when the object goes ...
$o = new L;
$r = &$o->s;
unset($o);
$r .= '!';
var_dump($r);

// ... and a property bound to it keeps it too, whichever side goes first.
$q = new L;
$o = new L;
$q->s = &$o->s;
unset($o);
$q->s = 'still here';
var_dump($q->s);
$o = new L;
$q = new L;
$q->s = &$o->s;
unset($q);
$o->s = 'owner';
var_dump($o);
?>
--EXPECT--
viaVariable: released
viaScalar: released
viaForeach: released
viaProperty: released
string(2) "1!"
string(10) "still here"
object(L)#2 (2) {
  ["p"]=>
  array(8) {
    [0]=>
    int(1)
    [1]=>
    int(2)
    [2]=>
    int(3)
    [3]=>
    int(4)
    [4]=>
    int(5)
    [5]=>
    int(6)
    [6]=>
    int(7)
    [7]=>
    int(8)
  }
  ["s"]=>
  string(5) "owner"
}

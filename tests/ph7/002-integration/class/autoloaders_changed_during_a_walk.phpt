--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A loader registered or unregistered while autoloading changes which loaders that same walk asks
--FILE--
<?php
function reset_all(){ foreach (spl_autoload_functions() as $fn) spl_autoload_unregister($fn); }
// a loader registered by a loader is asked in the same pass
spl_autoload_register(function ($c) {
    echo "first $c\n";
    spl_autoload_register(function ($c) { echo "second $c\n"; if ($c === 'A') { eval('class A {}'); } });
});
var_dump(get_class(new A));
reset_all();
// unregistering itself skips the next loader; unregistering an earlier one does not
function a($c){ echo "a $c\n"; spl_autoload_unregister('a'); }
function b($c){ echo "b $c\n"; }
spl_autoload_register('a'); spl_autoload_register('b');
var_dump(class_exists('X1'));
reset_all();
function q1($c){ echo "q1 $c\n"; }
function q2($c){ echo "q2 $c\n"; spl_autoload_unregister('q1'); }
function q3($c){ echo "q3 $c\n"; }
spl_autoload_register('q1'); spl_autoload_register('q2'); spl_autoload_register('q3');
var_dump(class_exists('X2'), class_exists('X3'));
reset_all();
// a prepend mid-walk: the current loader runs again unless holes were closed
function p1($c){ echo "p1 $c\n"; }
function p2($c){ echo "p2 $c\n"; spl_autoload_register('p3', true, true); }
function p3($c){ echo "p3 $c\n"; }
spl_autoload_register('p1'); spl_autoload_register('p2');
var_dump(class_exists('Y1'));
reset_all();
function c($c){ echo "c $c\n"; spl_autoload_unregister('d'); }
function d($c){ echo "d $c\n"; }
function e($c){ echo "e $c\n"; spl_autoload_register('f', true, true); }
function f($c){ echo "f $c\n"; }
spl_autoload_register('a'); spl_autoload_register('b'); spl_autoload_register('c'); spl_autoload_register('d');
spl_autoload_unregister('a');
spl_autoload_register('e');
var_dump(class_exists('Y2'), class_exists('Y3'));
reset_all();
// holes, then a resize while walking
$l = [];
for ($i = 0; $i < 8; $i++) {
    $l[$i] = function ($c) use ($i) { echo "L$i $c\n"; };
    spl_autoload_register($l[$i]);
}
spl_autoload_unregister($l[1]); spl_autoload_unregister($l[2]);
$adder = function ($c) use (&$adder) {
    echo "adder $c\n";
    spl_autoload_unregister($adder);
    spl_autoload_register(function ($c) { echo "late $c\n"; });
};
spl_autoload_register($adder);
var_dump(class_exists('Z1'), count(spl_autoload_functions()), class_exists('Z2'));
reset_all();
// a loader that unregisters every loader, itself included, finishes its run
spl_autoload_register(function ($c) {
    echo "once $c\n";
    foreach (spl_autoload_functions() as $f) spl_autoload_unregister($f);
    echo "still running\n";
});
spl_autoload_register(function ($c) { echo "never $c\n"; });
var_dump(class_exists('W1'), spl_autoload_functions());
--EXPECT--
first A
second A
string(1) "A"
a X1
bool(false)
q1 X2
q2 X2
q3 X2
q2 X3
q3 X3
bool(false)
bool(false)
p1 Y1
p2 Y1
p2 Y1
bool(false)
b Y2
c Y2
e Y2
f Y3
b Y3
c Y3
e Y3
bool(false)
bool(false)
L0 Z1
L3 Z1
L4 Z1
L5 Z1
L6 Z1
L7 Z1
adder Z1
L0 Z2
L3 Z2
L4 Z2
L5 Z2
L6 Z2
L7 Z2
late Z2
bool(false)
int(7)
bool(false)
once W1
still running
bool(false)
array(0) {
}

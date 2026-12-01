--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An eval() of a magic constant, a global or a folded string reuses one slot per value
--DESCRIPTION--
__FUNCTION__, __METHOD__, __CLASS__, __TRAIT__, __PROPERTY__ and __NAMESPACE__,
the names a `global` statement loads, and a concatenation the compiler folds
(`"x" . 1`) each reserved a constant slot of their own on every compile -- an
empty string included, which has one slot from the start: a unit compiled
again grew the constant table for the rest of the run, where php keeps
nothing. They share the slot their value already has now.
--FILE--
<?php
$codes = [
    'global'       => 'global $gg; $gg = 1;',
    '__FUNCTION__' => '$z = __FUNCTION__;',
    '__METHOD__'   => '$z = __METHOD__;',
    '__CLASS__'    => '$z = __CLASS__;',
    '__TRAIT__'    => '$z = __TRAIT__;',
    '__PROPERTY__' => '$z = __PROPERTY__;',
    '__NAMESPACE__' => '$z = __NAMESPACE__;',
    'folded concat' => '$z = "x" . 1 . 2.5;',
    'all magic'    => '$z = __LINE__ . __FILE__ . __DIR__ . __FUNCTION__ . __CLASS__;',
];
foreach ($codes as $name => $code) {
    for ($i = 0; $i < 200; $i++) { eval($code); }
    $m0 = memory_get_usage();
    for ($i = 0; $i < 4000; $i++) { eval($code); }
    $per = (memory_get_usage() - $m0) / 4000;
    echo $name, ': ', $per < 16 ? 'bounded' : "grew $per per round", "\n";
}

/* the values still read as their own, wherever they are compiled */
trait T { function t() { return [__TRAIT__, __CLASS__, __FUNCTION__, __METHOD__]; } }
class C {
    use T;
    public int $p { get => strlen(__PROPERTY__) * 10; }
    function m() { return eval('return [__CLASS__, __FUNCTION__, __METHOD__, __TRAIT__, "x" . 1];'); }
}
function f() { return eval('return [__FUNCTION__, __METHOD__, __CLASS__, __NAMESPACE__];'); }
var_dump((new C)->m(), f(), (new C)->t(), (new C)->p);
var_dump(eval('return [__FUNCTION__, __CLASS__, __TRAIT__, __PROPERTY__, __NAMESPACE__, "a" . 1 . "b"];'));
eval('namespace Space\Inner; function g() { return [__NAMESPACE__, __FUNCTION__]; }');
var_dump(Space\Inner\g());
$gg = 'before';
function readsGlobal() { eval('global $gg; $gg .= "+";'); return $gg; }
var_dump(readsGlobal(), readsGlobal(), $gg);
--EXPECT--
global: bounded
__FUNCTION__: bounded
__METHOD__: bounded
__CLASS__: bounded
__TRAIT__: bounded
__PROPERTY__: bounded
__NAMESPACE__: bounded
folded concat: bounded
all magic: bounded
array(5) {
  [0]=>
  string(0) ""
  [1]=>
  string(0) ""
  [2]=>
  string(0) ""
  [3]=>
  string(0) ""
  [4]=>
  string(2) "x1"
}
array(4) {
  [0]=>
  string(0) ""
  [1]=>
  string(0) ""
  [2]=>
  string(0) ""
  [3]=>
  string(0) ""
}
array(4) {
  [0]=>
  string(1) "T"
  [1]=>
  string(1) "C"
  [2]=>
  string(1) "t"
  [3]=>
  string(4) "T::t"
}
int(10)
array(6) {
  [0]=>
  string(0) ""
  [1]=>
  string(0) ""
  [2]=>
  string(0) ""
  [3]=>
  string(0) ""
  [4]=>
  string(0) ""
  [5]=>
  string(3) "a1b"
}
array(2) {
  [0]=>
  string(11) "Space\Inner"
  [1]=>
  string(13) "Space\Inner\g"
}
string(7) "before+"
string(8) "before++"
string(8) "before++"

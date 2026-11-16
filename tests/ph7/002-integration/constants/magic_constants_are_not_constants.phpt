--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
__CLASS__, __FILE__ and __DIR__ are magic constants, not constants
--DESCRIPTION--
php resolves the magic constants while it compiles (a trait's __CLASS__ as
it runs, to the using class); none of them is in the constant table. Here
the three were also ordinary constants: defined() said true, constant()
answered them, get_defined_constants() listed them, and a script could not
define() a __CLASS__ of its own -- which php allows, and which changes none
of the magic.
--FILE--
<?php
foreach (['__CLASS__', '__FILE__', '__DIR__'] as $n) {
    echo $n, ': defined=', var_export(defined($n), true), ' ';
    try { var_dump(constant($n)); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
}
var_dump(array_values(array_intersect(['__CLASS__', '__FILE__', '__DIR__'], array_keys(get_defined_constants()))));
var_dump(define('__CLASS__', 'mine'), defined('__CLASS__'), constant('__CLASS__'));
trait T {
    const C = __CLASS__;
    public $p = __CLASS__;
    function m() { return [__CLASS__, self::C, $this->p, (fn() => __CLASS__)()]; }
}
class A { use T; }
var_dump((new A)->m(), __CLASS__, basename(__FILE__) === basename(__DIR__ . '/' . basename(__FILE__)));
?>
--EXPECT--
__CLASS__: defined=false Error: Undefined constant "__CLASS__"
__FILE__: defined=false Error: Undefined constant "__FILE__"
__DIR__: defined=false Error: Undefined constant "__DIR__"
array(0) {
}
bool(true)
bool(true)
string(4) "mine"
array(4) {
  [0]=>
  string(1) "A"
  [1]=>
  string(1) "A"
  [2]=>
  string(1) "A"
  [3]=>
  string(1) "A"
}
string(0) ""
bool(true)
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A generator lets go of a by-reference parameter at its place among the parameters
--DESCRIPTION--
php frees a generator's compiled variables in order when the body ends or the
Generator object goes, and a by-reference parameter is one of them: when it held
the last reference, its object is destroyed at the parameter's place, ahead of
later parameters, the body's variables and the arguments past the formals. This
engine released every by-reference parameter after all of those.
--FILE--
<?php
/* A generator frees its variables in compiled order when its body ends (or the
 * Generator goes): a by-reference parameter is let go at ITS place among the
 * parameters, ahead of the body's variables and the arguments past the formals. */
class D { function __construct(public $n) {} function __destruct() { echo "~{$this->n} "; } }
function g(&$r, $p) { yield 1; }
function f(&$r, $p) { return 1; }
$o = new D('ref'); $gen = g($o, new D('param'), new D('extra1'), new D('extra2')); unset($o);
foreach ($gen as $v) {} echo "| end\n";
$o = new D('ref'); f($o, new D('param'), new D('extra1'), new D('extra2')); unset($o); echo "| fn\n";
$o = new D('ref'); $gen = g($o, new D('param'), new D('extra1')); unset($o); unset($gen); echo "| unset\n";
function g2($p, &$r) { yield 1; }
$o = new D('ref2'); $gen = g2(new D('param2'), $o, new D('extra2')); unset($o); foreach ($gen as $v) {} echo "| second\n";
function g3(&$r) { $local = new D('local'); yield 1; }
$o = new D('ref3'); $gen = g3($o); unset($o); foreach ($gen as $v) {} echo "| local\n";
function g4(&$r) { yield 1; }
$o = new D('kept'); $gen = g4($o); foreach ($gen as $v) {} echo "| still held\n"; unset($o); echo "| after\n";
?>
--EXPECT--
~ref ~param ~extra1 ~extra2 | end
~param ~extra1 ~extra2 ~ref | fn
~ref ~param ~extra1 | unset
~param2 ~ref2 ~extra2 | second
~ref3 ~local | local
| still held
~kept | after

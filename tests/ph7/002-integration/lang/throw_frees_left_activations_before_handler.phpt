--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The activations a throw leaves free their locals before the catch or finally that takes it runs
--INI--
zend.exception_ignore_args=1
--FILE--
<?php
class D { function __construct(public $n) {} function __destruct() { echo "destruct {$this->n}\n"; } }
function f1() { $a = new D('f1-local'); throw new Exception('e1'); }
try { f1(); } catch (Exception $e) { echo "catch ", $e->getMessage(), "\n"; }
echo "==\n";
function g2() { $b = new D('g2-local'); throw new Exception('e2'); }
function g1() { $a = new D('g1-local'); g2(); }
try { g1(); } catch (Exception $e) { echo "catch ", $e->getMessage(), "\n"; }
echo "==\n";
function h2() { $b = new D('h2-local'); throw new Exception('e3'); }
function h1() { $a = new D('h1-local'); try { h2(); } finally { echo "h1 finally\n"; } }
try { h1(); } catch (Exception $e) { echo "catch ", $e->getMessage(), "\n"; }
echo "==\n";
function gen() { try { yield 1; yield 2; } finally { echo "gen finally\n"; } }
function k1() { foreach (gen() as $v) { throw new Exception('e4'); } }
try { k1(); } catch (Exception $e) { echo "catch ", $e->getMessage(), "\n"; }
echo "==\n";
function m1(D $p) { throw new Exception('e5'); }
try { m1(new D("arg")); } catch (Exception $e) { echo "catch ", $e->getMessage(), "\n"; unset($e); echo "after unset\n"; }
echo "==\n";
class T { function __destruct() { echo "T destruct\n"; } function m() { throw new Exception('e6'); } }
try { (new T)->m(); } catch (Exception $e) { echo "catch ", $e->getMessage(), "\n"; }
echo "==\n";
class X { function __destruct() { throw new LogicException('from destruct'); } }
function n1() { $x = new X; throw new RuntimeException('e7'); }
try { n1(); } catch (RuntimeException $e) { echo "caught RT ", $e->getMessage(), "\n"; } catch (LogicException $e) { echo "caught Logic ", $e->getMessage(), " prev=", get_class($e->getPrevious()), "\n"; }
echo "end\n";
$g = new D('global');
echo "==\n";
try { eval('$ev = new D("eval-local"); throw new Exception("from eval");'); } catch (Exception $e) { echo "catch3\n"; }
echo isset($ev) ? "ev alive\n" : "ev gone\n"; unset($ev);
$c = function () { $cl = new D('closure-local'); throw new Exception('c'); };
try { $c(); } catch (Exception $e) { echo "catch4\n"; }
class S { static function s() { $sl = new D('static-local'); throw new Exception('s'); } }
try { S::s(); } catch (Exception $e) { echo "catch5\n"; }
function gg() { $gl = new D('gen-local'); yield 1; throw new Exception('g'); }
$gen = gg(); $gen->current();
try { $gen->next(); } catch (Exception $e) { echo "catch6\n"; }
echo "gen valid: ", var_export($gen->valid(), true), "\n";
function r2() { $r = new D('r2-local'); throw new Exception('inner'); }
function r1() { try { r2(); } catch (Exception $e) { echo "r1 caught\n"; throw new RuntimeException('outer', 0, $e); } }
try { r1(); } catch (RuntimeException $e) { echo "catch7 ", $e->getMessage(), "\n"; }
echo "end\n";
--EXPECT--
destruct f1-local
catch e1
==
destruct g2-local
destruct g1-local
catch e2
==
destruct h2-local
h1 finally
destruct h1-local
catch e3
==
gen finally
catch e4
==
destruct arg
catch e5
after unset
==
T destruct
catch e6
==
caught Logic from destruct prev=RuntimeException
end
==
catch3
ev alive
destruct eval-local
destruct closure-local
catch4
destruct static-local
catch5
destruct gen-local
catch6
gen valid: false
destruct r2-local
r1 caught
catch7 outer
end
destruct global

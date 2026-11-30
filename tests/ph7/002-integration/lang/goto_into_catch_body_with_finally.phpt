--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A catch body a goto may enter still runs its try's finally on every way out
--FILE--
<?php
/* A label in a catch body of a try WITH a finally, outside a generator: the
 * goto lands there, and a return, a break or continue, a throw or a rethrow
 * leaving the try or its catch runs the finally first -- with the return's
 * type checked at the return, a by-reference return bound, each recursion
 * level's own variables, and an enclosing try's finally after this one. */
function t1(int $m): int {               // typed return, coerced from catch
    if ($m) goto in1;
    try { throw new Exception('a'); }
    catch (Exception $e) { in1: echo "t1 catch\n"; return "42"; }
    finally { echo "t1 finally\n"; }
    return 0;
}
var_dump(t1(0), t1(1));
function t2(): int { try { throw new Exception('a'); } catch (Exception $e) { l2: return "x"; } finally { echo "t2 finally\n"; } }
try { t2(); } catch (TypeError $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
function t3() { // return in try body, finally overrides
    try { echo "t3 try\n"; return "body"; }
    catch (Exception $e) { l3: return "catch"; }
    finally { echo "t3 finally\n"; }
}
var_dump(t3());
function t4() { try { return "body"; } catch (Exception $e) { l4: } finally { return "fin"; } }
var_dump(t4());
function t5() { // loops crossing
    $out = [];
    foreach ([1,2,3,4] as $i) {
        try { if ($i == 2) continue; if ($i == 4) break; $out[] = "t$i"; if ($i == 3) throw new Exception("e$i"); }
        catch (Exception $e) { l5: $out[] = "c" . $e->getMessage(); continue; }
        finally { $out[] = "f$i"; }
        $out[] = "after$i";
    }
    return implode(',', $out);
}
var_dump(t5());
function t6($n) { // nested try inside inline try, return from inner
    try {
        try { if ($n) return "inner-ret"; throw new RuntimeException("r"); }
        finally { echo "t6 inner finally\n"; }
    } catch (RuntimeException $e) { l6: echo "t6 catch\n"; return "outer-catch"; }
    finally { echo "t6 outer finally\n"; }
}
var_dump(t6(0), t6(1));
function thrower() { throw new LogicException("deep"); }
function t7() { try { thrower(); } catch (LogicException $e) { l7: echo "t7 caught ", $e->getMessage(), "\n"; throw new DomainException("re"); } finally { echo "t7 finally\n"; } }
try { t7(); } catch (DomainException $e) { echo "outer got ", $e->getMessage(), "\n"; }
function t8() { try { throw new Exception("a"); } catch (Exception $e) { l8: return "c"; } finally { throw new Exception("from finally"); } }
try { t8(); } catch (Exception $e) { echo "t8 ", $e->getMessage(), " prev=", $e->getPrevious() ? $e->getPrevious()->getMessage() : 'none', "\n"; }
function t9($n) { if ($n <= 0) return 0; try { if ($n % 2) throw new Exception("x"); return t9($n-1) + 1; } catch (Exception $e) { l9: return t9($n-1) + 10; } finally { echo "f$n "; } }
var_dump(t9(4));
class K { public $v = 1; function m() { try { throw new Exception; } catch (Exception $e) { lk: return $this->v + static::bump(); } finally { $this->v = 100; } } static function bump() { return 5; } }
$k = new K; var_dump($k->m(), $k->v);
$cl = function() { try { throw new Exception("c"); } catch (Exception $e) { lc: return "closure"; } finally { echo "closure finally\n"; } };
var_dump($cl());
function &t10(array &$a) { try { throw new Exception; } catch (Exception $e) { l10: return $a[0]; } finally { echo "t10 finally\n"; } }
$arr = [1]; $r = &t10($arr); $r = 9; var_dump($arr[0]);
function t11() { // inline try inside legacy try with finally
    try {
        try { throw new Exception("i"); } catch (Exception $e) { l11: return "inner"; } finally { echo "t11 inner finally\n"; }
    } finally { echo "t11 outer finally\n"; }
}
var_dump(t11());
function t12() { // legacy try outside, return in outer catch
    try { throw new Exception("o"); }
    catch (Exception $e) {
        try { throw new Exception("i"); } catch (Exception $e2) { l12: echo "t12 inner catch\n"; } finally { echo "t12 inner finally\n"; }
        return "outer-catch";
    } finally { echo "t12 outer finally\n"; }
}
var_dump(t12());
function t13() { $x = 0; try { throw new Exception; } catch (Exception $e) { l13: $x++; if ($x < 3) goto l13; return $x; } finally { echo "t13 fin\n"; } }
var_dump(t13());
function t14() { try { echo "t14 try\n"; } catch (Exception $e) { l14: echo "never\n"; } finally { echo "t14 fin\n"; } echo "t14 after\n"; return "done"; }
var_dump(t14());
function t15() { try { throw new Exception("x"); } catch (TypeError $e) { l15: return 1; } finally { echo "t15 fin\n"; } }
try { t15(); } catch (Exception $e) { echo "t15 out ", $e->getMessage(), "\n"; }
function g16() { try { yield 1; throw new Exception; } catch (Exception $e) { l16: yield 2; return 3; } finally { echo "g16 fin\n"; } }
$g = g16(); foreach ($g as $v) echo "y$v\n"; var_dump($g->getReturn());
function t17() { try { throw new Exception; } catch (Exception $e) { l17: exit("t17 exit\n"); } finally { echo "t17 fin\n"; } }
register_shutdown_function(function() { echo "shutdown\n"; });
t17();
--EXPECT--
t1 catch
t1 finally
t1 catch
t1 finally
int(42)
int(42)
t2 finally
TypeError: t2(): Return value must be of type int, string returned
t3 try
t3 finally
string(4) "body"
string(3) "fin"
string(28) "t1,f1,after1,f2,t3,ce3,f3,f4"
t6 inner finally
t6 catch
t6 outer finally
t6 inner finally
t6 outer finally
string(11) "outer-catch"
string(9) "inner-ret"
t7 caught deep
t7 finally
outer got re
t8 from finally prev=none
f1 f2 f3 f4 int(22)
int(6)
int(100)
closure finally
string(7) "closure"
t10 finally
int(9)
t11 inner finally
t11 outer finally
string(5) "inner"
t12 inner catch
t12 inner finally
t12 outer finally
string(11) "outer-catch"
t13 fin
int(3)
t14 try
t14 fin
t14 after
string(4) "done"
t15 fin
t15 out x
y1
y2
g16 fin
int(3)
t17 exit
shutdown

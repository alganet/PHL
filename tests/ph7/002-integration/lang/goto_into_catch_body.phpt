--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
goto into a catch body runs the rest of it, then what follows the try
--FILE--
<?php
function thrower() { throw new RuntimeException("deep"); }
function a($n) {
    if ($n == 1) goto lbl;
    try { if ($n == 3) return "from-try"; thrower(); }
    catch (RuntimeException $e) {
        echo "a caught ", $e->getMessage(), "\n";
        lbl:
        echo "a body n=$n\n";
        if ($n == 2) return "ret-from-catch";
    }
    return "end";
}
var_dump(a(0), a(1), a(2), a(3));
function b() {
    for ($i = 0; $i < 4; $i++) {
        if ($i == 1) goto in;
        try { throw new Exception("x$i"); }
        catch (Exception $e) {
            in:
            echo "b i=$i\n";
            if ($i == 2) break;
            continue;
        }
        echo "unreached\n";
    }
    echo "b done\n";
}
b();
function c() {
    goto in;
    try { echo "never\n"; }
    catch (Exception $e) { in: echo "c in, rethrowing\n"; throw new LogicException("from catch"); }
}
try { c(); } catch (LogicException $e) { echo "outer got ", $e->getMessage(), "\n"; }
class K { function m() { goto x; try {} catch (Error $e) { x: return $this; } } }
var_dump((new K)->m() instanceof K);
function d() {
    try { throw new Exception("d"); }
    catch (Exception $e) { $f = function() { inner: echo "closure label\n"; }; $f(); echo "d catch ", $e->getMessage(), "\n"; }
}
d();
$r = (function() { try { goto q; } catch (Exception $e) {} try { throw new Exception("z"); } catch (Exception $e) { q: echo "sibling try into catch\n"; } return 1; })();
function e() {
    try {
        try { thrower(); } catch (LogicException $x) { nope: echo "wrong\n"; }
    } catch (RuntimeException $y) { echo "outer catch ", $y->getMessage(), "\n"; }
    try { thrower(); } catch (RuntimeException $z) { l2: echo "z ", $z->getMessage(), "\n"; try { throw new Exception("in"); } catch (Exception $w) { echo "nested ", $w->getMessage(), "\n"; } }
    foreach ([1, 2] as $v) { try { if ($v == 2) throw new Exception("v"); echo "v$v\n"; } catch (Exception $q) { l3: echo "caught v\n"; } }
}
e();
function f2() { static $n = 0; try { throw new Exception("s"); } catch (Exception $e) { l: $n++; if ($n < 3) goto l; } return $n; }
var_dump(f2());
/* a generator: its catch bodies were already inline, but a throw out of one
 * entered by goto was caught by its own try a second time */
function gc($n) {
    yield 1;
    if ($n) goto in;
    try { throw new Exception("t"); }
    catch (Exception $e) { echo "caught\n"; in: echo "c in n=$n\n"; if ($n == 2) return "r"; throw new LogicException("from catch $n"); }
    finally { echo "c finally\n"; }
}
foreach ([0, 1, 2] as $n) {
    $g = gc($n);
    try { foreach ($g as $v); echo "ret ", $g->getReturn(), "\n"; } catch (LogicException $e) { echo "outer got ", $e->getMessage(), "\n"; }
}

--EXPECT--
a caught deep
a body n=0
a body n=1
a caught deep
a body n=2
string(3) "end"
string(3) "end"
string(14) "ret-from-catch"
string(8) "from-try"
b i=0
b i=1
b i=2
b done
c in, rethrowing
outer got from catch
bool(true)
closure label
d catch d
sibling try into catch
outer catch deep
z deep
nested in
v1
caught v
int(3)
caught
c in n=0
c finally
outer got from catch 0
c in n=1
c finally
outer got from catch 1
c in n=2
c finally
ret r

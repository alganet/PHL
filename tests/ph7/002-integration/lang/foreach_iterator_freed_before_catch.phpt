--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A foreach whose own Iterator throws frees the iterator before the catch runs
--FILE--
<?php
/* php frees a loop's iterator as the throw passes out of the loop -- after
 * the loops around it, before the catch or finally that takes it -- also when
 * it was the iterator's OWN method (valid, current, key, next) that threw,
 * and when the loop is in a function the throw leaves. */
class It implements Iterator {
    public $i = 0;
    function __construct(public $n, public $where = 'next', public $at = 2, public $dthrow = false) { echo "ctor $n\n"; }
    function __destruct() { echo "dtor {$this->n}\n"; if ($this->dthrow) throw new LogicException("dtor {$this->n}"); }
    function t($w) { if ($this->where === $w && $this->i == $this->at) throw new Exception("$w {$this->n}"); }
    function current(): mixed { $this->t('current'); return $this->i; }
    function key(): mixed { $this->t('key'); return $this->i; }
    function next(): void { $this->i++; $this->t('next'); }
    function rewind(): void { $this->i = 0; $this->t('rewind'); }
    function valid(): bool { $this->t('valid'); return $this->i < 4; }
}
foreach (['valid' => 1, 'current' => 1, 'key' => 2, 'next' => 3] as $w => $at) {
    try { foreach (new It("w-$w", $w, $at) as $k => $v) echo "  $w $k=>$v\n"; }
    catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
}
$held = new It('held');
try { foreach ($held as $v) echo "  held $v\n"; } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
echo "unset held\n"; unset($held);
function walker() { $local = new It('local'); foreach (new It('callee') as $v) echo "  callee $v\n"; }
try { walker(); } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
try { foreach (new It('dthrow', 'next', 2, true) as $v) echo "  dthrow $v\n"; }
catch (Exception $e) { echo "caught ", get_class($e), ' ', $e->getMessage(), " prev=", $e->getPrevious() ? get_class($e->getPrevious()) . ' ' . $e->getPrevious()->getMessage() : '-', "\n"; }
catch (LogicException $e) { echo "caught logic ", $e->getMessage(), " prev=", $e->getPrevious()?->getMessage(), "\n"; }
function rethrow() { try { foreach (new It('re') as $v) {} } catch (Exception $e) { echo "inner caught\n"; throw new RuntimeException("again"); } finally { echo "re finally\n"; } }
try { rethrow(); } catch (RuntimeException $e) { echo "outer caught ", $e->getMessage(), "\n"; }
function rec($d) { if ($d == 0) return; try { foreach (new It("rec$d") as $v) { if ($v == 1) rec($d - 1); } } catch (Exception $e) { echo "rec$d caught ", $e->getMessage(), "\n"; } }
rec(2);
$a = new It('byref');
try { foreach (new It('two') as $x) { foreach ($a as $y) { echo "  $x/$y\n"; } } } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
echo "end\n";

class It1 implements Iterator {
    public $i = 0; public $n;
    function __construct($n) { $this->n = $n; echo "ctor $n\n"; }
    function __destruct() { echo "dtor {$this->n}\n"; }
    function current(): mixed { return $this->i; }
    function key(): mixed { return $this->i; }
    function next(): void { $this->i++; if ($this->i == 2) throw new Exception("next {$this->n}"); }
    function rewind(): void { $this->i = 0; }
    function valid(): bool { return $this->i < 5; }
}
function a() {
    try {
        foreach (new It1('a') as $v) { echo "a v=$v\n"; }
    } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
    echo "a after\n";
}
a();
function gen() { try { yield 1; yield 2; throw new Exception("gen"); } finally { echo "gen finally\n"; } }
function b() {
    try { foreach (gen() as $v) echo "b v=$v\n"; }
    catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
    echo "b after\n";
}
b();
function c() {
    try {
        foreach (new It1('outer') as $o) {
            foreach (new It1("inner$o") as $v) { echo "c $o/$v\n"; }
        }
    } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
    echo "c after\n";
}
c();
--EXPECT--
ctor w-valid
  valid 0=>0
dtor w-valid
caught valid w-valid
ctor w-current
  current 0=>0
dtor w-current
caught current w-current
ctor w-key
  key 0=>0
  key 1=>1
dtor w-key
caught key w-key
ctor w-next
  next 0=>0
  next 1=>1
  next 2=>2
dtor w-next
caught next w-next
ctor held
  held 0
  held 1
caught next held
unset held
dtor held
ctor local
ctor callee
  callee 0
  callee 1
dtor callee
dtor local
caught next callee
ctor dthrow
  dthrow 0
  dthrow 1
dtor dthrow
caught LogicException dtor dthrow prev=Exception next dthrow
ctor re
dtor re
inner caught
re finally
outer caught again
ctor rec2
ctor rec1
dtor rec1
rec1 caught next rec1
dtor rec2
rec2 caught next rec2
ctor byref
ctor two
  0/0
  0/1
dtor two
caught next byref
end
ctor a
a v=0
a v=1
dtor a
caught next a
a after
b v=1
b v=2
gen finally
caught gen
b after
ctor outer
ctor inner0
c 0/0
c 0/1
dtor outer
dtor inner0
caught next inner0
c after
dtor byref

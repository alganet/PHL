--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A throw ends the foreach walks it leaves in the try owner's activation before the catch or finally runs
--FILE--
<?php
function gen($t) { try { yield 1; yield 2; } finally { echo "$t gen finally\n"; } }
foreach (gen('outer') as $v) { try { throw new Exception("e$v"); } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; } }
echo "==\n";
try { foreach (gen('mid') as $v) { try { throw new Exception('in'); } catch (Exception $e) { echo "inner caught $v\n"; } } echo "loop done\n"; } catch (Exception $e) { echo "never\n"; }
echo "==\n";
$arr = [1, 2, 3];
try { foreach ($arr as &$r) { $r *= 10; if ($r == 20) throw new Exception('ref'); } } catch (Exception $e) { echo "ref caught\n"; }
unset($r); var_dump($arr);
echo "==\n";
function g2() { try { foreach (gen('inner-gen') as $v) { yield $v; throw new Exception('g'); } } catch (Exception $e) { echo "g2 caught\n"; } yield 99; }
foreach (g2() as $x) echo "x=$x\n";
function thr() {
  foreach (gen('T0') as $a) { try { foreach (gen('T1') as $b) { try { goto TOUT; } finally { echo "tf1\n"; throw new Exception('from finally'); } } } finally { echo "tf0\n"; } }
  TOUT: echo "never\n";
}
try { thr(); } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
function u() { try { foreach (gen('U1') as $b) { throw new Exception('x'); } } finally { echo "uf\n"; } }
try { u(); } catch (Exception $e) { echo "caught\n"; }
function w() { try { foreach (gen('W0') as $a) { foreach (gen('W1') as $b) { throw new Exception('w'); } } } finally { echo "wf\n"; } }
try { w(); } catch (Exception $e) { echo "caught w\n"; }
function gt() { try { yield 1; throw new Exception('gt'); } finally { echo "gt finally\n"; } }
try { foreach (gen('V0') as $a) { foreach (gt() as $v) echo "v=$v\n"; } } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
echo "end\n";
--EXPECT--
caught e1
caught e2
outer gen finally
==
inner caught 1
inner caught 2
mid gen finally
loop done
==
ref caught
array(3) {
  [0]=>
  int(10)
  [1]=>
  int(20)
  [2]=>
  int(3)
}
==
x=1
inner-gen gen finally
g2 caught
x=99
tf1
T1 gen finally
tf0
T0 gen finally
caught from finally
U1 gen finally
uf
caught
W0 gen finally
W1 gen finally
wf
caught w
v=1
gt finally
V0 gen finally
caught gt
end

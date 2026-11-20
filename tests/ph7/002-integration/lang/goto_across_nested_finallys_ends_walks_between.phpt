--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A goto crossing nested trys ends each foreach between them right after the finally inside it
--FILE--
<?php
function gen($t) { try { yield 1; yield 2; } finally { echo "$t gen finally\n"; } }
function m() { foreach (gen('m-outer') as $a) { try { foreach (gen('m-inner') as $b) { try { goto OUT; } finally { echo "m inner finally\n"; } } } finally { echo "m outer finally\n"; } } OUT: echo "m after\n"; }
m(); echo "m returned\n";
function t3() {
  foreach (gen('L0') as $a) { try { foreach (gen('L1') as $b) { try { foreach (gen('L2') as $c) { try { goto OUT; } finally { echo "f2\n"; } } } finally { echo "f1\n"; } } } finally { echo "f0\n"; } }
  OUT: echo "t3 after\n";
}
t3(); echo "t3 returned\n";
foreach (gen('G0') as $a) { try { foreach (gen('G1') as $b) { try { goto GOUT; } finally { echo "gf1\n"; } } } finally { echo "gf0\n"; } }
GOUT: echo "global after\n";
echo "end\n";
--EXPECT--
m inner finally
m-inner gen finally
m outer finally
m-outer gen finally
m after
m returned
f2
L2 gen finally
f1
L1 gen finally
f0
L0 gen finally
t3 after
t3 returned
gf1
G1 gen finally
gf0
G0 gen finally
global after
end

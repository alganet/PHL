--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A jump that runs a crossed try's finally ends the walk of a foreach it leaves right after that finally
--FILE--
<?php
function gen($t) { try { yield 1; yield 2; } finally { echo "$t gen finally\n"; } }
function a() { foreach (gen('a') as $v) { try { goto OUT; } finally { echo "a try finally\n"; } } OUT: echo "a after\n"; }
a(); echo "a returned\n";
function b() { foreach ([1] as $o) { foreach (gen('b') as $v) { try { continue 2; } finally { echo "b try finally\n"; } } } echo "b after\n"; }
b(); echo "b returned\n";
function c() { $i = 0; while ($i++ < 1) { foreach (gen('c') as $v) { try { break 2; } finally { echo "c try finally\n"; } } } echo "c after\n"; }
c(); echo "c returned\n";
function d() { foreach ([1, 2] as $o) { foreach (gen("d$o") as $v) { try { continue 2; } finally { echo "d try finally\n"; } } } echo "d after\n"; }
d(); echo "d returned\n";
function e() { foreach ([1] as $o) { foreach (gen('e-outer') as $a) { foreach (gen('e-inner') as $b) { try { continue 3; } finally { echo "e try finally\n"; } } } } echo "e after\n"; }
e(); echo "e returned\n";
function f() { foreach (gen('f-outer') as $a) { foreach (gen('f-inner') as $b) { try { goto OUT; } finally { echo "f try finally\n"; } } } OUT: echo "f after\n"; }
f(); echo "f returned\n";
function g() { foreach (gen('g-outer') as $a) { try { foreach (gen('g-inner') as $b) { try { break 2; } finally { echo "g inner finally\n"; } } } finally { echo "g outer finally\n"; } } echo "g after\n"; }
g(); echo "g returned\n";
function h() { foreach (gen('h') as $a) { try { break; } finally { echo "h finally\n"; } } echo "h after\n"; }
h(); echo "h returned\n";
function k() { for ($i = 0; $i < 2; $i++) { foreach (gen("k$i") as $a) { try { continue 2; } finally { echo "k finally\n"; } } } echo "k after\n"; }
k(); echo "k returned\n";
--EXPECT--
a try finally
a gen finally
a after
a returned
b try finally
b gen finally
b after
b returned
c try finally
c gen finally
c after
c returned
d try finally
d1 gen finally
d try finally
d2 gen finally
d after
d returned
e try finally
e-inner gen finally
e-outer gen finally
e after
e returned
f try finally
f-inner gen finally
f-outer gen finally
f after
f returned
g inner finally
g-inner gen finally
g outer finally
g-outer gen finally
g after
g returned
h finally
h gen finally
h after
h returned
k finally
k0 gen finally
k finally
k1 gen finally
k after
k returned

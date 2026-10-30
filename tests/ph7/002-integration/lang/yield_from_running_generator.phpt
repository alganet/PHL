--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A generator cannot yield from itself or a delegation chain ending at it
--FILE--
<?php
function gen() { yield from yield; }
try { ($gen = gen())->send($gen); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }

function a() { $b = yield; yield from $b; }
function b() { $a = yield; yield from $a; }
$A = a(); $B = b();
$A->current(); $B->current();
try { $A->send($B); echo "A delegates to B\n"; $B->send($A); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }

function link_() { $next = yield; yield from $next; }
$X = link_(); $Y = link_(); $Z = link_();
$X->current(); $Y->current(); $Z->current();
try { $X->send($Y); $Y->send($Z); echo "X to Y to Z\n"; $Z->send($X); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }

function inner() { yield 1; yield 2; return 3; }
function outer($g) { $r = yield from $g; yield $r; }
foreach (outer(inner()) as $v) { echo $v, "\n"; }
--EXPECT--
Error: Impossible to yield from the Generator being currently run
A delegates to B
Error: Impossible to yield from the Generator being currently run
X to Y to Z
Error: Impossible to yield from the Generator being currently run
1
2
3

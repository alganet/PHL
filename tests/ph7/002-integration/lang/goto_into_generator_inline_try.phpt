--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A goto inside a generator lands in an inline try (from outside it or from a sibling) with its handler live
--FILE--
<?php
function g() { goto M; try { echo "skip\n"; M: echo "in gen try\n"; yield 1; throw new Exception('t'); } catch (Exception $e) { echo "gen caught\n"; } yield 2; }
foreach (g() as $v) echo "v=$v\n";
function h() { try { yield 1; goto N; } finally { echo "h fin\n"; } try { N: echo "h landed\n"; yield 2; } finally { echo "h fin2\n"; } }
foreach (h() as $v) echo "v=$v\n";
function p() { goto IN; try { echo "skipped\n"; IN: echo "p in\n"; yield 1; } finally { echo "p fin\n"; } echo "p after\n"; }
foreach (p() as $v) echo "v=$v\n";
function q() { goto Q; try { Q: yield 1; throw new RuntimeException('q'); } finally { echo "q fin\n"; } }
try { foreach (q() as $v) echo "v=$v\n"; } catch (RuntimeException $e) { echo "outer caught ", $e->getMessage(), "\n"; }
function r() { goto R; try { try { R: echo "r deep\n"; yield 1; throw new LogicException('r'); } finally { echo "r inner fin\n"; } } catch (LogicException $e) { echo "r caught\n"; } yield 2; }
foreach (r() as $v) echo "v=$v\n";
--EXPECT--
in gen try
v=1
gen caught
v=2
v=1
h fin
h landed
v=2
h fin2
p in
v=1
p fin
p after
v=1
q fin
outer caught q
r deep
v=1
r inner fin
r caught
v=2

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An element inserted after an extract() lands in the heap and is extracted in turn
--FILE--
<?php
$spl_hx_q = new SplPriorityQueue;
foreach ([1, 2, 3] as $spl_hx_p) $spl_hx_q->insert("a$spl_hx_p", $spl_hx_p);
$spl_hx_q->extract();
$spl_hx_q->insert("b", 5);
$spl_hx_q->insert("c", 0);
echo count($spl_hx_q), ":";
while ($spl_hx_q->valid()) echo " ", $spl_hx_q->extract();
echo "\n";
$spl_hx_h = new SplMinHeap;
foreach ([3, 1, 2] as $spl_hx_v) $spl_hx_h->insert($spl_hx_v);
$spl_hx_h->extract();
$spl_hx_h->insert(0);
$spl_hx_h->insert(9);
foreach ($spl_hx_h as $spl_hx_k => $spl_hx_v) echo "$spl_hx_k=$spl_hx_v ";
echo "\n";
$spl_hx_m = new SplMaxHeap;
$spl_hx_m->insert(1);
$spl_hx_m->extract();
$spl_hx_m->insert(2);
echo count($spl_hx_m), " ", $spl_hx_m->top(), "\n";
--EXPECT--
4: b a2 a1 c
3=0 2=2 1=3 0=9 
1 2

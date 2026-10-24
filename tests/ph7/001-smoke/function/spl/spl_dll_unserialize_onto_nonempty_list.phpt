--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize() onto a list that already holds elements reads its elements back under keys from 0
--FILE--
<?php
$spl_du_a = new SplDoublyLinkedList;
$spl_du_a->push('x');
$spl_du_a->push('y');
$spl_du_l = new SplDoublyLinkedList;
foreach (['p', 'q', 'r'] as $spl_du_v) $spl_du_l->push($spl_du_v);
$spl_du_l->unserialize($spl_du_a->serialize());
echo count($spl_du_l), " ";
var_dump($spl_du_l[0], $spl_du_l[1]);
$spl_du_l->push('z');
foreach ($spl_du_l as $spl_du_k => $spl_du_v) echo "$spl_du_k=$spl_du_v ";
echo "\n";
$spl_du_q = new SplQueue;
$spl_du_q->enqueue(1);
$spl_du_q->enqueue(2);
$spl_du_r = new SplQueue;
$spl_du_r->enqueue(9);
$spl_du_r->unserialize($spl_du_q->serialize());
$spl_du_r->enqueue(3);
foreach ($spl_du_r as $spl_du_k => $spl_du_v) echo "$spl_du_k=$spl_du_v ";
echo "\n";
--EXPECT--
2 string(1) "x"
string(1) "y"
0=x 1=y 2=z 
0=1 1=2 2=3 

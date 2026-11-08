--TEST--
SplObjectStorage and SplDoublyLinkedList write and read their legacy payloads with one back-reference numbering
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
$y = new stdClass; $z = new stdClass;
$s = new SplObjectStorage; $s[$y] = $z; $s[$z] = [$y, $y];
echo $s->serialize(), "\n";
$s2 = new SplObjectStorage; $s2->unserialize($s->serialize());
$objs = iterator_to_array($s2, false);
var_dump($s2[$objs[0]] === $objs[1], $s2[$objs[1]][0] === $objs[0]);
$d = new SplDoublyLinkedList; $d->push($y); $d->push($y); $d->push([$y, 'k' => "a;b:c"]);
echo $d->serialize(), "\n";
$d2 = new SplDoublyLinkedList; $d2->unserialize($d->serialize());
var_dump(count($d2), $d2[0] === $d2[1], $d2[2][0] === $d2[0], $d2[2]['k']);
$q = new SplQueue; $q->push($z); $q->push($z);
echo $q->serialize(), "\n";
// a legacy payload nested in unserialize() continues that call's numbering
var_dump(unserialize('a:2:{i:0;C:19:"SplDoublyLinkedList":4:{i:1;}i:1;R:3;}')[1]);
foreach (['i:0;:x', 'x', 'i:0;:i:1;garbage'] as $bad) {
    try { (new SplDoublyLinkedList)->unserialize($bad); echo "ok\n"; }
    catch (UnexpectedValueException $e) { echo $e->getMessage(), "\n"; }
}
--EXPECT--
x:i:2;O:8:"stdClass":0:{},O:8:"stdClass":0:{};r:3;,a:2:{i:0;r:2;i:1;r:2;};m:a:0:{}
bool(true)
bool(true)
i:0;:O:8:"stdClass":0:{}:r:2;:a:2:{i:0;r:2;s:1:"k";s:5:"a;b:c";}
int(3)
bool(true)
bool(true)
string(5) "a;b:c"
i:4;:O:8:"stdClass":0:{}:r:2;
int(1)
Error at offset 5 of 6 bytes
Error at offset 0 of 1 bytes
Error at offset 9 of 16 bytes

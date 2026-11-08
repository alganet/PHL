--TEST--
ArrayObject::serialize() numbers its flags, storage and members as one payload, and unserialize() reads it the same way
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
$y = new stdClass; $z = new stdClass;
class AOX extends ArrayObject { public $self = 1; }
$ao = new AOX([$y, $y, [$z, $z]]);
echo $ao->serialize(), "\n";
$ao2 = new AOX;
$ao2->unserialize($ao->serialize());
var_dump($ao2[0] === $ao2[1], $ao2[2][0] === $ao2[2][1], $ao2[0] === $ao2[2][0]);
$o = new ArrayObject();
$o->append($y); $o->append($y); $o->append($o);
echo $o->serialize(), "\n";
$o2 = new ArrayObject;
$o2->unserialize($o->serialize());
var_dump($o2[0] === $o2[1], $o2[2] !== $o2, $o2[2][2] === $o2[2]);
// a payload php wrote reads back with the same identities
$p = new ArrayObject;
$p->unserialize('x:i:0;a:2:{i:0;O:8:"stdClass":0:{}i:1;r:3;};m:a:0:{}');
var_dump($p[0] === $p[1]);
--EXPECT--
x:i:0;a:3:{i:0;O:8:"stdClass":0:{}i:1;r:3;i:2;a:2:{i:0;O:8:"stdClass":0:{}i:1;r:6;}};m:a:1:{s:4:"self";i:1;}
bool(true)
bool(true)
bool(false)
x:i:0;a:3:{i:0;O:8:"stdClass":0:{}i:1;r:3;i:2;O:11:"ArrayObject":4:{i:0;i:0;i:1;a:3:{i:0;r:3;i:1;r:3;i:2;r:5;}i:2;a:0:{}i:3;N;}};m:a:0:{}
bool(true)
bool(true)
bool(true)
bool(true)

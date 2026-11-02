--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A pure enum case is made at its own first access, a backed enum's all at once
--FILE--
<?php
// php makes a pure enum's case object at that case's first access; a backed
// enum makes all of its cases at once, to build its value table
enum Light { case Red; case Amber; case Green; const STOP = self::Red; const N = 3; }
enum Size: int { case S = 1; case M = 2; case L = 3; }

var_dump(spl_object_id(Light::Green));
var_dump(Light::N);
var_dump(spl_object_id(Light::STOP));
var_dump(spl_object_id(Size::L), spl_object_id(Size::S));
var_dump(spl_object_id(Light::Amber));
var_dump(spl_object_id(Light::Red));

enum Dir { case Up; case Down; case Left; }
var_dump(spl_object_id(constant('Dir::Left')));
var_dump(array_map('spl_object_id', Dir::cases()));

// the sorts order cases by when they were made
enum Tier { case Gold; case Silver; case Bronze; }
$t = [Tier::Bronze, Tier::Gold, Tier::Silver, Tier::Gold];
sort($t);
echo implode(',', array_map(fn($c) => $c->name, $t)), "\n";
$k = [Tier::Silver, Tier::Bronze, Tier::Gold];
$v = ['s', 'b', 'g'];
array_multisort($k, $v);
echo implode(',', $v), "\n";
--EXPECT--
int(1)
int(3)
int(2)
int(5)
int(3)
int(6)
int(2)
int(7)
array(3) {
  [0]=>
  int(8)
  [1]=>
  int(9)
  [2]=>
  int(7)
}
Bronze,Gold,Gold,Silver
b,g,s

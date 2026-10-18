--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
FETCH_CLASS constructors and FETCH_FUNC callables are handed every argument
--FILE--
<?php
// FETCH_CLASS hands its constructor every argument it was given: php sets no cap.
class R { public $n; public $c; function __construct(...$a) { $this->c = count($a) . ':' . array_sum($a); } }
$p = new PDO('sqlite::memory:');
$st = $p->query("SELECT 7 AS n");
$st->setFetchMode(PDO::FETCH_CLASS, 'R', range(1, 20));
$r = $st->fetch();
echo "setFetchMode: ", $r->n, " ", $r->c, "\n";
$o = $p->query("SELECT 8 AS n")->fetchObject('R', range(1, 18));
echo "fetchObject: ", $o->n, " ", $o->c, "\n";
$all = $p->query("SELECT 9 AS n")->fetchAll(PDO::FETCH_CLASS, 'R', range(1, 17));
echo "fetchAll: ", $all[0]->n, " ", $all[0]->c, "\n";
$few = $p->query("SELECT 10 AS n")->fetchObject('R', [1, 2]);
echo "two: ", $few->n, " ", $few->c, "\n";
// FETCH_FUNC: one argument per column, however many columns there are
$cols = implode(',', array_map(fn($i) => "$i AS c$i", range(1, 40)));
$r = $p->query("SELECT $cols")->fetchAll(PDO::FETCH_FUNC, function (...$a) { return count($a) . ':' . array_sum($a); });
echo "FETCH_FUNC: ", $r[0], "\n";
--EXPECT--
setFetchMode: 7 20:210
fetchObject: 8 18:171
fetchAll: 9 17:153
two: 10 2:3
FETCH_FUNC: 40:820

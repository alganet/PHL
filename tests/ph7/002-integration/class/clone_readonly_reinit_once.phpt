--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
__clone may re-initialize each readonly property once
--FILE--
<?php
class Point {
    public function __construct(public readonly int $x, public readonly int $y) {}
    public function __clone() {
        $this->x = $this->x + 1;
        try {
            $this->x = 100;
        } catch (Error $e) {
            echo $e->getMessage(), "\n";
        }
        $this->y = $this->y * 10;
    }
}
$p = new Point(1, 2);
$q = clone $p;
var_dump($q->x, $q->y);
try {
    $q->x = 5;
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
$r = clone $q;
var_dump($r->x, $r->y);
class Counter {
    public function __construct(public readonly int $n) {}
    public function __clone() {
        $this->n++;
        try {
            $this->n++;
        } catch (Error $e) {
            echo $e->getMessage(), "\n";
        }
    }
}
$c = clone clone new Counter(1);
var_dump($c->n);
class Retry {
    public function __construct(public readonly int $v) {}
    public function __clone() {
        try {
            $this->v = 'not an int';
        } catch (TypeError $e) {
            echo $e->getMessage(), "\n";
        }
        $this->v = 5;
    }
}
var_dump((clone new Retry(1))->v);
--EXPECT--
Cannot modify readonly property Point::$x
int(2)
int(20)
Cannot modify readonly property Point::$x
Cannot modify readonly property Point::$x
int(3)
int(200)
Cannot modify readonly property Counter::$n
Cannot modify readonly property Counter::$n
int(3)
Cannot assign string to property Retry::$v of type int
int(5)

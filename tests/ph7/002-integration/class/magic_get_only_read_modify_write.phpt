--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Incrementing a property only __get answers reads it there and creates it
--FILE--
<?php
#[AllowDynamicProperties]
class Counter {
    private $base = 10;
    public function __get($name) {
        echo "get($name)\n";
        return $this->base;
    }
}
$c = new Counter;
var_dump($c->hits++);
var_dump($c->hits);
var_dump(++$c->other);
$c->label .= '!';
var_dump($c->label);
$c->sum += 5;
var_dump($c->sum);
var_dump(array_keys(get_object_vars($c)));

#[AllowDynamicProperties]
class ByRef {
    private $shared = 0;
    public function &__get($name) { return $this->shared; }
}
$r = new ByRef;
echo $r->f++, $r->f++, $r->f++, "\n";
--EXPECT--
get(hits)
int(10)
int(11)
get(other)
int(11)
get(label)
string(3) "10!"
get(sum)
int(15)
array(4) {
  [0]=>
  string(4) "hits"
  [1]=>
  string(5) "other"
  [2]=>
  string(5) "label"
  [3]=>
  string(3) "sum"
}
012

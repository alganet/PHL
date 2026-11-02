--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A builtin's by-reference answer into a typed property is coerced or refused
--FILE--
<?php
// a builtin's by-reference answer stored into a typed property is coerced
// to the property's type, or refused and not stored
class Stats {
    public int $pct = -1;
    public ?float $count = null;
    public string $replaced = "";
    public array $groups = [];
}
$s = new Stats;

similar_text("same", "same", $s->pct);   // float 100.0 fits an int
var_dump($s->pct);

var_dump(str_replace("a", "b", "aaa", $s->replaced));   // int 3 becomes "3"
var_dump($s->replaced);

var_dump(preg_replace('/a/', 'b', 'aa', -1, $s->count));  // int 2 becomes 2.0
var_dump($s->count);

var_dump(preg_match('/(a)/', 'a', $s->groups));
var_dump($s->groups);

try {
    preg_match('/a/', 'a', $s->pct);
} catch (TypeError $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
var_dump($s->pct);

$ref = &$s->pct;
try {
    parse_str("k=v", $ref);
} catch (TypeError $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
var_dump($s->pct);

// refused before the builtin does any work: no attempt to open the file
try {
    getimagesize(__DIR__ . "/no-such-image.png", $s->pct);
} catch (TypeError $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
var_dump($s->pct);
--EXPECT--
int(100)
string(3) "bbb"
string(1) "3"
string(2) "bb"
float(2)
int(1)
array(2) {
  [0]=>
  string(1) "a"
  [1]=>
  string(1) "a"
}
TypeError: Cannot assign array to reference held by property Stats::$pct of type int
int(100)
TypeError: Cannot assign array to reference held by property Stats::$pct of type int
int(100)
TypeError: Cannot assign array to reference held by property Stats::$pct of type int
int(100)

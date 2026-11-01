--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unset typed property is answered by the magic methods
--FILE--
<?php
class LazyRecord {
    public int $id;
    public readonly string $name;

    public function __construct() {
        unset($this->id, $this->name);
    }

    public function __get($property) {
        echo "loading $property\n";
        $this->id = 7;
        $this->name = "seven";
        return $this->$property;
    }
}

$record = new LazyRecord();
var_dump($record);
var_dump($record->name);
var_dump($record->id, $record->name);

class Watched {
    public int $count = 1;
    public function __isset($property) { echo "isset $property\n"; return true; }
    public function __set($property, $value) { echo "set $property\n"; }
}
$watched = new Watched();
unset($watched->count);
var_dump(isset($watched->count));
$watched->count = 5;
var_dump($watched);

class Plain {
    public int $value;
    public function __construct() { unset($this->value); }
}
try {
    var_dump((new Plain())->value);
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
--EXPECT--
object(LazyRecord)#1 (0) {
  ["id"]=>
  uninitialized(int)
  ["name"]=>
  uninitialized(string)
}
loading name
string(5) "seven"
int(7)
string(5) "seven"
isset count
bool(true)
set count
object(Watched)#2 (0) {
  ["count"]=>
  uninitialized(int)
}
Typed property Plain::$value must not be accessed before initialization

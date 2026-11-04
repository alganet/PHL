--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
jsonSerialize guards its object against JSON recursion across calls
--FILE--
<?php
// While an object's jsonSerialize() runs, that object is guarded against JSON
// recursion -- across json_encode() calls, not just within one: encoding it
// again from inside jsonSerialize(), or from a __debugInfo() a var_dump there
// reaches, is JSON_ERROR_RECURSION. Returning $this drops the guard and the
// object's public properties are encoded; a replacement value is encoded under
// it. The guard is gone once json_encode() returns, or throws.
class Inner implements JsonSerializable {
    public $a = 1;
    private $hidden = 2;
    public function jsonSerialize(): mixed {
        var_dump(json_encode($this), json_last_error_msg());
        return $this;
    }
}
var_dump(json_encode(new Inner));

class Dumped implements JsonSerializable {
    public $a = 1;
    public function __debugInfo() { return ['nested' => json_encode($this)]; }
    public function jsonSerialize(): mixed { var_dump($this); return $this; }
}
var_dump(json_encode(new Dumped));

class Wrapper implements JsonSerializable {
    public function jsonSerialize(): mixed { return ['me' => json_encode($this), 'n' => 2]; }
}
var_dump(json_encode(new Wrapper));
var_dump(json_encode(new Wrapper, JSON_PARTIAL_OUTPUT_ON_ERROR));

class Thrower implements JsonSerializable {
    public $n = 0;
    public function jsonSerialize(): mixed {
        if ($this->n++ == 0) throw new RuntimeException('first');
        return 'second';
    }
}
$t = new Thrower;
try { json_encode($t); } catch (RuntimeException $e) { echo $e->getMessage(), "\n"; }
var_dump(json_encode($t));
--EXPECT--
bool(false)
string(18) "Recursion detected"
string(7) "{"a":1}"
object(Dumped)#1 (1) {
  ["nested"]=>
  bool(false)
}
string(7) "{"a":1}"
string(18) "{"me":false,"n":2}"
string(18) "{"me":false,"n":2}"
first
string(8) ""second""

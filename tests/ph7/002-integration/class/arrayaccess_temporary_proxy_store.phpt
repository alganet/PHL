--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A nested ArrayAccess write keeps the temporary proxy alive for offsetSet
--FILE--
<?php
// offsetGet() answers a fresh proxy object; the nested write calls offsetSet()
// on that temporary, which nothing else holds.
class Cell implements ArrayAccess {
    public function __construct(private Box $box, private $row) {}
    public function offsetExists($k): bool { return isset($this->box->rows[$this->row][$k]); }
    public function offsetGet($k): mixed { return $this->box->rows[$this->row][$k] ?? null; }
    public function offsetSet($k, $v): void { echo "set {$this->row}.$k\n"; $this->box->rows[$this->row][$k] = $v; }
    public function offsetUnset($k): void { unset($this->box->rows[$this->row][$k]); }
    public function __destruct() { echo "proxy {$this->row} gone\n"; }
}
class Box implements ArrayAccess {
    public $rows = [];
    public function offsetExists($k): bool { return isset($this->rows[$k]); }
    public function offsetGet($k): mixed { return new Cell($this, $k); }
    public function offsetSet($k, $v): void { $this->rows[$k] = $v; }
    public function offsetUnset($k): void { unset($this->rows[$k]); }
}
$b = new Box;
$b[0]['name'] = 'first';
$b[1]['name'] = 'second';
echo $b[0]['name'], " ", $b[1]['name'], "\n";
$b[0]['name'] .= '!';
var_dump($b->rows);
--EXPECT--
set 0.name
proxy 0 gone
set 1.name
proxy 1 gone
proxy 0 gone
first proxy 1 gone
second
set 0.name
proxy 0 gone
array(2) {
  [0]=>
  array(1) {
    ["name"]=>
    string(6) "first!"
  }
  [1]=>
  array(1) {
    ["name"]=>
    string(6) "second"
  }
}

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
serialize() writes a Serializable class through its serialize() method
--INI--
error_reporting=E_ALL & ~E_DEPRECATED
--FILE--
<?php
class Note implements Serializable {
    public $text = "hi";
    public function serialize() { return "T=" . $this->text; }
    public function unserialize($data) { $this->text = substr($data, 2); }
}
class Nothing implements Serializable {
    public function serialize() { return null; }
    public function unserialize($data) {}
}
class Wrong implements Serializable {
    public function serialize() { return 42; }
    public function unserialize($data) {}
}
class Both implements Serializable {
    public function serialize() { return "x"; }
    public function unserialize($data) {}
    public function __serialize(): array { return ['a' => 1]; }
    public function __unserialize(array $a): void {}
}
$n = new Note;
$s = serialize([$n, $n, new Nothing, new Both]);
var_dump($s);
var_dump(unserialize($s));
try { serialize(new Wrong); } catch (Exception $e) { echo $e->getMessage(), "\n"; }
var_dump(serialize(new ArrayObject([1])));
--EXPECT--
string(74) "a:4:{i:0;C:4:"Note":4:{T=hi}i:1;r:2;i:2;N;i:3;O:4:"Both":1:{s:1:"a";i:1;}}"
array(4) {
  [0]=>
  object(Note)#3 (1) {
    ["text"]=>
    string(2) "hi"
  }
  [1]=>
  object(Note)#3 (1) {
    ["text"]=>
    string(2) "hi"
  }
  [2]=>
  NULL
  [3]=>
  object(Both)#2 (0) {
  }
}
Wrong::serialize() must return a string or NULL
string(65) "O:11:"ArrayObject":4:{i:0;i:0;i:1;a:1:{i:0;i:1;}i:2;a:0:{}i:3;N;}"

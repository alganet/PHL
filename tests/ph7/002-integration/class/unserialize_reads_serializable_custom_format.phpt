--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize() reads the C: format of a Serializable class
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Box implements Serializable {
    public $v;
    public function serialize() { return "x"; }
    public function unserialize($d) { echo "unserialize($d)\n"; $this->v = $d; }
    public function __serialize(): array { return []; }
    public function __unserialize(array $a): void { echo "never\n"; }
    public function __wakeup() { echo "never\n"; }
}
class Bad implements Serializable {
    public function serialize() { return ""; }
    public function unserialize($d) { throw new RuntimeException("no $d"); }
    public function __serialize(): array { return []; }
    public function __unserialize(array $a): void {}
}
class Plain {}
$cases = [
    'C:3:"Box":5:{hello}',
    'a:2:{i:0;C:3:"Box":1:{a}i:1;r:2;}',
    'C:3:"Bad":2:{zz}',
    'C:5:"Plain":2:{zz}',
    'C:3:"Box":9:{x}',
    'C:3:"Box":1:{xy}',
    'C:7:"Missing":0:{}',
    'C:7:"WeakMap":0:{}',
];
foreach ($cases as $c) {
    try {
        var_dump(unserialize($c));
    } catch (Throwable $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }
}
var_dump(unserialize('C:3:"Box":1:{q}', ['allowed_classes' => false]));
var_dump(unserialize('C:11:"ArrayObject":21:{x:i:0;a:0:{};m:a:0:{}}'));
try {
    unserialize('C:7:"Closure":0:{}');
} catch (Exception $e) {
    echo $e->getMessage(), "\n";
}
--EXPECTF--
unserialize(hello)
object(Box)#1 (1) {
  ["v"]=>
  string(5) "hello"
}
unserialize(a)
array(2) {
  [0]=>
  object(Box)#1 (1) {
    ["v"]=>
    string(1) "a"
  }
  [1]=>
  object(Box)#1 (1) {
    ["v"]=>
    string(1) "a"
  }
}
RuntimeException: no zz

Warning: Class Plain has no unserializer in %s on line 29
object(Plain)#1 (0) {
}

Warning: Insufficient data for unserializing - 9 required, 2 present in %s on line 29

Warning: unserialize(): Error at offset 13 of 15 bytes in %s on line 29
bool(false)

Warning: unserialize(): Error at offset 14 of 16 bytes in %s on line 29
bool(false)

Warning: Class __PHP_Incomplete_Class has no unserializer in %s on line 29
object(__PHP_Incomplete_Class)#1 (1) {
  ["__PHP_Incomplete_Class_Name"]=>
  string(7) "Missing"
}
Exception: Unserialization of 'WeakMap' is not allowed

Warning: Class __PHP_Incomplete_Class has no unserializer in %s on line 34
object(__PHP_Incomplete_Class)#2 (1) {
  ["__PHP_Incomplete_Class_Name"]=>
  string(3) "Box"
}
object(ArrayObject)#2 (1) {
  ["storage":"ArrayObject":private]=>
  array(0) {
  }
}
Unserialization of 'Closure' is not allowed

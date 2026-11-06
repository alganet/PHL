--TEST--
array_splice() dropping several throwing destructors chains their throws and still finishes the splice
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
class T {
    function __construct(public $n) {}
    function __destruct() { throw new Exception("d" . $this->n); }
}
$a = [new T(1), new T(2), 3];
try {
    array_splice($a, 0, 2);
    echo "not reached\n";
} catch (Exception $e) {
    echo "caught ", $e->getMessage(), ", previous ", $e->getPrevious()?->getMessage(), "\n";
}
var_dump($a);
$a = [new T(3), 5, new T(4)];
try {
    array_splice($a, 0, 3, ["x", "y"]);
} catch (Exception $e) {
    echo "caught ", $e->getMessage(), ", previous ", $e->getPrevious()?->getMessage(), "\n";
}
var_dump($a);
?>
--EXPECT--
caught d2, previous d1
array(1) {
  [0]=>
  int(3)
}
caught d4, previous d3
array(2) {
  [0]=>
  string(1) "x"
  [1]=>
  string(1) "y"
}

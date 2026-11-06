--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A SimpleXMLElement subclass's own __debugInfo() is what var_dump and print_r show
--EXTENSIONS--
simplexml
--FILE--
<?php
// a plain SimpleXMLElement keeps php's own presentation
var_dump(simplexml_load_string('<r k="v"><c>t</c></r>'));

class Shown extends SimpleXMLElement {
    public function __debugInfo(): array {
        echo "override called\n";
        return ['summary' => $this->getName() . ' with ' . $this->count() . ' children'];
    }
}
$x = simplexml_load_string('<root><a/><b/></root>', Shown::class);
var_dump($x);
print_r($x);
echo "\n";
// the other surfaces still show the document
var_dump(array_keys((array) $x));
echo json_encode($x), "\n";
?>
--EXPECT--
object(SimpleXMLElement)#1 (2) {
  ["@attributes"]=>
  array(1) {
    ["k"]=>
    string(1) "v"
  }
  ["c"]=>
  string(1) "t"
}
override called
object(Shown)#1 (1) {
  ["summary"]=>
  string(20) "root with 2 children"
}
override called
Shown Object
(
    [summary] => root with 2 children
)

array(2) {
  [0]=>
  string(1) "a"
  [1]=>
  string(1) "b"
}
{"a":{},"b":{}}

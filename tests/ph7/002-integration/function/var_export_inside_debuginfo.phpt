--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
var_export($this) inside __debugInfo() while var_dump() or print_r() is in that object is no cycle: php gives a class with __debugInfo (or __get/__set/__isset/__unset) one recursion mark per purpose
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Guarded implements JsonSerializable {
    public $a = 1;
    public function __debugInfo(): array { return ['export' => var_export($this, true)]; }
    public function jsonSerialize(): mixed { echo var_export($this, true), "\n"; return 1; }
}
class Plain implements JsonSerializable {
    public $a = 2;
    public function jsonSerialize(): mixed { echo var_export($this, true), "\n"; return 2; }
}
class Inherits extends Guarded {}
var_dump(new Guarded);
var_dump(new Inherits);
echo json_encode(new Guarded), "\n";
echo json_encode(new Plain), "\n";
print_r(new Guarded);
echo "\n";
?>
--EXPECT--
object(Guarded)#1 (1) {
  ["export"]=>
  string(44) "\Guarded::__set_state(array(
   'a' => 1,
))"
}
object(Inherits)#1 (1) {
  ["export"]=>
  string(45) "\Inherits::__set_state(array(
   'a' => 1,
))"
}
\Guarded::__set_state(array(
   'a' => 1,
))
1
\Plain::__set_state(array(
   'a' => 2,
))
2
Guarded Object
(
    [export] => \Guarded::__set_state(array(
   'a' => 1,
))
)


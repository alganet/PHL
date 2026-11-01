--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
clone() with updates from a parent writes that parent's private property
--FILE--
<?php
class Base {
    private string $secret = 'base';
    public function withSecret(string $s): static { return clone($this, ['secret' => $s]); }
    public function secret(): string { return $this->secret; }
}
class Child extends Base { public string $own = 'child'; }
$c = (new Child)->withSecret('hidden');
echo $c->secret(), "\n";
var_dump($c);

--EXPECT--
hidden
object(Child)#2 (2) {
  ["secret":"Base":private]=>
  string(6) "hidden"
  ["own"]=>
  string(5) "child"
}

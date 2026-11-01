--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
instanceof self with no class scope is refused for an object
--FILE--
<?php
$o = new stdClass;
foreach ([fn() => $o instanceof self, fn() => $o instanceof static, fn() => $o instanceof parent, fn() => 5 instanceof self, fn() => $o instanceof SELF] as $f) {
    try { var_dump($f()); } catch (Error $e) { echo $e->getMessage(), "\n"; }
}
class P {}
class K extends P { function t($o) { return [$o instanceof self, $o instanceof parent, $o instanceof static]; } }
var_dump((new K)->t(new K));
--EXPECT--
Cannot access "self" when no class scope is active
Cannot access "static" when no class scope is active
Cannot access "parent" when no class scope is active
bool(false)
Cannot access "self" when no class scope is active
array(3) {
  [0]=>
  bool(true)
  [1]=>
  bool(true)
  [2]=>
  bool(true)
}

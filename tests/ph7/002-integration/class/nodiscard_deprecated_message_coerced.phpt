--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
NoDiscard and Deprecated hold their ?string arguments converted
--FILE--
<?php
class S { function __toString(): string { return "str"; } }
var_dump(new NoDiscard(5), new NoDiscard(new S), new Deprecated(7, 8.5), new Deprecated(null, true));
#[\NoDiscard(5)] function g(): int { return 1; }
#[\Deprecated(message: 7)] function h() {}
foreach (['g', 'h'] as $fn) {
    foreach ((new ReflectionFunction($fn))->getAttributes() as $a) {
        var_dump($a->newInstance());
    }
}
try { new NoDiscard([]); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
--EXPECT--
object(NoDiscard)#1 (1) {
  ["message"]=>
  string(1) "5"
}
object(NoDiscard)#2 (1) {
  ["message"]=>
  string(3) "str"
}
object(Deprecated)#3 (2) {
  ["message"]=>
  string(1) "7"
  ["since"]=>
  string(3) "8.5"
}
object(Deprecated)#4 (2) {
  ["message"]=>
  NULL
  ["since"]=>
  string(1) "1"
}
object(NoDiscard)#4 (1) {
  ["message"]=>
  string(1) "5"
}
object(Deprecated)#3 (2) {
  ["message"]=>
  string(1) "7"
  ["since"]=>
  NULL
}
NoDiscard::__construct(): Argument #1 ($message) must be of type ?string, array given

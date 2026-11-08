--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A constant that spreads a self-referencing constant is refused as self-referencing
--FILE--
<?php
class D { const A = self::B; const B = self::A; }
class E { const A = [...self::B]; const B = [...self::A]; }
class F { const A = [...self::B]; const B = self::A; }
class G { const A = [1, ...self::A]; }
class H { const A = self::B + 1; const B = self::A * 2; }
class C { public const FOO = [0, ...self::ARR, 4]; public const ARR = [1, 2, 3]; public static $bar = [...self::ARR]; }
var_dump(C::FOO, C::$bar);
foreach (['D', 'E', 'F', 'G', 'H'] as $c) {
    try {
        var_dump(constant("$c::A"));
    } catch (Error $e) {
        echo "$c: ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
array(5) {
  [0]=>
  int(0)
  [1]=>
  int(1)
  [2]=>
  int(2)
  [3]=>
  int(3)
  [4]=>
  int(4)
}
array(3) {
  [0]=>
  int(1)
  [1]=>
  int(2)
  [2]=>
  int(3)
}
D: Error: Cannot declare self-referencing constant self::A
E: Error: Cannot declare self-referencing constant self::A
F: Error: Cannot declare self-referencing constant self::A
G: Error: Cannot declare self-referencing constant self::A
H: Error: Cannot declare self-referencing constant self::A

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter default that throws ends the call before the body
--FILE--
<?php
class S { function __toString(): string { throw new Exception('s'); } }
function body() { echo "body ran\n"; }
function u($y = new S > '') { body(); }
function v($a, $y = new S > '', $z = 3) { body(); }
class K { function m($y = new S > '') { body(); } function __construct($y = new S > '') { body(); } static function s($y = new S > '') { body(); } }
function g($y = new S > '') { body(); yield 1; }
$tries = [
  'plain' => fn() => u(),
  'named' => fn() => v(a: 1),
  'named skip' => fn() => v(1, z: 4),
  'method' => fn() => (new ReflectionClass('K'))->newInstanceWithoutConstructor()->m(),
  'ctor' => fn() => new K(),
  'static' => fn() => K::s(),
  'closure' => fn() => (function ($y = new S > '') { body(); })(),
  'generator' => fn() => g(),
  'callback' => fn() => array_map('u', [1]) && u(),
];
foreach ($tries as $what => $t) {
  try { $t(); echo "$what: no throw\n"; } catch (Exception $e) { echo "$what: caught ", $e->getMessage(), "\n"; }
}
echo "end\n";
--EXPECT--
plain: caught s
named: caught s
named skip: caught s
method: caught s
ctor: caught s
static: caught s
closure: caught s
generator: caught s
body ran
callback: caught s
end

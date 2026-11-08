--TEST--
spl_autoload_register() keeps the callable it resolved to: one record per callee, shown and unregistered by it
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
function MyLoad($c) {}
class P { static function s($c) {} function i($c) {} function __call($n, $a) {} static function __callStatic($n, $a) {} }
class C extends P {}
$o = new C;
$inv = new class { function __invoke($c) {} };
function show() {
    foreach (spl_autoload_functions() as $x) {
        if (is_object($x)) { echo "  object\n"; continue; }
        if (is_array($x)) { echo "  [", is_object($x[0]) ? 'object ' . get_class($x[0]) : "'$x[0]'", ", '$x[1]']\n"; continue; }
        echo "  '$x'\n";
    }
}
// one autoloader per resolved callable, shown as php resolved it
foreach (['myload', '\\MyLoad', 'c::s', ['c', 's'], [$o, 's'], 'P::S', [$o, 'i'], [$o, 'magic'], [$o, 'MAGIC'], ['C', 'magicS'], 'C::magicS', $inv, 'SPL_AUTOLOAD', 'spl_autoload'] as $cb) {
    spl_autoload_register($cb);
}
show();
// unregister finds a record by any spelling that resolves to it
var_dump(spl_autoload_unregister([$o, 's']));
var_dump(spl_autoload_unregister('MYLOAD'));
var_dump(spl_autoload_unregister([new C, 'i']));
var_dump(spl_autoload_unregister('\\Spl_Autoload'));
show();
--EXPECT--
  'MyLoad'
  ['C', 's']
  ['P', 's']
  [object C, 'i']
  [object C, 'magic']
  [object C, 'MAGIC']
  ['C', 'magicS']
  object
  'spl_autoload'
bool(true)
bool(true)
bool(false)
bool(true)
  ['P', 's']
  [object C, 'i']
  [object C, 'magic']
  [object C, 'MAGIC']
  ['C', 'magicS']
  object

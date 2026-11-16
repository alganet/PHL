--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A Phar object built without its constructor refuses as php's does
--FILE--
<?php
// A Phar, PharData or PharFileInfo with no archive behind it: the phar classes'
// own methods refuse with php's BadMethodCallException, the directory walk they
// inherit with "Object not initialized", and the rest answers as SPL's does.
function try_($label, callable $f) {
    try { $r = $f(); echo "$label: ", var_export($r, true), "\n"; }
    catch (Throwable $e) { echo "$label: ", get_class($e), ': ', $e->getMessage(), "\n"; }
}
$p = (new ReflectionClass('Phar'))->newInstanceWithoutConstructor();
try_('getModified', fn() => $p->getModified());
try_('count', fn() => $p->count());
try_('offsetGet', fn() => $p->offsetGet('a'));
try_('addFromString', fn() => $p->addFromString('a', 'b'));
try_('setStub', fn() => $p->setStub('<?php __HALT_COMPILER();'));
try_('key', fn() => $p->key());
try_('getFlags', fn() => $p->getFlags());
$d = (new ReflectionClass('PharData'))->newInstanceWithoutConstructor();
try_('PharData getVersion', fn() => $d->getVersion());
$f = (new ReflectionClass('PharFileInfo'))->newInstanceWithoutConstructor();
try_('PharFileInfo getCRC32', fn() => $f->getCRC32());
try_('PharFileInfo getSize', fn() => $f->getSize());
try_('PharFileInfo __toString', fn() => (string)$f);
class MyPhar extends Phar { function __construct() {} }
try_('subclass isBuffering', fn() => (new MyPhar)->isBuffering());
// a real archive is untouched
$tmp = sys_get_temp_dir() . '/phl_gate_' . getmypid() . '.tar';
@unlink($tmp);
$t = new PharData($tmp);
$t->addFromString('x.txt', 'hello');
try_('real', fn() => [count($t), $t['x.txt']->getContent()]);
unset($t); @unlink($tmp);
--EXPECT--
getModified: BadMethodCallException: Cannot call method on an uninitialized Phar object
count: BadMethodCallException: Cannot call method on an uninitialized Phar object
offsetGet: BadMethodCallException: Cannot call method on an uninitialized Phar object
addFromString: BadMethodCallException: Cannot call method on an uninitialized Phar object
setStub: BadMethodCallException: Cannot call method on an uninitialized Phar object
key: Error: Object not initialized
getFlags: 0
PharData getVersion: BadMethodCallException: Cannot call method on an uninitialized Phar object
PharFileInfo getCRC32: BadMethodCallException: Cannot call method on an uninitialized PharFileInfo object
PharFileInfo getSize: Error: Object not initialized
PharFileInfo __toString: ''
subclass isBuffering: BadMethodCallException: Cannot call method on an uninitialized Phar object
real: array (
  0 => 1,
  1 => 'hello',
)

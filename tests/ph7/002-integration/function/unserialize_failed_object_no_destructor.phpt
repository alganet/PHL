--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize() runs no __destruct() on an object it gave up while it was to be woken
--FILE--
<?php
// unserialize() gives up an object whose members failed to read, or whose queued
// wake-up threw, without ever running its __destruct() -- when it was going to be woken.
#[AllowDynamicProperties] class W { public function __wakeup() { echo "wakeup ", static::class, "\n"; } public function __destruct() { echo "dtor ", static::class, "\n"; } }
#[AllowDynamicProperties] class P { public function __destruct() { echo "dtor P\n"; } }
class U { public function __unserialize(array $d) { echo "unserialize U\n"; } public function __destruct() { echo "dtor U\n"; } }
class Boom { public function __wakeup() { throw new Exception('no'); } public function __destruct() { echo "dtor Boom\n"; } }
function t($label, $s) {
    echo "-- $label\n";
    try { var_dump(@unserialize($s)); } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
    gc_collect_cycles();
}
t('wakeup class, bad member', 'O:1:"W":1:{s:10:"";}');
t('plain class, bad member: its destructor runs', 'O:1:"P":1:{s:10:"";}');
t('__unserialize class, bad member', 'O:1:"U":1:{s:10:"";}');
t('wakeup class inside a plain one, inner bad', 'O:1:"P":1:{s:1:"a";O:1:"W":1:{s:10:"";}}');
t('good wakeup object then a bad member after it', 'a:2:{i:0;O:1:"W":0:{}i:1;s:10:"";}');
t('throwing wakeup, then a queued one', 'a:2:{i:0;O:4:"Boom":0:{}i:1;O:1:"W":0:{}}');
echo "end\n";
--EXPECT--
-- wakeup class, bad member
bool(false)
-- plain class, bad member: its destructor runs
dtor P
bool(false)
-- __unserialize class, bad member
bool(false)
-- wakeup class inside a plain one, inner bad
dtor P
bool(false)
-- good wakeup object then a bad member after it
wakeup W
dtor W
bool(false)
-- throwing wakeup, then a queued one
caught no
end

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A container freed while the cycle collector buffers it leaves the buffer: making and dropping objects and arrays in a loop buffers nothing, runs no collection and grows no memory, and a real cycle is still collected
--INI--
zend.enable_gc=1
--FILE--
<?php
/* A container freed while buffered leaves the root buffer: a loop that makes
 * and drops objects and arrays buffers nothing, runs no collection and does
 * not grow the buffer -- in the main script as in a function. */
function delta($from) {
    $now = gc_status();
    /* a root or two is the live values around the loop, not the loop's */
    $roots = $now['roots'] - $from['roots'];
    return sprintf('roots %s, runs %+d, collected %+d', abs($roots) <= 2 ? 'steady' : "grew by $roots",
        $now['runs'] - $from['runs'], $now['collected'] - $from['collected']);
}
$s = gc_status();
for ($i = 0; $i < 30000; $i++) { $o = new stdClass; $o->p = array(1); unset($o); }
echo 'global objects: ', delta($s), "\n";
$s = gc_status();
for ($i = 0; $i < 30000; $i++) { $a = array(new stdClass); $a = null; }
echo 'global arrays: ', delta($s), "\n";
function local() {
    $s = gc_status();
    for ($i = 0; $i < 30000; $i++) { $o = new ArrayObject(array($i)); unset($o); }
    echo 'local objects: ', delta($s), "\n";
}
local();
$m = memory_get_usage();
for ($i = 0; $i < 30000; $i++) { $o = new stdClass; unset($o); }
echo 'memory grew: ', memory_get_usage() - $m > 4096 ? 'yes' : 'no', "\n";
/* a real cycle is still found */
$x = new stdClass;
$x->self = $x;
unset($x);
echo 'cycle collected: ', gc_collect_cycles(), "\n";
--EXPECT--
global objects: roots steady, runs +0, collected +0
global arrays: roots steady, runs +0, collected +0
local objects: roots steady, runs +0, collected +0
memory grew: no
cycle collected: 1

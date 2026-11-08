--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A callable resolved to __call where it was made still runs __call inside the class that hides the method
--FILE--
<?php
class L {
    public function __call($m, $a) { echo "__call $m ", $a[0], "\n"; }
    protected function hidden($c) { echo "protected $c\n"; }
    function run($f, $x) { $f($x); }
    public function shown($c) { echo "public $c\n"; }
    function lookup($n) { class_exists($n); }
}
class R {
    static function mk($a) { return Closure::fromCallable($a); }
    static function reg($a) { return call_user_func_array('spl_autoload_register', [$a]); }
}
$l = new L;
$f = Closure::fromCallable([$l, 'hidden']);
$f('global');
$l->run($f, 'fromCallable, run inside L');
$l->run(R::mk([$l, 'hidden']), 'made in R, run inside L');
$l->run([$l, 'hidden'](...), 'first-class syntax, run inside L');
$l->run(Closure::fromCallable([$l, 'shown']), 'public method');

spl_autoload_register([$l, 'hidden']);
$l->lookup('FromGlobal');
spl_autoload_unregister([$l, 'hidden']);
R::reg([$l, 'hidden']);
$l->lookup('FromR');
register_shutdown_function([$l, 'hidden'], 'shutdown');
--EXPECT--
__call hidden global
__call hidden fromCallable, run inside L
__call hidden made in R, run inside L
__call hidden first-class syntax, run inside L
public public method
__call hidden FromGlobal
__call hidden FromR
__call hidden shutdown

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A unit compiled again gives back the anonymous functions it declared
--FILE--
<?php
/* Each eval() of new code declares its closures anew. Once the unit has run,
 * a declaration only a Closure object still needs lives as long as that
 * object; one nothing holds goes, with its names, its variable records and
 * its captures. A loop that evals closure-declaring code keeps nothing per
 * round here; php keeps ~260 B per closure declared, so the bound is that. */
$codes = [
    'lambda' => 'function ($x) { return $x + 1; };',
    'use'    => '$y = 1; function ($x) use ($y) { return $x + $y; };',
    'arrow'  => 'fn ($x) => $x * 2;',
    'called' => '$f = function ($x) { return $x + 1; }; $f(1);',
    'nested arrow' => 'fn ($a) => fn ($b) => $a + $b;',
    'static'  => 'static function ($longer_parameter_name) { return $longer_parameter_name; };',
];
foreach ($codes as $name => $code) {
    for ($i = 0; $i < 100; $i++) { eval($code); }
    $m0 = memory_get_usage();
    for ($i = 0; $i < 2000; $i++) { eval($code); }
    $per = (memory_get_usage() - $m0) / 2000 / ($name === 'nested arrow' ? 2 : 1);
    echo $name, ': ', $per < 400 ? 'bounded' : "grew $per per closure", "\n";
}

/* ...and what a Closure object still holds keeps working */
class EvalClo { private $p = 'priv'; function m() { return eval('return function () { return $this->p; };'); } }
$f = eval('return function ($a) use (&$out) { $out = $a; return $a * 2; };');
var_dump($f(21), $out);
$g = eval('return fn ($x) => fn ($y) => $x . $y;'); $h = $g('a'); unset($g); var_dump($h('b'));
$gen = eval('return (function () { yield 1; yield 2; return 3; })();');
foreach ($gen as $v) { echo "y$v "; } echo $gen->getReturn(), "\n";
$c = eval('return function () { return get_class($this); };'); $b = Closure::bind($c, new EvalClo, EvalClo::class); unset($c); var_dump($b());
$st = eval('return function () { static $n = 0; return ++$n; };'); $st(); $st(); var_dump($st()); $st2 = clone $st; var_dump($st2(), $st());
eval('function made_in_eval($n) { return function () use ($n) { return $n * 10; }; }'); var_dump(made_in_eval(4)(), made_in_eval(5)());
var_dump((new EvalClo)->m()());
$keep = []; for ($i = 0; $i < 5; $i++) { $keep[] = eval('return function () use ($i) { return $i; };'); }
echo implode(',', array_map(fn ($f) => $f(), $keep)), "\n";
$n = eval('return function () { return function () { return function () { return "deep"; }; }; };'); $d = $n()(); unset($n); var_dump($d());
$r = new ReflectionFunction(eval('return function (int $q = 5) { return $q; };'));
var_dump($r->getNumberOfParameters(), $r->getParameters()[0]->getDefaultValue(), $r->invoke());

/* a by-reference capture of a variable not yet there creates it in the
 * declaring scope, which keeps it after the closure and its unit are gone */
eval('$byref = function () use (&$madeByCapture, &$alsoMade) { $madeByCapture = "set"; };');
$byref(); unset($byref);
for ($i = 0; $i < 20; $i++) { eval('$noise' . $i . ' = fn () => $i;'); unset(${'noise' . $i}); }
var_dump($madeByCapture, $alsoMade, array_key_exists('alsoMade', get_defined_vars()));
function capturesInFunction() { eval('$g = function () use (&$local) { $local = 7; }; $g();'); unset($g); return $local; }
var_dump(capturesInFunction(), capturesInFunction());
--EXPECT--
lambda: bounded
use: bounded
arrow: bounded
called: bounded
nested arrow: bounded
static: bounded
int(42)
int(21)
string(2) "ab"
y1 y2 3
string(7) "EvalClo"
int(3)
int(4)
int(4)
int(40)
int(50)
string(4) "priv"
0,1,2,3,4
string(4) "deep"
int(1)
int(5)
int(5)
string(3) "set"
NULL
bool(true)
int(7)
int(7)

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An eval() of a switch or a match gives back its cases and arms
--DESCRIPTION--
A switch's case values and a match's conditions and results compile into chunks
of their own, kept on the statement's record; nothing gave the record back when
the eval()'d unit ended (~900 B a switch, ~2.4 KB a match, per compile), nor an
anonymous function declared in one of those chunks or in a catch or finally
body (php keeps ~260 B per closure declared). A closure the code of a unit
still alive declares -- in a function body, a match arm, a class's constant
expressions -- keeps working however many units come and go after it.
--FILE--
<?php
function armClosure($n) { return match ($n) { 1 => fn () => 'arm one', default => function () { return 'arm other'; } }; }
function caseClosure($n) { switch ($n) { case 1: $f = fn () => 'case one'; break; default: $f = fn () => 'case other'; } return $f; }
class WithClosures {
    public $f = static function () { return 'property'; };
    const C = static function () { return 'constant'; };
}
function withDefault($g = static function () { return 'default'; }) { return $g(); }

$plain = [
    'switch' => 'switch ($i % 3) { case 0: $a = 1; break; case 1: $a = 2; break; default: $a = 3; }',
    'match'  => '$a = match ($i % 3) { 0 => "x", 1, 2 => "y", default => "z" };',
    'nested' => '$a = match (true) { $i > 5 => match ($i % 2) { 0 => "e", 1 => "o" }, default => "s" };',
];
$closures = [
    'in a catch'   => 'try { throw new Exception; } catch (Exception $e) { $f = function () { return 1; }; }',
    'in a finally' => 'try { } finally { $f = function () { return 1; }; }',
    'in a case'    => 'switch (1) { case 1: $f = function () { return 1; }; }',
    'as a case'    => 'switch ($f = fn () => 1) { default: }',
    'in an arm'    => '$f = match (1) { 1 => function () { return 1; } };',
    'as a condition' => '$f = match (true) { (bool) ($g = fn () => 1) => $g };',
];
function perRound($code) {
    for ($i = 0; $i < 200; $i++) { eval($code); }
    $m0 = memory_get_usage();
    for ($i = 0; $i < 3000; $i++) { eval($code); }
    return (memory_get_usage() - $m0) / 3000;
}
foreach ($plain as $name => $code) {
    $per = perRound($code);
    echo $name, ': ', $per < 16 ? 'bounded' : "grew $per per round", "\n";
}
foreach ($closures as $name => $code) {
    $per = perRound($code);
    echo "closure $name: ", $per < 400 ? 'bounded' : "grew $per per closure", "\n";
}

/* the declarations live code holds are still there after all those units */
function deeper($d) { if ($d > 0) { return deeper($d - 1); } eval('$x = match (1) { 1 => fn () => 1 }; try { throw new Exception; } catch (Exception $e) {}'); return $d; }
for ($d = 0; $d < 12; $d++) { deeper($d); }
echo armClosure(1)(), ' / ', armClosure(2)(), ' / ', caseClosure(1)(), ' / ', caseClosure(5)(), "\n";
echo ((new WithClosures)->f)(), ' / ', (WithClosures::C)(), ' / ', withDefault(), "\n";
$kept = eval('return match (2) { 1 => fn () => "no", 2 => fn () => "kept from an arm" };');
for ($i = 0; $i < 100; $i++) { eval('$t = match ($i) { default => fn () => $i };'); }
echo $kept(), "\n";
--EXPECT--
switch: bounded
match: bounded
nested: bounded
closure in a catch: bounded
closure in a finally: bounded
closure in a case: bounded
closure as a case: bounded
closure in an arm: bounded
closure as a condition: bounded
arm one / arm other / case one / case other
property / constant / default
kept from an arm

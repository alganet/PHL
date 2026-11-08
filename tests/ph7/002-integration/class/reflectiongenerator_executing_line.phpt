--TEST--
ReflectionGenerator reports the executing line and file, refuses a closed generator php's way, and reflects a closure body from its Closure
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php

function gen($a = 1) {
    $x = 1;
    yield 1;

    yield 2;
    return 3;
}
function plain() {
    yield 9;
}
$g = gen();
$r = new ReflectionGenerator($g);
var_dump($r->getExecutingLine(), $r->getExecutingFile() === __FILE__);
$g->current();
var_dump($r->getExecutingLine());
$g->next();
var_dump($r->getExecutingLine());
$p = plain();
var_dump((new ReflectionGenerator($p))->getExecutingLine());
$c = (function () {
    yield 1;
})();
var_dump((new ReflectionGenerator($c))->getExecutingLine());
$c->current();
var_dump((new ReflectionGenerator($c))->getExecutingLine());
$g->next(); $g->next();
try { $r->getExecutingLine(); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { $r->getExecutingFile(); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { $r->getTrace(); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { echo $r->getFunction()->getName(), "\n"; } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { $r->getThis(); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { $r->getExecutingGenerator(); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { new ReflectionGenerator($g); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }

function inner2() { yield 1;
    yield 2; }
function outer2() {
    $x = 0;
    yield from inner2();
    for ($i = 0; $i < 2; $i++) {
        yield $i;
    }
}
class K2 { function m() { yield 5; } }
$g = outer2();
$r = new ReflectionGenerator($g);
foreach ($g as $v) { echo $v, ' ', $r->getExecutingLine(), ' ', $r->getExecutingGenerator() === $g ? 'self' : 'other', "\n"; }
$m = (new K2)->m();
$m->current();
var_dump((new ReflectionGenerator($m))->getExecutingLine(), get_class((new ReflectionGenerator($m))->getThis()));
$s = (function () { $x = yield 1; echo "got $x\n"; yield 2; })();
$s->current(); $s->send('a');
var_dump((new ReflectionGenerator($s))->getExecutingLine());
$cg = (function () { yield 1; })();
foreach ($cg as $_);
echo (new ReflectionGenerator($cg))->getFunction()->getName() === (new ReflectionFunction(function () {}))->getName() ? "" : "", "closure fn: ", (new ReflectionGenerator($cg))->getFunction() instanceof ReflectionFunction ? "ReflectionFunction" : "?", "\n";
--EXPECT--
int(3)
bool(true)
int(5)
int(7)
int(10)
int(22)
int(23)
ReflectionException: Cannot fetch information from a closed Generator
ReflectionException: Cannot fetch information from a closed Generator
ReflectionException: Cannot fetch information from a closed Generator
gen
ReflectionException: Cannot fetch information from a closed Generator
ReflectionException: Cannot fetch information from a closed Generator
1 41 other
2 41 other
0 43 self
1 43 self
int(46)
string(2) "K2"
got a
int(53)
closure fn: ReflectionFunction

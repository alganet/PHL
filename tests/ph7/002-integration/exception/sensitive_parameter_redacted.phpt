--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An argument bound to a #[\SensitiveParameter] parameter is boxed in every backtrace
--INI--
zend.exception_ignore_args=0
--FILE--
<?php
function show(array $args) {
    $out = [];
    foreach ($args as $k => $a) {
        $out[] = (is_string($k) ? "$k: " : '') . ($a instanceof SensitiveParameterValue ? 'SPV(' . var_export($a->getValue(), true) . ')' : var_export($a, true));
    }
    echo implode(', ', $out), "\n";
}
function plain($a, #[\SensitiveParameter] $b, ...$c) { throw new Exception; }
function typed(#[SensitiveParameter] int $x, int $y) {}
function tail($a, #[SensitiveParameter] ...$v) { show(debug_backtrace()[0]['args']); }
function &byRef(#[SensitiveParameter] &$r) { show(debug_backtrace()[0]['args']); $r = 'changed'; return $r; }
class K {
    function m(#[SensitiveParameter] string $pw) { throw new LogicException; }
    static function s(#[\SensitiveParameter] $k) { show(debug_backtrace()[0]['args']); }
}
try { plain(1, "secret", 3); } catch (Exception $e) { show($e->getTrace()[0]['args']); }
try { typed("pw", "y"); } catch (TypeError $e) { show($e->getTrace()[0]['args']); }
tail(1, 2, 3, k: 4);
$v = 'orig'; byRef($v); var_dump($v);
try { (new K)->m("hunter2"); } catch (LogicException $e) { show($e->getTrace()[0]['args']); echo $e->getTraceAsString(), "\n"; }
K::s([1]);
$f = function (#[SensitiveParameter] $p) { throw new Exception; };
try { $f("p"); } catch (Exception $e) { show($e->getTrace()[0]['args']); }
try { array_map(fn(#[SensitiveParameter] $q) => throw new Exception, ["q"]); } catch (Exception $e) { show($e->getTrace()[0]['args']); }
--EXPECTF--
1, SPV('secret'), 3
SPV('pw'), 'y'
1, SPV(2), SPV(3), k: SPV(4)
SPV('orig')
string(7) "changed"
SPV('hunter2')
#0 %s(21): K->m(Object(SensitiveParameterValue))
#1 {main}
SPV(array (
  0 => 1,
))
SPV('p')
SPV('q')

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An optional parameter ahead of a required one is deprecated and loses its default
--DESCRIPTION--
php compiles every parameter ahead of the last required one as required: its
default is dropped -- it cannot be omitted, not even by naming the parameters
after it, and Reflection reports no default -- and each such default is an
E_DEPRECATED at compile time, naming the function as php does (a closure by
its `{closure:...}` name, a method with its class). A variadic is never the
required parameter the rule looks for.
--INI--
error_reporting=-1
display_errors=1
log_errors=0
--FILE--
<?php
function obrF($x = 1, $y) { return func_get_args(); }
function obrM($a = 1, $b = 2, $c) {}
function obrN(mixed $x = null, $y) {}
function obrV($x = 1, ...$r) {}
class ObrC { function meth($p = [], $q) {} }
class ObrP { function __construct(public $a = 1, public $b) {} }
$fn = function ($x = 1, $y) {};
try { obrF(); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
try { obrF(y: 2); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
try { new ObrP(b: 2); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
$r = new ReflectionFunction('obrF');
var_dump($r->getNumberOfRequiredParameters(), $r->getParameters()[0]->isOptional(),
    $r->getParameters()[0]->isDefaultValueAvailable());
echo $r->getParameters()[0], "\n";
echo (new ReflectionFunction('obrV'))->getParameters()[0], "\n";
var_dump(obrF(5, 6));
?>
--EXPECTF--

Deprecated: obrF(): Optional parameter $x declared before required parameter $y is implicitly treated as a required parameter in %s on line 2

Deprecated: obrM(): Optional parameter $a declared before required parameter $c is implicitly treated as a required parameter in %s on line 3

Deprecated: obrM(): Optional parameter $b declared before required parameter $c is implicitly treated as a required parameter in %s on line 3

Deprecated: obrN(): Optional parameter $x declared before required parameter $y is implicitly treated as a required parameter in %s on line 4

Deprecated: ObrC::meth(): Optional parameter $p declared before required parameter $q is implicitly treated as a required parameter in %s on line 6

Deprecated: ObrP::__construct(): Optional parameter $a declared before required parameter $b is implicitly treated as a required parameter in %s on line 7

Deprecated: {closure:%A on line 8
ArgumentCountError: Too few arguments to function obrF(), 0 passed in %s on line 9 and exactly 2 expected
ArgumentCountError: obrF(): Argument #1 ($x) not passed
ArgumentCountError: ObrP::__construct(): Argument #1 ($a) not passed
int(2)
bool(false)
bool(false)
Parameter #0 [ <required> $x ]
Parameter #0 [ <optional> $x = 1 ]
array(2) {
  [0]=>
  int(5)
  [1]=>
  int(6)
}

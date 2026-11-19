--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DOMXPath refuses an unconstructed document or context node with "Couldn't fetch"
--DESCRIPTION--
DOMXPath's constructor and its query() and evaluate() ask php's DOM_GET_OBJ
of their node arguments: a document or a context node with nothing behind
it refuses the call by its own class name. An unconstructed DOMXPath
receiver answers "Invalid XPath Context" first, its document property an
Invalid State Error.
--FILE--
<?php
$ud = (new ReflectionClass('DOMDocument'))->newInstanceWithoutConstructor();
$ue = (new ReflectionClass('DOMElement'))->newInstanceWithoutConstructor();
$d = new DOMDocument; $d->loadXML('<r><a/></r>');
$x = new DOMXPath($d);
$calls = [
  'new DOMXPath(u)' => fn() => new DOMXPath($ud),
  'query(ctx u)' => fn() => $x->query('a', $ue),
  'evaluate(ctx u)' => fn() => $x->evaluate('a', $ue),
  'registerNamespace on ok' => fn() => $x->registerNamespace('p', 'urn:p'),
];
foreach ($calls as $n => $f) {
  try { $r = $f(); echo "$n: ", is_object($r) ? get_class($r) : var_export($r, true), "\n"; }
  catch (Throwable $e) { echo "$n: ", get_class($e), ": ", $e->getMessage(), "\n"; }
}

echo "-- an unconstructed DOMXPath\n";
class Demo extends DOMXPath { public function __construct() {} }
$x = new Demo;
$ue = (new ReflectionClass('DOMElement'))->newInstanceWithoutConstructor();
$d = new DOMDocument; $d->loadXML('<r/>');
foreach ([
  'query' => fn() => $x->query('r'),
  'evaluate' => fn() => $x->evaluate('r'),
  'registerNamespace' => fn() => $x->registerNamespace('p','u'),
  'registerPhpFunctions' => fn() => $x->registerPhpFunctions(),
  'query(ctx u) uninit-recv' => fn() => $x->query('r', $ue),
  'document' => fn() => $x->document,
] as $n => $f) {
  try { $r = $f(); echo "$n: ", is_object($r) ? get_class($r) : var_export($r, true), "\n"; }
  catch (Throwable $e) { echo "$n: ", get_class($e), ": ", $e->getMessage(), "\n"; }
}

--EXPECT--
new DOMXPath(u): Error: Couldn't fetch DOMDocument
query(ctx u): Error: Couldn't fetch DOMElement
evaluate(ctx u): Error: Couldn't fetch DOMElement
registerNamespace on ok: true
-- an unconstructed DOMXPath
query: Error: Invalid XPath Context
evaluate: Error: Invalid XPath Context
registerNamespace: Error: Invalid XPath Context
registerPhpFunctions: NULL
query(ctx u) uninit-recv: Error: Invalid XPath Context
document: DOMException: Invalid State Error

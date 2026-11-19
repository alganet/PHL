--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A DOM object with no node dumps what php reads without one, then raises the refusals
--FILE--
<?php
function chain($e) { $n = 0; for (; $e; $e = $e->getPrevious()) { $n++; $last = get_class($e) . '(' . $e->getCode() . '): ' . $e->getMessage(); } return "$n thrown, oldest $last"; }
$n = (new ReflectionClass('DOMNode'))->newInstanceWithoutConstructor();
$a = (new ReflectionClass('DOMAttr'))->newInstanceWithoutConstructor();
$d = (new ReflectionClass('DOMDocument'))->newInstanceWithoutConstructor();
echo "-- the dump prints, then the refusals surface, chained\n";
try { var_dump($n); } catch (Throwable $e) { echo chain($e), "\n"; }
echo "-- rows php reads without a node stay\n";
try { var_dump($a); } catch (Throwable $e) { echo chain($e), "\n"; }
try { print_r($d); echo "\n"; } catch (Throwable $e) { echo chain($e), "\n"; }
echo "-- two objects in one call chain across both\n";
try { var_dump($n, $a); } catch (Throwable $e) { echo chain($e), "\n"; }
echo "-- nested: the whole dump comes out first\n";
try { var_dump(['before', $a, 'after']); } catch (Throwable $e) { echo chain($e), "\n"; }
echo "-- print_r returning\n";
try { $s = print_r($a, true); echo "unreached\n"; } catch (Throwable $e) { echo chain($e), "\n"; }
echo "-- a DOMXPath whose constructor never ran\n";
class X extends DOMXPath { public function __construct() {} }
try { print_r(new X); echo "\n"; } catch (Throwable $e) { echo chain($e), "\n"; }
echo "-- direct reads\n";
foreach ([[$a, 'specified'], [$a, 'schemaTypeInfo'], [$a, 'name'], [$d, 'formatOutput'], [$d, 'preserveWhiteSpace'], [$d, 'doctype']] as [$o, $p]) {
  try { echo get_class($o), "::$p ", var_export($o->$p, true), "\n"; } catch (Throwable $e) { echo get_class($o), "::$p ", get_class($e), ": ", $e->getMessage(), "\n"; }
}
echo "-- a directive written to no document goes nowhere\n";
$d->formatOutput = true;
var_dump($d->formatOutput);
try { $d->formatOutput = []; } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
var_dump(isset($a->specified));
try { var_dump(isset($a->name)); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
--EXPECT--
-- the dump prints, then the refusals surface, chained
object(DOMNode)#2 (0) {
}
18 thrown, oldest DOMException(11): Invalid State Error
-- rows php reads without a node stay
object(DOMAttr)#3 (2) {
  ["specified"]=>
  bool(true)
  ["schemaTypeInfo"]=>
  NULL
}
21 thrown, oldest DOMException(11): Invalid State Error
DOMDocument Object
(
    [implementation] => (object value omitted)
    [strictErrorChecking] => 1
    [config] => 
    [formatOutput] => 
    [validateOnParse] => 
    [resolveExternals] => 
    [preserveWhiteSpace] => 1
    [recover] => 
    [substituteEntities] => 
)
31 thrown, oldest DOMException(11): Invalid State Error
-- two objects in one call chain across both
object(DOMNode)#2 (0) {
}
object(DOMAttr)#3 (2) {
  ["specified"]=>
  bool(true)
  ["schemaTypeInfo"]=>
  NULL
}
39 thrown, oldest DOMException(11): Invalid State Error
-- nested: the whole dump comes out first
array(3) {
  [0]=>
  string(6) "before"
  [1]=>
  object(DOMAttr)#3 (2) {
    ["specified"]=>
    bool(true)
    ["schemaTypeInfo"]=>
    NULL
  }
  [2]=>
  string(5) "after"
}
21 thrown, oldest DOMException(11): Invalid State Error
-- print_r returning
21 thrown, oldest DOMException(11): Invalid State Error
-- a DOMXPath whose constructor never ran
X Object
(
    [registerNodeNamespaces] => 1
)
1 thrown, oldest DOMException(11): Invalid State Error
-- direct reads
DOMAttr::specified true
DOMAttr::schemaTypeInfo NULL
DOMAttr::name DOMAttr::name DOMException: Invalid State Error
DOMDocument::formatOutput false
DOMDocument::preserveWhiteSpace true
DOMDocument::doctype DOMDocument::doctype DOMException: Invalid State Error
-- a directive written to no document goes nowhere
bool(false)
TypeError: Cannot assign array to property DOMDocument::$formatOutput of type bool
bool(true)
DOMException: Invalid State Error

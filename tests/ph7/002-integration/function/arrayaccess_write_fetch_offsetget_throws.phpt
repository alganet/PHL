--TEST--
A write fetch whose offsetGet() throws stops there, and an op= raises php's Error over the throw
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=-1
--FILE--
<?php
class AA implements ArrayAccess {
    function offsetExists($o): bool { return false; }
    function offsetGet($o): mixed { throw new RuntimeException("get $o"); }
    function offsetSet($o, $v): void { echo "set\n"; }
    function offsetUnset($o): void {}
}
function show(string $code, Throwable $e) {
    echo "$code: ", get_class($e), ": ", $e->getMessage();
    if ($p = $e->getPrevious()) echo " (previous ", get_class($p), ": ", $p->getMessage(), ")";
    echo "\n";
}
$a = new AA;
$f = new SplFixedArray(1);
foreach (['$a[1] .= "x"', '$a[1] += 1', '$a[1] **= 2', '$a[1]++', '--$a[1]', '$a[1][] = 1', '$a[1]["k"] = 1', '$a[1] ??= 3',
          '$f[5] .= "x"', '$f[5]++', '$f[5][] = 1'] as $code) {
    try { eval($code . ';'); echo "$code: no throw\n"; }
    catch (Throwable $e) { show($code, $e); }
}
--EXPECT--
$a[1] .= "x": Error: Cannot use object of type AA as array (previous RuntimeException: get 1)
$a[1] += 1: Error: Cannot use object of type AA as array (previous RuntimeException: get 1)
$a[1] **= 2: Error: Cannot use object of type AA as array (previous RuntimeException: get 1)
$a[1]++: RuntimeException: get 1
--$a[1]: RuntimeException: get 1
$a[1][] = 1: RuntimeException: get 1
$a[1]["k"] = 1: RuntimeException: get 1
set
$a[1] ??= 3: no throw
$f[5] .= "x": Error: Cannot use object of type SplFixedArray as array (previous OutOfBoundsException: Index invalid or out of range)
$f[5]++: OutOfBoundsException: Index invalid or out of range
$f[5][] = 1: OutOfBoundsException: Index invalid or out of range

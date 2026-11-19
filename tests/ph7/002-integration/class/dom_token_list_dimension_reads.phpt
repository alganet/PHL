--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\TokenList answers a subscript, isset() and empty() by index, refusing other offset types
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
$d = Dom\XMLDocument::createFromString('<r class="A B C 0"/>'); $l = $d->documentElement->classList;
$r = fopen('php://memory', 'r');
foreach ([0, 2, 3, 4, -1, "1", "01", " 1", "1x", "x", "", 1.0, INF, 1e30, true, false, null, [], new stdClass, PHP_INT_MAX] as $k) {
  $s = is_object($k) ? 'object' : var_export($k, true);
  try { $v = $l[$k]; $a = var_export($v, true); } catch (Throwable $e) { $a = get_class($e) . ': ' . $e->getMessage(); }
  try { $b = var_export(isset($l[$k]), true); } catch (Throwable $e) { $b = get_class($e) . ': ' . $e->getMessage(); }
  try { $c = var_export(empty($l[$k]), true); } catch (Throwable $e) { $c = get_class($e) . ': ' . $e->getMessage(); }
  echo str_pad($s, 22), " read=$a isset=$b empty=$c\n";
}
foreach ([0, 3, 9] as $k) { echo "?? $k: ", var_export($l[$k] ?? 'dflt', true), "\n"; }
echo "resource: ", var_export($l[$r], true), "\n";
foreach (['write' => fn() => $l[0] = 'x', 'append' => fn() => $l[] = 'x', 'unset' => function() use ($l) { unset($l[0]); }, 'nested append' => function() use ($l) { $l[][0] = 1; }, 'compound' => function() use ($l) { $l[0] .= 'y'; }, 'char' => fn() => $l[0][0], 'isset nested' => fn() => isset($l[1][0])] as $label => $f) {
  try { $v = $f(); echo "$label: ", var_export($v, true), "\n"; } catch (Throwable $e) { echo "$label: ", get_class($e), ": ", $e->getMessage(), "\n"; }
}
echo $d->documentElement->getAttribute('class'), "\n";
--EXPECTF--
0                      read='A' isset=true empty=false
2                      read='C' isset=true empty=false
3                      read='0' isset=true empty=true
4                      read=NULL isset=false empty=true
-1                     read=NULL isset=false empty=true
'1'                    read='B' isset=true empty=false
'01'                   read=TypeError: Cannot access offset of type string on Dom\TokenList isset=TypeError: Cannot access offset of type string in isset or empty empty=TypeError: Cannot access offset of type string in isset or empty
' 1'                   read=TypeError: Cannot access offset of type string on Dom\TokenList isset=TypeError: Cannot access offset of type string in isset or empty empty=TypeError: Cannot access offset of type string in isset or empty
'1x'                   read=TypeError: Cannot access offset of type string on Dom\TokenList isset=TypeError: Cannot access offset of type string in isset or empty empty=TypeError: Cannot access offset of type string in isset or empty
'x'                    read=TypeError: Cannot access offset of type string on Dom\TokenList isset=TypeError: Cannot access offset of type string in isset or empty empty=TypeError: Cannot access offset of type string in isset or empty
''                     read=TypeError: Cannot access offset of type string on Dom\TokenList isset=TypeError: Cannot access offset of type string in isset or empty empty=TypeError: Cannot access offset of type string in isset or empty
1.0                    read='B' isset=true empty=false

Warning: The float INF is not representable as an int, cast occurred in %s on line 6

Warning: The float INF is not representable as an int, cast occurred in %s on line 7

Warning: The float INF is not representable as an int, cast occurred in %s on line 8
INF                    read='A' isset=true empty=false

Warning: The float 1.0E+30 is not representable as an int, cast occurred in %s on line 6

Warning: The float 1.0E+30 is not representable as an int, cast occurred in %s on line 7

Warning: The float 1.0E+30 is not representable as an int, cast occurred in %s on line 8
1.0E+30                read=NULL isset=false empty=true
true                   read='B' isset=true empty=false
false                  read='A' isset=true empty=false
NULL                   read=TypeError: Cannot access offset of type null on Dom\TokenList isset=TypeError: Cannot access offset of type null in isset or empty empty=TypeError: Cannot access offset of type null in isset or empty
array (
)              read=TypeError: Cannot access offset of type array on Dom\TokenList isset=TypeError: Cannot access offset of type array in isset or empty empty=TypeError: Cannot access offset of type array in isset or empty
object                 read=TypeError: Cannot access offset of type stdClass on Dom\TokenList isset=TypeError: Cannot access offset of type stdClass in isset or empty empty=TypeError: Cannot access offset of type stdClass in isset or empty
9223372036854775807    read=NULL isset=false empty=true
?? 0: 'A'
?? 3: '0'
?? 9: 'dflt'
resource: 
Warning: Resource ID#%d used as offset, casting to integer (%d) in %s on line 12
NULL
write: Error: Cannot use object of type Dom\TokenList as array
append: Error: Cannot use object of type Dom\TokenList as array
unset: Error: Cannot use object of type Dom\TokenList as array
nested append: Error: Cannot append to Dom\TokenList
compound: Error: Cannot use object of type Dom\TokenList as array
char: 'A'
isset nested: true
A B C 0

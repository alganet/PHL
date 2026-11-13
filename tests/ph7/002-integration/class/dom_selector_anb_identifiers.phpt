--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An+B takes only lexbor's identifier forms, and names what it refuses as lexbor does
--DESCRIPTION--
An An+B identifier -- or the unit of an An+B dimension -- is `n`, `n-` or `n-`
and digits (any case, an identifier's leading `-` its own); `nx`, `nn`, `n_`
and `2nx` are that whole token, refused, where the reader here took the `n`
and skipped the rest. A lone `-` is named `-`, and An+B that runs into the
function's `)` is lexbor's "Pseudo function can't be empty: nth-child()".
--FILE--
<?php
$d = Dom\HTMLDocument::createFromString('<ul><li>1</li><li>2</li><li>3</li></ul>', LIBXML_NOERROR);
foreach (['n-', '2n-', '2n+', '2n+ ', 'n+', '-n+', '+', '-', '+n', '+ n', '+2n', '+-n', 'n -', 'n - 1', 'n + -1', 'n+-1', '2n- -1', 'nx', '2nx', '2n-x', '-nx', 'oddx', 'odd x', 'n-1x', 'n-1 x', '+nx', 'n-1-', '2N-1', 'ODD-1', '-n-1', '-N-1', '2n- x', 'n x', 'n- x', 'n-', '2n-', 'n -1', 'n- -1', 'n-+1', '- n', '-n', '- 2', '+ 2', '3 n', 'n 2'] as $n) {
  try { $r = $d->querySelectorAll("li:nth-child($n)"); $t = []; foreach ($r as $e) $t[] = $e->textContent; echo "$n: ", implode(',', $t), "\n"; } catch (Throwable $e) { echo "$n: ", $e->getMessage(), "\n"; }
}
foreach (['n-', '2n+'] as $n) { try { $d->querySelectorAll("li:nth-child($n"); echo "$n EOF ok\n"; } catch (Throwable $e) { echo "$n EOF: ", $e->getMessage(), "\n"; } }
foreach (['nx', '-nx', 'oddx', 'n-x', 'N', '-N+1', 'ODD', 'Even', 'n-', 'n- 1', '-n-', '-n- 2', 'nn', 'n_', 'LI', 'li:NTH-CHILD(2)', 'odd-1', 'n--1'] as $n) {
  $s = str_contains($n, ':') || $n === 'LI' ? $n : "li:nth-child($n)";
  try { $r = $d->querySelectorAll($s); $t = []; foreach ($r as $e) $t[] = $e->textContent; echo "$s: ", implode(',', $t), "\n"; } catch (Throwable $e) { echo "$s: ", $e->getMessage(), "\n"; }
}
foreach (["n\\tof\\t.x", "n o\\66  .x"] as $n) { try { echo $n, ": ", count($d->querySelectorAll("li:nth-child($n)")), "\n"; } catch (Throwable $e) { echo $n, ": ", $e->getMessage(), "\n"; } }

--EXPECT--
n-: Invalid selector (Selectors. Pseudo function can't be empty: nth-child())
2n-: Invalid selector (Selectors. Pseudo function can't be empty: nth-child())
2n+: Invalid selector (Selectors. Pseudo function can't be empty: nth-child())
2n+ : Invalid selector (Selectors. Pseudo function can't be empty: nth-child())
n+: Invalid selector (Selectors. Pseudo function can't be empty: nth-child())
-n+: Invalid selector (Selectors. Pseudo function can't be empty: nth-child())
+: Invalid selector (Selectors. Pseudo function can't be empty: nth-child())
-: Invalid selector (Selectors. Unexpected token: -)
+n: 1,2,3
+ n: Invalid selector (Selectors. Unexpected token:  )
+2n: 2
+-n: Invalid selector (Selectors. Unexpected token: -n)
n -: Invalid selector (Selectors. Pseudo function can't be empty: nth-child())
n - 1: 1,2,3
n + -1: Invalid selector (Selectors. Unexpected token: -1)
n+-1: Invalid selector (Selectors. Unexpected token: -1)
2n- -1: Invalid selector (Selectors. Unexpected token: -1)
nx: Invalid selector (Selectors. Unexpected token: nx)
2nx: Invalid selector (Selectors. Unexpected token: 2nx)
2n-x: Invalid selector (Selectors. Unexpected token: 2n-x)
-nx: Invalid selector (Selectors. Unexpected token: -nx)
oddx: Invalid selector (Selectors. Unexpected token: oddx)
odd x: 1,3
n-1x: Invalid selector (Selectors. Unexpected token: n-1x)
n-1 x: 1,2,3
+nx: Invalid selector (Selectors. Unexpected token: nx)
n-1-: Invalid selector (Selectors. Unexpected token: n-1-)
2N-1: 1,3
ODD-1: Invalid selector (Selectors. Unexpected token: ODD-1)
-n-1: 
-N-1: 
2n- x: Invalid selector (Selectors. Unexpected token: x)
n x: 1,2,3
n- x: Invalid selector (Selectors. Unexpected token: x)
n-: Invalid selector (Selectors. Pseudo function can't be empty: nth-child())
2n-: Invalid selector (Selectors. Pseudo function can't be empty: nth-child())
n -1: 1,2,3
n- -1: Invalid selector (Selectors. Unexpected token: -1)
n-+1: Invalid selector (Selectors. Unexpected token: 1)
- n: Invalid selector (Selectors. Unexpected token: -)
-n: 
- 2: Invalid selector (Selectors. Unexpected token: -)
+ 2: Invalid selector (Selectors. Unexpected token:  )
3 n: 3
n 2: 1,2,3
n- EOF: Invalid selector (Selectors. End Of File in pseudo function)
2n+ EOF: Invalid selector (Selectors. End Of File in pseudo function)
li:nth-child(nx): Invalid selector (Selectors. Unexpected token: nx)
li:nth-child(-nx): Invalid selector (Selectors. Unexpected token: -nx)
li:nth-child(oddx): Invalid selector (Selectors. Unexpected token: oddx)
li:nth-child(n-x): Invalid selector (Selectors. Unexpected token: n-x)
li:nth-child(N): 1,2,3
li:nth-child(-N+1): 1
li:nth-child(ODD): 1,3
li:nth-child(Even): 2
li:nth-child(n-): Invalid selector (Selectors. Pseudo function can't be empty: nth-child())
li:nth-child(n- 1): 1,2,3
li:nth-child(-n-): Invalid selector (Selectors. Pseudo function can't be empty: nth-child())
li:nth-child(-n- 2): 
li:nth-child(nn): Invalid selector (Selectors. Unexpected token: nn)
li:nth-child(n_): Invalid selector (Selectors. Unexpected token: n_)
LI: 1,2,3
li:NTH-CHILD(2): 2
li:nth-child(odd-1): Invalid selector (Selectors. Unexpected token: odd-1)
li:nth-child(n--1): Invalid selector (Selectors. Unexpected token: n--1)
n\tof\t.x: n\tof\t.x: Invalid selector (Selectors. Unexpected token: ntoft)
n o\66  .x: 0

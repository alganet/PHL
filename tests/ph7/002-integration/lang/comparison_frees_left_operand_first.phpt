--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comparison frees its left operand before its right one
--DESCRIPTION--
php frees an instruction's operands first to last, which is the order two
temporaries' destructors run (and their handles go back). `>` and `>=` are
php's `<` and `<=` with the operands swapped, so they free the right one
first; `xor` and `and` do too.
--FILE--
<?php
class D { function __construct(public $n) {} function __destruct() { echo "d{$this->n} "; } function __toString(): string { return "s"; } }
$ops = ['==', '!=', '===', '!==', '<', '>', '<=', '>=', '<=>', '.', '&&', '||', 'xor', '??', '?:', 'and', 'or'];
foreach ($ops as $op) {
    echo str_pad($op, 4), ": ";
    if ($op === '?:') { eval('$r = new D(1) ?: new D(2);'); }
    else { eval('$r = new D(1) ' . $op . ' new D(2);'); }
    unset($r); echo "\n";
}
echo "arr : "; $r = [new D(1), new D(2)]; unset($r); echo "\n";
echo "inst: "; $r = new D(1) instanceof D; echo "\n";
echo "str : "; $r = "a" . new D(1) . new D(2); echo "\n";
echo "list: "; [$a, $b] = [new D(1), new D(2)]; unset($a, $b); echo "\n";
echo "tern: "; $r = true ? new D(1) : new D(2); unset($r); echo "\n";

--EXPECT--
==  : d1 d2 
!=  : d1 d2 
=== : d1 d2 
!== : d1 d2 
<   : d1 d2 
>   : d2 d1 
<=  : d1 d2 
>=  : d2 d1 
<=> : d1 d2 
.   : d1 d2 
&&  : d1 d2 
||  : d1 
xor : d2 d1 
??  : d1 
?:  : d1 
and : d2 d1 
or  : d1 
arr : d1 d2 
inst: d1 
str : d1 d2 
list: d1 d2 
tern: d1 

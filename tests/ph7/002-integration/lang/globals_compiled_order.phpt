--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
$GLOBALS lists the main script's variables in their compiled order
--DESCRIPTION--
php attaches every compiled variable of the main script to the global symbol
table before the first statement runs, so $GLOBALS and a top-level
get_defined_vars() list each one at its compiled place (a loop body ahead of
its condition, a foreach value ahead of its key) however late it is assigned,
and ahead of every name made at run time. This engine listed the globals in
the order they were assigned.
--FILE--
<?php
/* php attaches every compiled variable of the main script to the global symbol
 * table before the script runs, so $GLOBALS (and get_defined_vars() here) lists
 * one where the compiler first met it -- a loop's body before its condition, a
 * foreach value before its key -- however late it is assigned, ahead of every
 * name created at run time: a dynamic one, an include's, one written through
 * $GLOBALS or a `global` statement. */
function show($t) {
    echo str_pad($t, 10), implode(',', array_filter(array_keys($GLOBALS),
        fn($k) => $k[0] !== '_' && $k !== 'argv' && $k !== 'argc')), "\n";
}
$b = 1;
show('start');
$dyn = 'made';
$$dyn = 1;
show('dynamic');
$a = 2;
show('late');
for ($i = 0; ($w = $i) < 1; $i++) { $body = 1; }
show('for');
unset($dyn);
$dyn = 'again';
show('reset');
function g() { global $fromfn; $fromfn = 1; }
g();
$GLOBALS['viaglobals'] = 1;
$GLOBALS['list'][] = 'x';
show('runtime');
foreach (['k' => 'v'] as $k => $v) {}
$list[] = 'y';
show('foreach');
var_dump(array_keys(get_defined_vars()) === array_keys($GLOBALS), $list);
?>
--EXPECT--
start     b
dynamic   b,dyn,made
late      b,dyn,a,made
for       b,dyn,a,i,body,w,made
reset     b,dyn,a,i,body,w,made
runtime   b,dyn,a,i,body,w,list,made,fromfn,viaglobals
foreach   b,dyn,a,i,body,w,v,k,list,made,fromfn,viaglobals
bool(true)
array(2) {
  [0]=>
  string(1) "x"
  [1]=>
  string(1) "y"
}

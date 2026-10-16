--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A condition reading an undefined variable warns and leaves it undefined
--DESCRIPTION--
The condition of if, elseif, while, do-while and for, and the subject and case
values of switch, compiled their variables in the creating mode an assignment
target uses: `if ($x)` on an undefined $x said nothing and left $x defined as
null, so get_defined_vars() and $GLOBALS listed it. php reads it, warns, and
leaves it undefined. What the condition writes -- an assignment, an increment,
`??=`, a by-reference argument -- still defines its variable.
--FILE--
<?php
/* A condition READS its variable: php warns `Undefined variable` and leaves it
 * undefined, so get_defined_vars() does not list it. An assignment, an increment
 * or a by-reference argument inside the condition still writes as it would
 * anywhere else. */
set_error_handler(function ($no, $msg, $file, $line) {
    echo "  warning: $msg (line $line)\n";
    return true;
});
function conds() {
    if ($a) {} elseif ($b) {}
    while ($c) {}
    do {} while ($d);
    for (; $e; ) {}
    switch ($f) { case $g: break; }
    if (!$h) {}
    return array_keys(get_defined_vars());
}
function writes() {
    if ($x = 5) {}
    if ($q[] = 1) {}
    if ($i++) {}
    if ($m['k'] ??= 3) {}
    switch ($s = 3) { case $t = 3: $hit = 1; }
    if (preg_match('/a/', 'a', $mm)) {}
    if (isset($u) || empty($w)) {}
    $arr = [];
    if ($arr['nokey'] ?? 0) {}
    return array_keys(get_defined_vars());
}
echo "conds:\n";
$r = conds();
echo "  defined: ", implode(',', $r), "\n";
echo "writes:\n";
$r = writes();
echo "  defined: ", implode(',', $r), "\n";
if ($top) {}
var_dump(array_key_exists('top', $GLOBALS));
?>
--EXPECT--
conds:
  warning: Undefined variable $a (line 11)
  warning: Undefined variable $b (line 11)
  warning: Undefined variable $c (line 12)
  warning: Undefined variable $d (line 13)
  warning: Undefined variable $e (line 14)
  warning: Undefined variable $f (line 15)
  warning: Undefined variable $g (line 15)
  warning: Undefined variable $h (line 16)
  defined: 
writes:
  warning: Undefined variable $i (line 22)
  defined: x,q,i,m,s,t,hit,mm,arr
  warning: Undefined variable $top (line 37)
bool(false)

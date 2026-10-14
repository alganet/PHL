--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A diagnostic raised by an expression interpolated into a multi-line string names the expression's own line
--DESCRIPTION--
php reports an interpolated `$x`, `$x[k]`, `$x->p` or `{$...}` on the line it is
written on, inside a double-quoted string or a heredoc that spans lines. Here
every one of them reported the line the string (or the heredoc's `<<<`) began.
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
echo <<<X
a
{$b}
$c
  {$d[0]}
$e[1] $f->g
X;
echo "x
{$h}
$i";
echo "$j[k]
$l";
echo <<<"Y"
1
2 {$m}
Y;
echo "{$n
}";
$o = new stdClass;
echo "{$o->p}
", "\n";
?>
--EXPECTF--

Warning: Undefined variable $b in %s on line 4

Warning: Undefined variable $c in %s on line 5

Warning: Undefined variable $d in %s on line 6

Warning: Trying to access array offset on null in %s on line 6

Warning: Undefined variable $e in %s on line 7

Warning: Trying to access array offset on null in %s on line 7

Warning: Undefined variable $f in %s on line 7

Warning: Attempt to read property "g" on null in %s on line 7
a


  
 
Warning: Undefined variable $h in %s on line 10

Warning: Undefined variable $i in %s on line 11
x


Warning: Undefined variable $j in %s on line 12

Warning: Trying to access array offset on null in %s on line 12

Warning: Undefined variable $l in %s on line 13


Warning: Undefined variable $m in %s on line 16
1
2 
Warning: Undefined variable $n in %s on line 18

Warning: Undefined property: stdClass::$p in %s on line 21



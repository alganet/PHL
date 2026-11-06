--TEST--
"Only variables should be passed by reference" names the line of the argument, not of the call
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function g(){ return [1]; }
function u(&$x){}
u(
  g()
);
array_pop(

  g()
);
u(g());
$o = new stdClass;
reset(
  g()
);
u(
  new ArrayObject([])
);
array_push(
  g(), 1
);
function two(&$a, &$b){}
two(g(),
 g());
$f = "u";
$f(
 g());
?>
--EXPECTF--

Notice: Only variables should be passed by reference in %s on line 5

Notice: Only variables should be passed by reference in %s on line 9

Notice: Only variables should be passed by reference in %s on line 11

Notice: Only variables should be passed by reference in %s on line 14

Notice: Only variables should be passed by reference in %s on line 17

Notice: Only variables should be passed by reference in %s on line 20

Notice: Only variables should be passed by reference in %s on line 23

Notice: Only variables should be passed by reference in %s on line 24

Notice: Only variables should be passed by reference in %s on line 27

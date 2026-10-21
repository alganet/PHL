--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An arrow function's undefined capture is counted in its export header
--FILE--
<?php
// An arrow function's capture of a name that is undefined when it is created is
// never bound, but it is still a declared capture: the export's header counts
// it and its list leaves it out.
$a = 1;
echo new ReflectionFunction(fn() => $a + $b);
echo new ReflectionFunction(fn() => $zz);
$x = 2;
$g = fn() => fn() => $x + $y;
echo new ReflectionFunction($g);
echo new ReflectionFunction($g());
var_dump((new ReflectionFunction(fn() => $a + $b))->getStaticVariables());
--EXPECTF--
Closure [ <user> function {closure:%s:6} ] {
  @@ %s 6 - 6

  - Bound Variables [2] {
      Variable #0 [ $a ]
  }
}
Closure [ <user> function {closure:%s:7} ] {
  @@ %s 7 - 7

  - Bound Variables [1] {
  }
}
Closure [ <user> function {closure:%s:9} ] {
  @@ %s 9 - 9

  - Bound Variables [2] {
      Variable #0 [ $x ]
  }
}
Closure [ <user> function {closure:{closure:%s:9}:9} ] {
  @@ %s 9 - 9

  - Bound Variables [2] {
      Variable #0 [ $x ]
  }
}
array(1) {
  ["a"]=>
  int(1)
}

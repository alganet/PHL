--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
var_dump and print_r of a WeakMap list its live entries
--DESCRIPTION--
php's WeakMap debug info is one ["key" => object, "value" => value] pair per
live entry, in insertion order. Its property table is empty, so the (array)
cast, get_object_vars(), var_export and json_encode show nothing. An entry
whose key died is gone; overwriting a key keeps its place, and an unset key
added again goes last.
--FILE--
<?php
$k1 = new stdClass; $k2 = new ArrayObject([1]);
$m = new WeakMap; $m[$k1] = 'one'; $m[$k2] = [1, 2];
var_dump($m);
print_r($m); echo "\n";
var_export($m); echo "\n";
var_dump((array) $m, get_object_vars($m), json_encode($m), count($m));
$e = new WeakMap; var_dump($e); print_r($e); echo "\n";
unset($k1); var_dump($m);
$m2 = new WeakMap; $m2[$m2] = $m2; var_dump($m2);
echo "-- order and self-reference\n";
$p = new stdClass; $q = new stdClass; $r = new stdClass;
$n = new WeakMap; $n[$p] = 1; $n[$q] = 2; $n[$p] = 3; $n[$r] = 4;
unset($n[$q]); $n[$q] = 5;
print_r($n); echo "\n";
echo print_r([$n], true);
$n[$r] = $n; var_dump($n);
var_dump(clone $n);
--EXPECT--
object(WeakMap)#3 (2) {
  [0]=>
  array(2) {
    ["key"]=>
    object(stdClass)#1 (0) {
    }
    ["value"]=>
    string(3) "one"
  }
  [1]=>
  array(2) {
    ["key"]=>
    object(ArrayObject)#2 (1) {
      ["storage":"ArrayObject":private]=>
      array(1) {
        [0]=>
        int(1)
      }
    }
    ["value"]=>
    array(2) {
      [0]=>
      int(1)
      [1]=>
      int(2)
    }
  }
}
WeakMap Object
(
    [0] => Array
        (
            [key] => stdClass Object
                (
                )

            [value] => one
        )

    [1] => Array
        (
            [key] => ArrayObject Object
                (
                    [storage:ArrayObject:private] => Array
                        (
                            [0] => 1
                        )

                )

            [value] => Array
                (
                    [0] => 1
                    [1] => 2
                )

        )

)

\WeakMap::__set_state(array(
))
array(0) {
}
array(0) {
}
string(2) "{}"
int(2)
object(WeakMap)#4 (0) {
}
WeakMap Object
(
)

object(WeakMap)#3 (1) {
  [0]=>
  array(2) {
    ["key"]=>
    object(ArrayObject)#2 (1) {
      ["storage":"ArrayObject":private]=>
      array(1) {
        [0]=>
        int(1)
      }
    }
    ["value"]=>
    array(2) {
      [0]=>
      int(1)
      [1]=>
      int(2)
    }
  }
}
object(WeakMap)#1 (1) {
  [0]=>
  array(2) {
    ["key"]=>
    *RECURSION*
    ["value"]=>
    *RECURSION*
  }
}
-- order and self-reference
WeakMap Object
(
    [0] => Array
        (
            [key] => stdClass Object
                (
                )

            [value] => 3
        )

    [1] => Array
        (
            [key] => stdClass Object
                (
                )

            [value] => 4
        )

    [2] => Array
        (
            [key] => stdClass Object
                (
                )

            [value] => 5
        )

)

Array
(
    [0] => WeakMap Object
        (
            [0] => Array
                (
                    [key] => stdClass Object
                        (
                        )

                    [value] => 3
                )

            [1] => Array
                (
                    [key] => stdClass Object
                        (
                        )

                    [value] => 4
                )

            [2] => Array
                (
                    [key] => stdClass Object
                        (
                        )

                    [value] => 5
                )

        )

)
object(WeakMap)#8 (3) {
  [0]=>
  array(2) {
    ["key"]=>
    object(stdClass)#5 (0) {
    }
    ["value"]=>
    int(3)
  }
  [1]=>
  array(2) {
    ["key"]=>
    object(stdClass)#7 (0) {
    }
    ["value"]=>
    *RECURSION*
  }
  [2]=>
  array(2) {
    ["key"]=>
    object(stdClass)#6 (0) {
    }
    ["value"]=>
    int(5)
  }
}
object(WeakMap)#9 (3) {
  [0]=>
  array(2) {
    ["key"]=>
    object(stdClass)#5 (0) {
    }
    ["value"]=>
    int(3)
  }
  [1]=>
  array(2) {
    ["key"]=>
    object(stdClass)#7 (0) {
    }
    ["value"]=>
    object(WeakMap)#8 (3) {
      [0]=>
      array(2) {
        ["key"]=>
        object(stdClass)#5 (0) {
        }
        ["value"]=>
        int(3)
      }
      [1]=>
      array(2) {
        ["key"]=>
        object(stdClass)#7 (0) {
        }
        ["value"]=>
        *RECURSION*
      }
      [2]=>
      array(2) {
        ["key"]=>
        object(stdClass)#6 (0) {
        }
        ["value"]=>
        int(5)
      }
    }
  }
  [2]=>
  array(2) {
    ["key"]=>
    object(stdClass)#6 (0) {
    }
    ["value"]=>
    int(5)
  }
}

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_map(null, ...) answers one array itself, and zips several keeping their references
--FILE--
<?php
$a = [1]; $a[] = &$a;
var_dump(array_map(null, $a, $a));
$b = ['x' => 1]; $b['self'] = &$b;
var_dump(array_map(null, $b));
var_dump(array_map(null, $b, [9, 8]));
$c = [1, 2]; $r = &$c[0];
var_dump(array_map(null, $c, $c));
var_dump(array_map(null, [1, 2, 3], ['a']));
var_dump(array_map(null, ['x' => 1, 'y' => 2], ['p' => 3]));
$c = [1, 2]; $r = &$c[1];
var_dump(array_map(null, [9], $c));
$m = ['k' => [1], 'j' => 2]; $q = array_map(null, $m); $q['k'][] = 5; var_dump($m, $q);
$z = []; var_dump(array_map(null, $z), array_map(null, [], []));
var_dump(array_map(fn($a, $b) => $a . $b, [1, 2], ['a', 'b']));
var_dump(array_map(null, [1, 2], [3]) === [[1, 3], [2, null]]);
--EXPECT--
array(2) {
  [0]=>
  array(2) {
    [0]=>
    int(1)
    [1]=>
    int(1)
  }
  [1]=>
  array(2) {
    [0]=>
    &array(2) {
      [0]=>
      int(1)
      [1]=>
      *RECURSION*
    }
    [1]=>
    &array(2) {
      [0]=>
      int(1)
      [1]=>
      *RECURSION*
    }
  }
}
array(2) {
  ["x"]=>
  int(1)
  ["self"]=>
  *RECURSION*
}
array(2) {
  [0]=>
  array(2) {
    [0]=>
    int(1)
    [1]=>
    int(9)
  }
  [1]=>
  array(2) {
    [0]=>
    &array(2) {
      ["x"]=>
      int(1)
      ["self"]=>
      *RECURSION*
    }
    [1]=>
    int(8)
  }
}
array(2) {
  [0]=>
  array(2) {
    [0]=>
    &int(1)
    [1]=>
    &int(1)
  }
  [1]=>
  array(2) {
    [0]=>
    int(2)
    [1]=>
    int(2)
  }
}
array(3) {
  [0]=>
  array(2) {
    [0]=>
    int(1)
    [1]=>
    string(1) "a"
  }
  [1]=>
  array(2) {
    [0]=>
    int(2)
    [1]=>
    NULL
  }
  [2]=>
  array(2) {
    [0]=>
    int(3)
    [1]=>
    NULL
  }
}
array(2) {
  [0]=>
  array(2) {
    [0]=>
    int(1)
    [1]=>
    int(3)
  }
  [1]=>
  array(2) {
    [0]=>
    int(2)
    [1]=>
    NULL
  }
}
array(2) {
  [0]=>
  array(2) {
    [0]=>
    int(9)
    [1]=>
    int(1)
  }
  [1]=>
  array(2) {
    [0]=>
    NULL
    [1]=>
    &int(2)
  }
}
array(2) {
  ["k"]=>
  array(1) {
    [0]=>
    int(1)
  }
  ["j"]=>
  int(2)
}
array(2) {
  ["k"]=>
  array(2) {
    [0]=>
    int(1)
    [1]=>
    int(5)
  }
  ["j"]=>
  int(2)
}
array(0) {
}
array(0) {
}
array(2) {
  [0]=>
  string(2) "1a"
  [1]=>
  string(2) "2b"
}
bool(true)

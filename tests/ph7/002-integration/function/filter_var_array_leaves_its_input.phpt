--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
filter_var_array() filters each element as a string without converting the caller's array
--FILE--
<?php
class Code {
    public function __construct(private string $v) {}
    public function __toString(): string { return $this->v; }
}
$shared = 42;
$input = ['n' => 7, 'f' => 2.5, 'b' => true, 'z' => null, 'o' => new Code('19'), 'r' => &$shared];

// Each element is filtered as a string, but the caller's array keeps its types.
var_dump(filter_var_array($input, [
    'n' => FILTER_VALIDATE_INT, 'f' => FILTER_VALIDATE_FLOAT, 'b' => FILTER_VALIDATE_BOOL,
    'z' => FILTER_DEFAULT, 'o' => FILTER_VALIDATE_INT, 'r' => FILTER_VALIDATE_INT,
]));
var_dump($input['n'], $input['f'], $input['b'], $input['z'], $input['o'] instanceof Code, $shared);

// The same with one filter for every element.
$plain = ['n' => 7, 'f' => 2.5, 'b' => true, 'o' => new Code('19')];
var_dump(filter_var_array($plain, FILTER_SANITIZE_NUMBER_INT));
var_dump($plain['n'], $plain['f'], $plain['b'], $plain['o'] instanceof Code);

// filter_var() itself never touched its argument.
$x = 3.25;
var_dump(filter_var($x, FILTER_VALIDATE_FLOAT), $x);
--EXPECT--
array(6) {
  ["n"]=>
  int(7)
  ["f"]=>
  float(2.5)
  ["b"]=>
  bool(true)
  ["z"]=>
  string(0) ""
  ["o"]=>
  int(19)
  ["r"]=>
  int(42)
}
int(7)
float(2.5)
bool(true)
NULL
bool(true)
int(42)
array(4) {
  ["n"]=>
  string(1) "7"
  ["f"]=>
  string(2) "25"
  ["b"]=>
  string(1) "1"
  ["o"]=>
  string(2) "19"
}
int(7)
float(2.5)
bool(true)
bool(true)
float(3.25)
float(3.25)

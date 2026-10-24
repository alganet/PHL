--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_splice() returns the removed elements with their string keys kept and their integer keys renumbered
--FILE--
<?php
/* The array array_splice() returns -- the removed elements -- keeps their
 * string keys and renumbers the integer ones from 0, as the spliced array
 * itself does. A reference among them stays a reference. */
$asA = ['x' => 1, 5 => 2, 'y' => 3, 9 => 4, 'z' => 5];
foreach ([[0, 2], [1, 3], [-2, null], [2, 0], [1, -1]] as [$asOff, $asLen]) {
    $asB = $asA;
    $asR = array_splice($asB, $asOff, $asLen, ['R']);
    echo json_encode([$asOff, $asLen, $asR, $asB]), "\n";
}
$asB = ['a' => 1, 'b' => 2];
$asR = array_splice($asB, 0, 1, ['q' => 'Q']);
echo json_encode([$asR, $asB]), "\n";
$asV = 7;
$asB = ['k' => &$asV, 3 => 'n'];
$asR = array_splice($asB, 0);
$asV = 8;
var_dump($asR);
?>
--EXPECT--
[0,2,{"x":1,"0":2},{"0":"R","y":3,"1":4,"z":5}]
[1,3,{"0":2,"y":3,"1":4},{"x":1,"0":"R","z":5}]
[-2,null,{"0":4,"z":5},{"x":1,"0":2,"y":3,"1":"R"}]
[2,0,[],{"x":1,"0":2,"1":"R","y":3,"2":4,"z":5}]
[1,-1,{"0":2,"y":3,"1":4},{"x":1,"0":"R","z":5}]
[{"a":1},{"0":"Q","b":2}]
array(2) {
  ["k"]=>
  &int(8)
  [0]=>
  string(1) "n"
}

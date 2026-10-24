--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_multisort() orders its rows with php's zend_sort, so rows over mixed types land where php's do
--FILE--
<?php
/* array_multisort() orders its rows with php's zend_sort -- the hybrid
 * insertion/quick sort every sort runs -- and breaks a full tie on the rows'
 * original positions. With a comparison that is not an ordering, as over mixed
 * types, the rows land where that sort puts them. */
set_error_handler(function ($no, $str) { echo "  ($str)\n"; return true; });
foreach ([[" ", 0, -0.0, true, null], [true, "1", PHP_INT_MAX, -0.0, "0x1"], ["a", "A", "b", "10", "9", 1, true],
          [3, NAN, 1, 2], ["x", 1, "1", "01", 1.0, "1e0"]] as $amRow) {
    $amA = $amRow;
    $amB = array_reverse($amRow);
    array_multisort($amA, $amB);
    echo json_encode([$amA, $amB], JSON_PARTIAL_OUTPUT_ON_ERROR | JSON_PRESERVE_ZERO_FRACTION), "\n";
    $amA = $amRow;
    array_multisort($amA, SORT_DESC, SORT_STRING);
    echo json_encode($amA, JSON_PARTIAL_OUTPUT_ON_ERROR | JSON_PRESERVE_ZERO_FRACTION), "\n";
}
$amA = [3, 1, 3, 1, 2];
$amB = ['c', 'a', 'b', 'a', 'z'];
$amC = [1, 2, 3, 4, 5];
array_multisort($amA, SORT_DESC, $amB, SORT_ASC, $amC);
echo json_encode([$amA, $amB, $amC]), "\n";
?>
--EXPECT--
[[" ",-0.0,0,null,true],[null,-0.0,true," ",0]]
[true,0,-0.0," ",null]
[[-0.0,"1",true,"0x1",9223372036854775807],["1",-0.0,"0x1",true,9223372036854775807]]
[9223372036854775807,true,"1","0x1",-0.0]
[[1,"9","10","A","a","b",true],["A","b","10",1,true,"9","a"]]
["b","a","A","9","10",1,true]
[[0,1,2,3],[1,0,3,2]]
  (unexpected NAN value was coerced to string)
  (unexpected NAN value was coerced to string)
[0,3,2,1]
[[1,"1","01",1.0,"1e0","x"],[1.0,"01","1",1,"x","1e0"]]
["x","1e0",1,"1",1.0,"01"]
[[3,3,2,1,1],["b","c","z","a","a"],[3,1,5,2,4]]

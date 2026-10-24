--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_unique() keeps php's two paths: a set of string forms for SORT_STRING, a sort and a walk of equal neighbours for every other flag
--FILE--
<?php
/* php's two paths. The default, SORT_STRING, keeps the first element of each
 * string form, rendering every element ONCE (one "Array to string conversion"
 * per array element). Every other flag sorts the elements with the unstable
 * comparison and walks the sorted run, dropping the later of two equal
 * neighbours -- so with a comparison that is not an ordering, as SORT_REGULAR
 * is over mixed types, which elements survive is the sort's decision. */
set_error_handler(function ($no, $str) { echo "  ($str)"; return true; });
$auRows = [
    [" 1", "A", -1, "b", true, "-1"],
    [1.5, [1], "b", "0x1", "A", [1]],
    ["10", "9", "1e1", 10, "a10", "a9"],
    [0, "a", "", null, false, "0"],
    ["B", "b", "a", "A", "b"],
];
foreach ($auRows as $auRow) {
    foreach ([SORT_STRING, SORT_REGULAR, SORT_NUMERIC, SORT_STRING | SORT_FLAG_CASE, SORT_NATURAL] as $auFlag) {
        echo $auFlag, ' ', json_encode(array_unique($auRow, $auFlag)), "\n";
    }
}
var_dump(array_unique([]), array_unique(['k' => 'v', 'v', 'k2' => 'v']));
?>
--EXPECT--
2 [" 1","A",-1,"b",true]
0 {"0":" 1","1":"A","2":-1,"3":"b","5":"-1"}
1 [" 1","A",-1]
10 [" 1","A",-1,"b",true]
6 [" 1","A",-1,"b"]
2   (Array to string conversion)  (Array to string conversion)[1.5,[1],"b","0x1","A"]
0 [1.5,[1],"b","0x1","A"]
1 [1.5,[1],"b"]
10   (Array to string conversion)  (Array to string conversion)  (Array to string conversion)  (Array to string conversion)  (Array to string conversion)  (Array to string conversion)  (Array to string conversion)  (Array to string conversion)  (Array to string conversion)  (Array to string conversion)  (Array to string conversion)[1.5,[1],"b","0x1","A"]
6   (Array to string conversion)  (Array to string conversion)  (Array to string conversion)  (Array to string conversion)  (Array to string conversion)  (Array to string conversion)  (Array to string conversion)  (Array to string conversion)  (Array to string conversion)  (Array to string conversion)  (Array to string conversion)[1.5,[1],"b","0x1","A"]
2 {"0":"10","1":"9","2":"1e1","4":"a10","5":"a9"}
0 {"0":"10","1":"9","4":"a10","5":"a9"}
1 {"0":"10","1":"9","4":"a10"}
10 {"0":"10","1":"9","2":"1e1","4":"a10","5":"a9"}
6 {"0":"10","1":"9","2":"1e1","4":"a10","5":"a9"}
2 [0,"a",""]
0 [0,"a",""]
1 [0]
10 [0,"a",""]
6 [0,"a",""]
2 ["B","b","a","A"]
0 ["B","b","a","A"]
1 ["B"]
10 {"0":"B","2":"a"}
6 ["B","b","a","A"]
array(0) {
}
array(1) {
  ["k"]=>
  string(1) "v"
}

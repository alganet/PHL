--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An opaque handle object is above null and true by its truth, and uncomparable with everything else
--FILE--
<?php
$cmpn_h = inflate_init(ZLIB_ENCODING_DEFLATE);
foreach ([null, true, false, 0, 1, '', 'x', [], 1.5] as $cmpn_v) {
    echo json_encode($cmpn_v), ": ",
        var_export($cmpn_h < $cmpn_v, true), " ", var_export($cmpn_h > $cmpn_v, true), " ",
        var_export($cmpn_h == $cmpn_v, true), " ", var_export($cmpn_h <=> $cmpn_v, true), " ",
        var_export($cmpn_v <=> $cmpn_h, true), "\n";
}
$cmpn_list = [3, null, $cmpn_h];
var_dump(in_array(null, [$cmpn_h]), in_array(true, [$cmpn_h]), in_array(1, [$cmpn_h]));
--EXPECT--
null: false true false 1 -1
true: false false true 0 0
false: false true false 1 -1
0: false false false 1 1
1: false false false 1 1
"": false false false 1 1
"x": false false false 1 1
[]: false false false 1 1
1.5: false false false 1 1
bool(false)
bool(true)
bool(false)

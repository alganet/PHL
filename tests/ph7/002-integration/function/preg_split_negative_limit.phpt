--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
preg_split() with a negative limit other than -1 does not split
--FILE--
<?php
/* php splits for -1 and 0 (no limit) and for a limit over 1; any other
 * negative limit leaves the subject whole, like a limit of 1. */
foreach ([-1, -2, -100, -4294967295, 0, 1, 2] as $limit) {
    echo $limit, ": ", json_encode(preg_split('/,/', "a,b,c", $limit)), " ",
        json_encode(preg_split('/(,)/', ",a,,b", $limit, PREG_SPLIT_NO_EMPTY | PREG_SPLIT_DELIM_CAPTURE)), "\n";
}
--EXPECT--
-1: ["a","b","c"] [",","a",",",",","b"]
-2: ["a,b,c"] [",a,,b"]
-100: ["a,b,c"] [",a,,b"]
-4294967295: ["a,b,c"] [",a,,b"]
0: ["a","b","c"] [",","a",",",",","b"]
1: ["a,b,c"] [",a,,b"]
2: ["a","b,c"] [",","a",",",",b"]

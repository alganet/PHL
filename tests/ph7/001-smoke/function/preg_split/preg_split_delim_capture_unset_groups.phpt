--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
preg_split() with PREG_SPLIT_DELIM_CAPTURE adds a group that took no part in the match as an empty piece
--FILE--
<?php
/* With PREG_SPLIT_DELIM_CAPTURE php adds every group up to the highest one
 * that matched -- a group that took no part included, as "" (at offset -1
 * under PREG_SPLIT_OFFSET_CAPTURE) -- and PREG_SPLIT_NO_EMPTY drops those. */
foreach ([['/(a)|(b)/', '12 ab 345'], ['/(a)|(b)|(c)/', 'xbxcx'], ['/(a)?(b)/', 'xbx'], ['/(x)(y)?/', 'axbxyc']] as [$psP, $psS]) {
    foreach ([PREG_SPLIT_DELIM_CAPTURE, PREG_SPLIT_DELIM_CAPTURE | PREG_SPLIT_NO_EMPTY, PREG_SPLIT_DELIM_CAPTURE | PREG_SPLIT_OFFSET_CAPTURE] as $psF) {
        echo $psP, ' ', $psF, ' ', json_encode(preg_split($psP, $psS, -1, $psF)), "\n";
    }
}
?>
--EXPECT--
/(a)|(b)/ 2 ["12 ","a","","","b"," 345"]
/(a)|(b)/ 3 ["12 ","a","b"," 345"]
/(a)|(b)/ 6 [["12 ",0],["a",3],["",4],["",-1],["b",4],[" 345",5]]
/(a)|(b)|(c)/ 2 ["x","","b","x","","","c","x"]
/(a)|(b)|(c)/ 3 ["x","b","x","c","x"]
/(a)|(b)|(c)/ 6 [["x",0],["",-1],["b",1],["x",2],["",-1],["",-1],["c",3],["x",4]]
/(a)?(b)/ 2 ["x","","b","x"]
/(a)?(b)/ 3 ["x","b","x"]
/(a)?(b)/ 6 [["x",0],["",-1],["b",1],["x",2]]
/(x)(y)?/ 2 ["a","x","b","x","y","c"]
/(x)(y)?/ 3 ["a","x","b","x","y","c"]
/(x)(y)?/ 6 [["a",0],["x",1],["b",2],["x",3],["y",4],["c",5]]

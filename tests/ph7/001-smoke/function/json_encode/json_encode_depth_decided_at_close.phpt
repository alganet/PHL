--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
json_encode() decides a container's JSON_ERROR_DEPTH where it closes, so an error inside it comes first
--FILE--
<?php
/* php decides JSON_ERROR_DEPTH where a container CLOSES, after its contents:
 * a bad string inside an over-deep container is the error that stops a plain
 * encode (5), while under JSON_PARTIAL_OUTPUT_ON_ERROR the encode goes on and
 * the depth error, recorded last, is the one reported (1). */
foreach ([[[["\xC3"]], 1], [["a" => ["\xC3"]], 1], [["\xC3", ["x"]], 1], [[["x"], "\xC3"], 1], [[[[1]], "\xC3"], 1],
          [["\xC3"], 0], [[[]], 1], [[1, [2, [3]]], 2], [(object)['o' => (object)['p' => "\xC3"]], 1]] as [$jdV, $jdD]) {
    foreach ([0, JSON_PARTIAL_OUTPUT_ON_ERROR] as $jdF) {
        echo var_export(json_encode($jdV, $jdF, $jdD), true), ' ', json_last_error(), ' | ';
    }
    echo "\n";
}
?>
--EXPECT--
false 5 | '[[null]]' 1 | 
false 5 | '{"a":[null]}' 1 | 
false 5 | '[null,["x"]]' 1 | 
false 1 | '[["x"],null]' 5 | 
false 1 | '[[[1]],null]' 5 | 
false 5 | '[null]' 1 | 
false 1 | '[[]]' 1 | 
false 1 | '[1,[2,[3]]]' 1 | 
false 5 | '{"o":{"p":null}}' 1 | 

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
FILTER_CALLBACK keeps the flags given beside its callable
--FILE--
<?php
// FILTER_CALLBACK's "options" is the callable and clears the shape flags --
// but "flags" given beside it still apply, wherever the key sits.
$upper = fn($v) => strtoupper($v);
$shapes = [
    'none' => [],
    'REQUIRE_SCALAR' => ['flags' => FILTER_REQUIRE_SCALAR],
    'REQUIRE_ARRAY' => ['flags' => FILTER_REQUIRE_ARRAY],
    'FORCE_ARRAY' => ['flags' => FILTER_FORCE_ARRAY],
    'NULL_ON_FAILURE' => ['flags' => FILTER_NULL_ON_FAILURE],
];
foreach ($shapes as $label => $flags) {
    foreach (['ab', ['c', 'd']] as $in) {
        $def = $flags + ['options' => $upper];   // flags written first
        echo str_pad($label, 16), json_encode($in), " => ",
            json_encode(filter_var($in, FILTER_CALLBACK, $def)), " / ",
            json_encode(filter_var_array(['k' => $in], ['k' => ['filter' => FILTER_CALLBACK] + $def])), "\n";
    }
}
--EXPECT--
none            "ab" => "AB" / {"k":"AB"}
none            ["c","d"] => ["C","D"] / {"k":["C","D"]}
REQUIRE_SCALAR  "ab" => "AB" / {"k":"AB"}
REQUIRE_SCALAR  ["c","d"] => false / {"k":false}
REQUIRE_ARRAY   "ab" => false / {"k":false}
REQUIRE_ARRAY   ["c","d"] => ["C","D"] / {"k":["C","D"]}
FORCE_ARRAY     "ab" => ["AB"] / {"k":["AB"]}
FORCE_ARRAY     ["c","d"] => ["C","D"] / {"k":["C","D"]}
NULL_ON_FAILURE "ab" => "AB" / {"k":"AB"}
NULL_ON_FAILURE ["c","d"] => null / {"k":null}

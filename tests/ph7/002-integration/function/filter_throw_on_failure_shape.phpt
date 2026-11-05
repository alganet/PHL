--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
FILTER_THROW_ON_FAILURE throws for a value of the wrong array shape
--FILE--
<?php
// Under FILTER_THROW_ON_FAILURE a value of the wrong SHAPE throws too, with
// php's own sentence, instead of quietly answering false.
function attempt(string $label, callable $f): void {
    try {
        $r = $f();
        echo $label, ": ", json_encode($r), "\n";
    } catch (Filter\FilterFailedException $e) {
        echo $label, ": ", $e->getMessage(), "\n";
    }
}
$throw = FILTER_THROW_ON_FAILURE;
attempt("array, scalar required", fn() => filter_var(['1'], FILTER_VALIDATE_INT, $throw));
attempt("array, REQUIRE_SCALAR", fn() => filter_var(['1'], FILTER_DEFAULT, FILTER_REQUIRE_SCALAR | $throw));
foreach (['text', 12, 1.5, true, null, new ArrayObject([])] as $v) {
    attempt(get_debug_type($v) . ", REQUIRE_ARRAY",
        fn() => filter_var($v, FILTER_DEFAULT, FILTER_REQUIRE_ARRAY | $throw));
}
attempt("per-key REQUIRE_ARRAY", fn() => filter_var_array(['k' => 'v'],
    ['k' => ['filter' => FILTER_DEFAULT, 'flags' => FILTER_REQUIRE_ARRAY | $throw]]));
// Without the flag the same values fail quietly.
var_dump(filter_var(['1'], FILTER_VALIDATE_INT), filter_var('x', FILTER_DEFAULT, FILTER_REQUIRE_ARRAY));
--EXPECT--
array, scalar required: filter validation failed: not a scalar value (got an array)
array, REQUIRE_SCALAR: filter validation failed: not a scalar value (got an array)
string, REQUIRE_ARRAY: filter validation failed: not an array (got string)
int, REQUIRE_ARRAY: filter validation failed: not an array (got int)
float, REQUIRE_ARRAY: filter validation failed: not an array (got float)
bool, REQUIRE_ARRAY: filter validation failed: not an array (got true)
null, REQUIRE_ARRAY: filter validation failed: not an array (got null)
ArrayObject, REQUIRE_ARRAY: filter validation failed: not an array (got ArrayObject)
per-key REQUIRE_ARRAY: filter validation failed: not an array (got string)
bool(false)
bool(false)

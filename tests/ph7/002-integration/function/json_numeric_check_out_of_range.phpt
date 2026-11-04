--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
JSON_NUMERIC_CHECK keeps a numeric string past a double as a string
--FILE--
<?php
// Under JSON_NUMERIC_CHECK a numeric string goes out as a number -- unless the
// number is past a double's range, which php's encoder refuses as a value:
// that string goes out as the string it was.
foreach (['123', '-7', '1.5', '1e3', '123343e871700', '-1e400', '1e308', '0x1A', 'abc', ' 12', '12 '] as $s) {
    echo json_encode($s, JSON_NUMERIC_CHECK), ' ';
}
echo "\n", json_encode(['big' => '123343e871700', 'n' => '42'], JSON_NUMERIC_CHECK), "\n";
var_dump(json_last_error());
--EXPECT--
123 -7 1.5 1000 "123343e871700" "-1e400" 1.0e+308 "0x1A" "abc" 12 12 
{"big":"123343e871700","n":42}
int(0)

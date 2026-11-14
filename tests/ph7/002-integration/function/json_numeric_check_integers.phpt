--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
json_encode() with JSON_NUMERIC_CHECK keeps an integer string an integer
--FILE--
<?php
// php reads each string as is_numeric_string() does: an integer that fits
// stays an integer ("-0" is 0, PHP_INT_MAX/MIN exact), anything else a float
echo json_encode(["-0", "0", "-0.0", "-0e0", " 12", "12 ", "1e3", "-1e3", "0x1A", ".5", "5.", "-.5", "+1", "+0",
    "00", "007", "9223372036854775807", "9223372036854775808", "-9223372036854775808", "-9223372036854775809",
    "1e400", "-1e400", "nan", "INF", " -0", "\t-0", "1.0", "1e2", "\n5\n"], JSON_NUMERIC_CHECK), "\n";
echo json_encode(["-0", "-0.0", "1.0", "7"], JSON_NUMERIC_CHECK | JSON_PRESERVE_ZERO_FRACTION), "\n";
echo json_encode(["a" => "12", "b" => ["-0", ["3.50"]]], JSON_NUMERIC_CHECK | JSON_PRETTY_PRINT), "\n";
enum S: string { case A = '-0'; }
echo json_encode([S::A], JSON_NUMERIC_CHECK), ' ', S::A->value, "\n";
?>
--EXPECT--
[0,0,-0,-0,12,12,1000,-1000,"0x1A",0.5,5,-0.5,1,0,0,7,9223372036854775807,9.223372036854776e+18,-9223372036854775808,-9.223372036854776e+18,"1e400","-1e400","nan","INF",0,0,1,100,5]
[0,-0.0,1.0,7]
{
    "a": 12,
    "b": [
        0,
        [
            3.5
        ]
    ]
}
[0] -0

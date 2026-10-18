--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ini_parse_quantity() reads a shorthand the way php reads ini quantities, warnings included
--FILE--
<?php
// ini_parse_quantity() is zend_ini_parse_quantity(): every irregular shape still
// answers a number, with a warning (no function name) saying how it was read.
set_error_handler(function ($no, $str) { echo "  [$no] $str\n"; return true; });
foreach (['', '0', '1', '12', ' 12 ', '1k', '1K', '1m', '1M', '1g', '1G', '1KB', '1 K', '-1', '-1K', '+5', '0x10', '0X1f', '0o17', '0O7', '017', '09', '0z', '0b101', '0B1', '0x', '0b', '0o', 'abc', '12abc', '12k3', 'k', '9223372036854775807', '9223372036854775808', '9223372036854775807K', '-9223372036854775808', '1e3', "1\0K", "1\tK\n", '  -0x10m', '0x10k', '0b11G', '1  m', '0x 1', '0b-1'] as $v) {
    echo json_encode($v), ' => ', var_export(ini_parse_quantity($v), true), "\n";
}
// and a seeded sweep over the grammar's alphabet, pinned as one digest
mt_srand(42);
$alpha = str_split(" +-0x7Xo9ObB1kKmMgGa\t\0.");
set_error_handler(function ($no, $str) { $GLOBALS['w'] .= $str; return true; });
$all = '';
for ($i = 0; $i < 2000; $i++) {
    $n = mt_rand(0, 8); $s = '';
    for ($j = 0; $j < $n; $j++) { $s .= $alpha[mt_rand(0, count($alpha) - 1)]; }
    if (mt_rand(0, 4) == 0) { $s = str_repeat('9', mt_rand(15, 22)) . $s; }
    $w = '';
    $all .= ini_parse_quantity($s) . '|' . $w . "\n";
}
echo "sweep: ", md5($all), "\n";
$r = new ReflectionFunction('ini_parse_quantity');
echo $r->getExtensionName(), ' ', $r->getParameters()[0]->getType(), ' $', $r->getParameters()[0]->getName(), ': ', $r->getReturnType(), "\n";
--EXPECT--
"" => 0
"0" => 0
"1" => 1
"12" => 12
" 12 " => 12
"1k" => 1024
"1K" => 1024
"1m" => 1048576
"1M" => 1048576
"1g" => 1073741824
"1G" => 1073741824
"1KB" =>   [2] Invalid quantity "1KB": unknown multiplier "B", interpreting as "1" for backwards compatibility
1
"1 K" => 1024
"-1" => -1
"-1K" => -1024
"+5" => 5
"0x10" => 16
"0X1f" => 31
"0o17" => 15
"0O7" => 7
"017" => 15
"09" =>   [2] Invalid quantity "09": unknown multiplier "9", interpreting as "0" for backwards compatibility
0
"0z" =>   [2] Invalid prefix "0z", interpreting as "0" for backwards compatibility
0
"0b101" => 5
"0B1" => 1
"0x" =>   [2] Invalid quantity "0x": no digits after base prefix, interpreting as "0" for backwards compatibility
0
"0b" =>   [2] Invalid quantity "0b": no digits after base prefix, interpreting as "0" for backwards compatibility
0
"0o" =>   [2] Invalid quantity "0o": no digits after base prefix, interpreting as "0" for backwards compatibility
0
"abc" =>   [2] Invalid quantity "abc": no valid leading digits, interpreting as "0" for backwards compatibility
0
"12abc" =>   [2] Invalid quantity "12abc": unknown multiplier "c", interpreting as "12" for backwards compatibility
12
"12k3" =>   [2] Invalid quantity "12k3": unknown multiplier "3", interpreting as "12" for backwards compatibility
12
"k" =>   [2] Invalid quantity "k": no valid leading digits, interpreting as "0" for backwards compatibility
0
"9223372036854775807" => 9223372036854775807
"9223372036854775808" =>   [2] Invalid quantity "9223372036854775808": value is out of range, using overflow result for backwards compatibility
-9223372036854775807-1
"9223372036854775807K" =>   [2] Invalid quantity "9223372036854775807K": value is out of range, using overflow result for backwards compatibility
-1024
"-9223372036854775808" => -9223372036854775807-1
"1e3" =>   [2] Invalid quantity "1e3": unknown multiplier "3", interpreting as "1" for backwards compatibility
1
"1\u0000K" =>   [2] Invalid quantity "1\x00K", interpreting as "1K" for backwards compatibility
1024
"1\tK\n" => 1024
"  -0x10m" => -16777216
"0x10k" => 16384
"0b11G" => 3221225472
"1  m" => 1048576
"0x 1" =>   [2] Invalid quantity "0x 1": no digits after base prefix, interpreting as "0" for backwards compatibility
0
"0b-1" =>   [2] Invalid quantity "0b-1": no digits after base prefix, interpreting as "0" for backwards compatibility
0
sweep: 9af0b648f2030e3e8717e57d591cf754
standard string $shorthand: int

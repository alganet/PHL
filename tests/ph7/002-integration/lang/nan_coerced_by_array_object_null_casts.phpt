--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Casting NAN to array, object or null warns as php 8.5 does
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$n = NAN;
echo "1:"; var_dump((bool)$n);
echo "2:"; if ($n) echo "truthy\n";
echo "3:"; var_dump(!$n);
echo "4:"; var_dump((array)$n);
echo "5:"; var_dump((object)$n);
echo "6:"; $s = (string)$n; var_dump($s);
echo "7:"; echo $n, "\n";
echo "8:"; settype($n, 'null'); var_dump($n);
$n = NAN; echo "9:"; var_dump($n && true);
echo "10:"; var_dump($n ? 'y' : 'n');
echo "11:"; var_dump(boolval($n));
echo "12:"; var_dump("x" . $n);
echo "13:"; $b = $n; settype($b, 'bool'); var_dump($b);
echo "14:"; var_dump(strval($n));
echo "15:"; var_dump(json_encode([$n]));
echo "16:"; var_dump(in_array(true, [$n]));
echo "17:"; var_dump(array_filter([$n]));
echo "18:"; var_dump($n == true);
echo "19:"; var_dump(empty($n));
echo "20:"; var_dump(sprintf("%s", $n));
--EXPECTF--
1:
Warning: unexpected NAN value was coerced to bool in %s on line 3
bool(true)
2:
Warning: unexpected NAN value was coerced to bool in %s on line 4
truthy
3:
Warning: unexpected NAN value was coerced to bool in %s on line 5
bool(false)
4:
Warning: unexpected NAN value was coerced to array in %s on line 6
array(1) {
  [0]=>
  float(NAN)
}
5:
Warning: unexpected NAN value was coerced to object in %s on line 7
object(stdClass)#1 (1) {
  ["scalar"]=>
  float(NAN)
}
6:
Warning: unexpected NAN value was coerced to string in %s on line 8
string(3) "NAN"
7:
Warning: unexpected NAN value was coerced to string in %s on line 9
NAN
8:
Warning: unexpected NAN value was coerced to null in %s on line 10
NULL
9:
Warning: unexpected NAN value was coerced to bool in %s on line 11
bool(true)
10:
Warning: unexpected NAN value was coerced to bool in %s on line 12
string(1) "y"
11:
Warning: unexpected NAN value was coerced to bool in %s on line 13
bool(true)
12:
Warning: unexpected NAN value was coerced to string in %s on line 14
string(4) "xNAN"
13:
Warning: unexpected NAN value was coerced to bool in %s on line 15
bool(true)
14:
Warning: unexpected NAN value was coerced to string in %s on line 16
string(3) "NAN"
15:bool(false)
16:bool(true)
17:
Warning: unexpected NAN value was coerced to bool in %s on line 19
array(1) {
  [0]=>
  float(NAN)
}
18:bool(true)
19:
Warning: unexpected NAN value was coerced to bool in %s on line 21
bool(false)
20:
Warning: unexpected NAN value was coerced to string in %s on line 22
string(3) "NAN"

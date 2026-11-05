--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A BcMath\Number is uncomparable with a partner it cannot read as a number
--FILE--
<?php
use BcMath\Number;
// A partner a Number cannot read as a number is UNCOMPARABLE: every ordering
// is false from either side, == is false and <=> answers 1 both ways.
$n = new Number('42.5');
$partners = ['forty' => 'forty', '4e1x' => '4e1x', 'array' => [42], 'resource' => STDOUT, 'object' => new ArrayObject([])];
foreach ($partners as $label => $p) {
    echo str_pad($label, 9),
        json_encode([$n < $p, $n <= $p, $n > $p, $n >= $p, $n == $p, $p < $n, $p <= $n, $p > $n, $p >= $n]),
        " ", $n <=> $p, " ", $p <=> $n, "\n";
}
// Numbers and numeric strings still order.
echo json_encode([$n < '50', $n > 40, '42.50' == $n, $n <=> new Number('42.5')]), "\n";
--EXPECT--
forty    [false,false,false,false,false,false,false,false,false] 1 1
4e1x     [false,false,false,false,false,false,false,false,false] 1 1
array    [false,false,false,false,false,false,false,false,false] 1 1
resource [false,false,false,false,false,false,false,false,false] 1 1
object   [false,false,false,false,false,false,false,false,false] 1 1
[true,true,true,0]

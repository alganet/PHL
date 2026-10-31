--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A destructor the old value runs during a reference bind writes the newly bound variable
--FILE--
<?php
class Box { public ?Test $value = null; public $u; static $s; static ?Test $ts = null; }
class Test {
    function __construct(public string $tag) {}
    function __destruct() {
        global $box, $g;
        echo "D{$this->tag} in\n";
        if ($this->tag === 'g') $g = null;
        if ($this->tag === 'a') { global $a; $a = null; }
        if ($this->tag === 'p') $box->value = null;
        if ($this->tag === 's') Box::$s = null;
        if ($this->tag === 'ts') Box::$ts = null;
        if ($this->tag === 'u') $box->u = 5;
        echo "D{$this->tag} out\n";
    }
}
function viaGlobal() {
    global $g;
    $tmp = new Test('g2');
    var_dump($g = &$tmp);
    var_dump($tmp);
}
function viaProp($box) {
    $tmp = new Test('p2');
    var_dump($box->value = &$tmp);
    var_dump($tmp);
}
function viaStatic() {
    $tmp = new Test('s2');
    var_dump(Box::$s = &$tmp);
    var_dump($tmp);
}
function viaTypedStatic() {
    $tmp = new Test('ts2');
    var_dump(Box::$ts = &$tmp);
    var_dump($tmp);
}
$box = new Box;
$a = new Test('a');
$t = new Test('a2');
var_dump($a = &$t);
var_dump($t);
unset($a, $t);
echo "==\n";
$g = new Test('g');
viaGlobal();
echo "==\n";
$box->value = new Test('p');
viaProp($box);
echo "==\n";
Box::$s = new Test('s');
viaStatic();
echo "==\n";
Box::$ts = new Test('ts');
viaTypedStatic();
echo "==\n";
$box->u = new Test('u');
$five = 1;
var_dump($box->u = &$five, $five);
echo "==\n";
var_dump(new Test('n1'), new Test('n2'));
echo "end\n";

--EXPECT--
Da in
Da2 in
Da2 out
Da out
NULL
NULL
==
object(Test)#3 (1) {
  ["tag"]=>
  string(2) "g2"
}
object(Test)#3 (1) {
  ["tag"]=>
  string(2) "g2"
}
Dg2 in
Dg2 out
==
Dp in
Dp2 in
Dp2 out
Dp out
NULL
NULL
==
Ds in
Ds2 in
Ds2 out
Ds out
NULL
NULL
==
Dts in
Dts2 in
Dts2 out
Dts out
NULL
NULL
==
Du in
Du out
int(5)
int(5)
==
object(Test)#3 (1) {
  ["tag"]=>
  string(2) "n1"
}
object(Test)#4 (1) {
  ["tag"]=>
  string(2) "n2"
}
Dn1 in
Dn1 out
Dn2 in
Dn2 out
end
Dg in
Dg out

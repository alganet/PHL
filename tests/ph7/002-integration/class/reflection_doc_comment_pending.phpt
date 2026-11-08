--TEST--
Doc comments: php's whitespace rule, and the pending doc that closures, arrow functions, list members and promoted properties take
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
/** A */
$f1 = function ($x) {};
/** B */
$f2 = function (/** p */ $x) {};
/** C */
$f3 = fn($x) => 1;
/** D */
function g(/** p */ $a) {}
$f4 = /** E */ function () {};
/** F */
$f5 = [1, function () {}];
foreach ([$f1, $f2, $f3, 'g', $f4, $f5[1]] as $f) var_dump((new ReflectionFunction($f))->getDocComment());
/** G */
class K {
    /** H */ public $a, /** I */ $b;
    /** J */ const X = 1, /** L */ Y = 2;
}
$rc = new ReflectionClass('K');
var_dump($rc->getProperty('a')->getDocComment(), $rc->getProperty('b')->getDocComment(), $rc->getReflectionConstant('X')->getDocComment(), $rc->getReflectionConstant('Y')->getDocComment());
/**x not doc */
function h() {}
/***/
function i() {}
/**	tab */
function j() {}
var_dump((new ReflectionFunction('h'))->getDocComment(), (new ReflectionFunction('i'))->getDocComment(), (new ReflectionFunction('j'))->getDocComment());
class P {
    /** ctor */
    public function __construct(
        /** px */ public int $x = 0,
        /** plain param */ int $y = 0,
        public int $z = 0,
    ) {}
}
$rc = new ReflectionClass('P');
var_dump($rc->getMethod('__construct')->getDocComment(), $rc->getProperty('x')->getDocComment(), $rc->getProperty('z')->getDocComment());
$s1 = /** S1 */ static function () {};
$s2 = static /** S2 */ fn() => 1;
var_dump((new ReflectionFunction($s1))->getDocComment(), (new ReflectionFunction($s2))->getDocComment());
--EXPECT--
string(8) "/** A */"
string(8) "/** B */"
string(8) "/** C */"
string(8) "/** D */"
string(8) "/** E */"
string(8) "/** F */"
string(8) "/** H */"
string(8) "/** I */"
string(8) "/** J */"
string(8) "/** L */"
bool(false)
bool(false)
string(10) "/**	tab */"
string(11) "/** ctor */"
string(9) "/** px */"
bool(false)
string(9) "/** S1 */"
string(9) "/** S2 */"

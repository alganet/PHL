--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A constant in braces names the member by its value
--FILE--
<?php
namespace N;

const M = 'foo';
const P = 'prop';
const K = 'KONST';

class C {
    const KONST = 'class constant';
    public $prop = 'property';
    public static $stat = 'static';
    function foo() { return 'method'; }
    static function sfoo() { return 'static method'; }
}
const S = 'sfoo';

$o = new C;
echo $o->{M}(), "\n";
echo C::{S}(), "\n";
echo $o->{P}, "\n";
echo C::{K}, "\n";
$f = $o->{M}(...);
echo $f(), "\n";
echo $o?->{M}(), "\n";
echo "in a string: {$o->{P}} {$o->{M}()}\n";
$o->{P} = 'written';
var_dump(isset($o->{P}), $o->prop);
unset($o->{P});
var_dump(isset($o->prop));
try {
    $o->{UNDEFINED_NAME}();
} catch (\Error $e) {
    echo $e->getMessage(), "\n";
}
?>
--EXPECT--
method
static method
property
class constant
method
method
in a string: property method
bool(true)
string(7) "written"
bool(false)
Undefined constant "N\UNDEFINED_NAME"

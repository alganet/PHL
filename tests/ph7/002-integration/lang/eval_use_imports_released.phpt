--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An eval() of a use statement lets go of the name it imported
--DESCRIPTION--
Each `use` import kept a copy of the imported name in the compiler's import
table, and dropping the table at the end of the unit freed its entries but not
those copies: every eval() of a `use` grew the run by them (~32 B per name),
where php keeps nothing. The names the declared-name tables keep for the same
unit went the same way. Imports must still resolve, including across a compile
nested inside another (an autoloader run while a class is being declared).
--FILE--
<?php
$codes = [
    'use'          => 'use Foo\Bar;',
    'use as'       => 'use Foo\Bar as Baz;',
    'use function' => 'use function Foo\eff;',
    'use const'    => 'use const Foo\KAY;',
    'group'        => 'use Foo\{A, B as Bee, function f, const K};',
    'namespaced'   => 'namespace Ns; use Foo\Bar; use function Foo\eff;',
];
foreach ($codes as $name => $code) {
    for ($i = 0; $i < 200; $i++) { eval($code); }
    $m0 = memory_get_usage();
    for ($i = 0; $i < 4000; $i++) { eval($code); }
    $per = (memory_get_usage() - $m0) / 4000;
    echo $name, ': ', $per < 16 ? 'bounded' : "grew $per per round", "\n";
}

/* imports still resolve, unit after unit, and across a nested compile */
spl_autoload_register(function ($c) {
    echo "autoload $c\n";
    eval('namespace Lib; use Other\Thing as T; use function Other\g; class Base { const K = T::class; }');
});
eval('namespace App; use Lib\Base; use Foo\Bar as Baz; use function Foo\{eff}; use const Foo\KAY;
class Child extends Base {}
var_dump(Baz::class, Child::K, (new \ReflectionClass(Child::class))->getParentClass()->name);
');
eval('namespace Two; use Foo\Bar as Baz; var_dump(Baz::class);');
eval('use Foo\{Cee, Dee as D2}; var_dump(Cee::class, D2::class);');
eval('var_dump(class_exists("Baz", false));');
--EXPECT--
use: bounded
use as: bounded
use function: bounded
use const: bounded
group: bounded
namespaced: bounded
autoload Lib\Base
string(7) "Foo\Bar"
string(11) "Other\Thing"
string(8) "Lib\Base"
string(7) "Foo\Bar"
string(7) "Foo\Cee"
string(7) "Foo\Dee"
bool(false)

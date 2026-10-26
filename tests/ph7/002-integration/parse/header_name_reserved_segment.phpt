--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A declaration's parent, interface or trait name may hold a reserved word after a separator
--FILE--
<?php
interface RealI {}
trait RealT { public function m() { return "m"; } }
class RealC {}
spl_autoload_register(function ($name) {
    echo "load $name\n";
    $real = ['A\fn' => 'RealI', 'A\list' => 'RealT', 'list' => 'RealC'][$name] ?? null;
    if ($real) {
        class_alias($real, $name);
    }
});
class B extends \list implements A\fn { use A\list; }
echo get_parent_class('B'), " ", (new B)->m(), " ", implode(",", class_implements('B')), "\n";
foreach ([
    'class C extends list {}',
    'class D { use list; }',
    'class E extends A \list {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
load list
load A\list
load A\fn
RealC m RealI
"class C extends list {}": syntax error, unexpected token "list" @1
"class D { use list; }": syntax error, unexpected token "list" @1
"class E extends A \\list {}": syntax error, unexpected fully qualified name "\list", expecting "{" @1

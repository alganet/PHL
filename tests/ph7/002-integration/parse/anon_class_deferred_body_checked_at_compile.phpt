--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An anonymous class whose parent is not declared yet still has its body's parse errors reported at compile time
--FILE--
<?php
foreach ([
    '$o = new class extends AcMissing { public $x = 1 2; };',
    '$o = new class(1) extends AcMissing { public function __construct(public int $z $v) {} };',
    '$o = new class implements AcMissingI { public function f( { } };',
    'function acf() { $o = new class extends AcMissing { const C = ; }; }',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
spl_autoload_register(function ($c) { if ($c === 'AcLazy') { eval('class AcLazy { public $p = "parent"; }'); } });
$o = new class extends AcLazy { public $x = 1; };
echo get_parent_class($o), ' ', $o->x, ' ', $o->p, "\n";
var_dump(function_exists('acf'));
?>
--EXPECT--
"$o = new class extends AcMissing { public $x = 1 2; };": syntax error, unexpected integer "2", expecting "," or ";" @1
"$o = new class(1) extends AcMissing { public function __construct(public int $z $v) {} };": syntax error, unexpected variable "$v", expecting ")" @1
"$o = new class implements AcMissingI { public function f( { } };": syntax error, unexpected token "{", expecting variable @1
"function acf() { $o = new class extends AcMissing { const C = ; }; }": syntax error, unexpected token ";" @1
AcLazy 1 parent
bool(false)

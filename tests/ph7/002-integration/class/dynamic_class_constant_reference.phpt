--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class constant in a constant expression must be taken of a class name
--FILE--
<?php
$cases = [
    '#[Attr(a->b::c)] function test() {}',
    'class X { const C = $x::C; }',
    'class X { const C = X::A::B; }',
    'const C = (X)::A;',
    'function f($p = a?->b::c) {}',
    'class X { const C = $x::C; } $y = ;',
    'enum E: int { case A = 1; const C = E::A->value; } class X { const A = "x"; const C = self::A; } echo E::C, X::C, "\n";',
];
$dir = sys_get_temp_dir() . '/phl-dynconst-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace('/ in \S+ on line (\d+)/', ' @$1', $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
#[Attr(a->b::c)] function test() {} => [Fatal error: Dynamic class names are not allowed in compile-time class constant references @2|Stack trace:|#0 {main}] 255
class X { const C = $x::C; } => [Fatal error: Dynamic class names are not allowed in compile-time class constant references @2|Stack trace:|#0 {main}] 255
class X { const C = X::A::B; } => [Fatal error: Dynamic class names are not allowed in compile-time class constant references @2|Stack trace:|#0 {main}] 255
const C = (X)::A; => [Fatal error: Dynamic class names are not allowed in compile-time class constant references @2|Stack trace:|#0 {main}] 255
function f($p = a?->b::c) {} => [Fatal error: Dynamic class names are not allowed in compile-time class constant references @2|Stack trace:|#0 {main}] 255
class X { const C = $x::C; } $y = ; => [Parse error: syntax error, unexpected token ";" @2] 255
enum E: int { case A = 1; const C = E::A->value; } class X { const A = "x"; const C = self::A; } echo E::C, X::C, "\n"; => [1x] 0

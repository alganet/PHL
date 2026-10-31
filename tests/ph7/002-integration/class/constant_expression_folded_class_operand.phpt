--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A constant expression folds a class constant's operand before judging it
--FILE--
<?php
$cases = [
    'const B = []::{A};',
    'const B = []::A;',
    'const B = (1 + 1)::{A};',
    'const B = []::{"A"};',
    'const B = []::{PHP_EOL};',
    'const B = ("a" . "b")::A;',
    'const B = ("a" . "b")::{A};',
    'const B = (new stdClass)::A;',
    'const B = (new stdClass)::{A};',
    'const B = $x::{A};',
    'class C { const X = []::{A}; }',
    'enum E: int { case A = []::B; }',
    'class P { public $p = [1]::{X}; }',
    'function f($a = (2)::{X}) {}',
    '#[A([]::B)] function g() {}',
    'const F = static function () { return (new stdClass)::A; }; try { (F)(); } catch (Error $e) { echo $e->getMessage(), "\n"; }',
];
$dir = sys_get_temp_dir() . '/phl-cexclass-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/'], [' @$1', ' @$1'], $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
const B = []::{A}; => [Fatal error: Class name must be a valid object or a string @2|Stack trace:|#0 {main}] 255
const B = []::A; => [Fatal error: Illegal class name @2|Stack trace:|#0 {main}] 255
const B = (1 + 1)::{A}; => [Fatal error: Class name must be a valid object or a string @2|Stack trace:|#0 {main}] 255
const B = []::{"A"}; => [Fatal error: Illegal class name @2|Stack trace:|#0 {main}] 255
const B = []::{PHP_EOL}; => [Fatal error: Illegal class name @2|Stack trace:|#0 {main}] 255
const B = ("a" . "b")::A; => [Fatal error: Uncaught Error: Class "ab" not found @2|Stack trace:|#0 {main}|  thrown @2] 255
const B = ("a" . "b")::{A}; => [Fatal error: Uncaught Error: Undefined constant "A" @2|Stack trace:|#0 {main}|  thrown @2] 255
const B = (new stdClass)::A; => [Fatal error: Dynamic class names are not allowed in compile-time class constant references @2|Stack trace:|#0 {main}] 255
const B = (new stdClass)::{A}; => [Fatal error: Dynamic class names are not allowed in compile-time class constant references @2|Stack trace:|#0 {main}] 255
const B = $x::{A}; => [Fatal error: Dynamic class names are not allowed in compile-time class constant references @2|Stack trace:|#0 {main}] 255
class C { const X = []::{A}; } => [Fatal error: Class name must be a valid object or a string @2|Stack trace:|#0 {main}] 255
enum E: int { case A = []::B; } => [Fatal error: Illegal class name @2|Stack trace:|#0 {main}] 255
class P { public $p = [1]::{X}; } => [Fatal error: Class name must be a valid object or a string @2|Stack trace:|#0 {main}] 255
function f($a = (2)::{X}) {} => [Fatal error: Class name must be a valid object or a string @2|Stack trace:|#0 {main}] 255
#[A([]::B)] function g() {} => [Fatal error: Illegal class name @2|Stack trace:|#0 {main}] 255
const F = static function () { return (new stdClass)::A; }; try { (F)(); } catch (Error $e) { echo $e->getMessage(), "\n"; } => [Undefined constant stdClass::A] 0

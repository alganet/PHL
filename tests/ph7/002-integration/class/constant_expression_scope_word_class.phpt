--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A scope word::class in a constant expression with no class is php's const-expr refusal
--FILE--
<?php
$cases = [
    'const A = self::class;',
    'const B = [parent::class];',
    'try { echo self::class; } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'class P {} class C extends P { const A = [parent::class, self::class]; } echo json_encode(C::A), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-scopeclass-' . getmypid();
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
const A = self::class; => [Fatal error: Uncaught Error: Cannot use "self" when no class scope is active @2|Stack trace:|#0 {main}|  thrown @2] 255
const B = [parent::class]; => [Fatal error: Uncaught Error: Cannot use "self" when no class scope is active @2|Stack trace:|#0 {main}|  thrown @2] 255
try { echo self::class; } catch (Error $e) { echo $e->getMessage(), "\n"; } => [Cannot use "self" in the global scope] 0
class P {} class C extends P { const A = [parent::class, self::class]; } echo json_encode(C::A), "\n"; => [["P","C"]] 0

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An array literal spreading a literal that folds to no array is php's compile fatal, before the script runs
--FILE--
<?php
$cases = [
    'echo "before\n"; $a = [... 1];',
    '$a = [1, ... "a" . "b"];',
    'function f() { return [... M_PI]; } echo "unreached\n";',
    'try { $a = [... null]; } catch (Error $e) { echo "caught\n"; }',
    '$v = 1; try { $a = [... $v]; } catch (Error $e) { echo "caught at run time\n"; }',
    '$a = [... [1] + [2], ... [3]]; echo count($a), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-ctspread-' . getmypid();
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
echo "before\n"; $a = [... 1]; => [Fatal error: Only arrays and Traversables can be unpacked, int given @2|Stack trace:|#0 {main}] 255
$a = [1, ... "a" . "b"]; => [Fatal error: Only arrays and Traversables can be unpacked, string given @2|Stack trace:|#0 {main}] 255
function f() { return [... M_PI]; } echo "unreached\n"; => [Fatal error: Only arrays and Traversables can be unpacked, float given @2|Stack trace:|#0 {main}] 255
try { $a = [... null]; } catch (Error $e) { echo "caught\n"; } => [Fatal error: Only arrays and Traversables can be unpacked, null given @2|Stack trace:|#0 {main}] 255
$v = 1; try { $a = [... $v]; } catch (Error $e) { echo "caught at run time\n"; } => [caught at run time] 0
$a = [... [1] + [2], ... [3]]; echo count($a), "\n"; => [2] 0

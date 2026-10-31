--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty array element is refused on the line of the element before it
--FILE--
<?php
$cases = [
    "\$a = [\n1,\n2,\n,\n3];",
    "\$a = [\n,\n1];",
    "\$a = [1, 2,\n\n,];",
    "\$a = [\n'k' => 1,\n\n,\n2];",
    "\$a = [\n[1,\n2],\n,\n];",
    "\$a = [\n1 +\n2,\n,\n];",
    "\$a = array(\n1,\n\n,\n2);",
    "[, \$b] = [1, 2]; echo \$b, \"\\n\";",
];
$dir = sys_get_temp_dir() . '/phl-emptyelem-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/'], [' @$1', ' @$1'], $l), $out), fn($l) => $l !== ''));
    echo str_replace("\n", " / ", $src), " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
$a = [ / 1, / 2, / , / 3]; => [Fatal error: Cannot use empty array elements in arrays @4|Stack trace:|#0 {main}] 255
$a = [ / , / 1]; => [Fatal error: Cannot use empty array elements in arrays @3|Stack trace:|#0 {main}] 255
$a = [1, 2, /  / ,]; => [Fatal error: Cannot use empty array elements in arrays @2|Stack trace:|#0 {main}] 255
$a = [ / 'k' => 1, /  / , / 2]; => [Fatal error: Cannot use empty array elements in arrays @3|Stack trace:|#0 {main}] 255
$a = [ / [1, / 2], / , / ]; => [Fatal error: Cannot use empty array elements in arrays @3|Stack trace:|#0 {main}] 255
$a = [ / 1 + / 2, / , / ]; => [Fatal error: Cannot use empty array elements in arrays @3|Stack trace:|#0 {main}] 255
$a = array( / 1, /  / , / 2); => [Fatal error: Cannot use empty array elements in arrays @3|Stack trace:|#0 {main}] 255
[, $b] = [1, 2]; echo $b, "\n"; => [2] 0

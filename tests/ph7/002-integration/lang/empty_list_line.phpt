--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
"Cannot use empty list" names the line the list closes on
--DESCRIPTION--
An empty destructuring target -- `[] = $x`, `list() = $x`, `foreach ($a as [])` --
is php's compile fatal on the list's line. With no token inside the brackets this
engine had no line to give and said line 0.
--FILE--
<?php
/* "Cannot use empty list" names a line, as every compile fatal does: the list's
 * own, where it closes. */
$d = sys_get_temp_dir() . '/phlt-elist-' . getmypid();
@mkdir($d);
$cases = [
    'short'       => "echo 1;\n[] = [1];",
    'list()'      => "echo 1;\nlist() = [1];",
    'nested'      => "echo 1;\n[[]] = [[1]];",
    'foreach'     => "echo 1;\nforeach ([[1]] as []) {}",
    'split short' => "echo 1;\n[\n] = [1];",
    'split list'  => "echo 1;\nlist(\n) = [1];",
];
foreach ($cases as $name => $code) {
    $f = "$d/case.php";
    file_put_contents($f, "<?php\n$code\n");
    $out = shell_exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 ' . escapeshellarg($f) . ' 2>&1');
    $out = str_replace([$f, strtr($f, '/', '\\')], 'FILE', (string)$out);
    echo "$name: ", trim(preg_replace('/\s+/', ' ', $out)), "\n";
    unlink($f);
}
rmdir($d);
?>
--EXPECT--
short: Fatal error: Cannot use empty list in FILE on line 3 Stack trace: #0 {main}
list(): Fatal error: Cannot use empty list in FILE on line 3 Stack trace: #0 {main}
nested: Fatal error: Cannot use empty list in FILE on line 3 Stack trace: #0 {main}
foreach: Fatal error: Cannot use empty list in FILE on line 3 Stack trace: #0 {main}
split short: Fatal error: Cannot use empty list in FILE on line 4 Stack trace: #0 {main}
split list: Fatal error: Cannot use empty list in FILE on line 4 Stack trace: #0 {main}

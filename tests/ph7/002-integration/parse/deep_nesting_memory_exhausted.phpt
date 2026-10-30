--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Source nested past the native stack is refused, not a crash
--FILE--
<?php
$cases = [
    'brackets' => '$a = ' . str_repeat('[', 20000) . str_repeat(']', 20000) . ';',
    'not' => '$a = ' . str_repeat('!', 100000) . '1;',
    'in a body' => "function g() {\n\$a = " . str_repeat('[', 20000) . str_repeat(']', 20000) . ";\n}",
    'chain' => '$a = ' . str_repeat('1+', 100000) . '1;',
    'shallow' => '$a = ' . str_repeat('[', 200) . str_repeat(']', 200) . '; echo "ran\n";',
];
$dir = sys_get_temp_dir() . '/phl-deepnest-' . getmypid();
@mkdir($dir);
foreach ($cases as $name => $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/size of \d+ bytes/'], [' @$1', 'size of N bytes'], $l), $out), fn($l) => $l !== ''));
    echo $name, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
brackets => [Parse error: memory exhausted @2] 255
not => [Parse error: memory exhausted @2] 255
in a body => [Parse error: memory exhausted @3] 255
chain => [Fatal error: Maximum call stack size of N bytes (zend.max_allowed_stack_size - zend.reserved_stack_size) reached during compilation. Try splitting expression @2|Stack trace:|#0 {main}] 255
shallow => [ran] 0

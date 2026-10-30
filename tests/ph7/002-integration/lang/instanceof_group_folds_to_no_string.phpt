--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parenthesised instanceof class operand that folds to no string is php's compile fatal "Illegal class name"
--FILE--
<?php
$cases = [
    '$a = 1; var_dump($a instanceof (1));',
    'exit instanceof (1);',
    '$a = 1; var_dump($a instanceof (1 + 1));',
    '$a = 1; var_dump($a instanceof (null));',
    'var_dump(5 instanceof (1));',
    '$o = new stdClass; var_dump($o instanceof ("stdClass"));',
];
$dir = sys_get_temp_dir() . '/phl-instofgroup-' . getmypid();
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
$a = 1; var_dump($a instanceof (1)); => [Fatal error: Illegal class name @2|Stack trace:|#0 {main}] 255
exit instanceof (1); => [Fatal error: Illegal class name @2|Stack trace:|#0 {main}] 255
$a = 1; var_dump($a instanceof (1 + 1)); => [Fatal error: Illegal class name @2|Stack trace:|#0 {main}] 255
$a = 1; var_dump($a instanceof (null)); => [Fatal error: Illegal class name @2|Stack trace:|#0 {main}] 255
var_dump(5 instanceof (1)); => [bool(false)] 0
$o = new stdClass; var_dump($o instanceof ("stdClass")); => [bool(true)] 0

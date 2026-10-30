--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A declare directive named by a word php does not reserve is an unsupported directive
--FILE--
<?php
$cases = [
    'declare(int = 1); echo "ran\n";',
    'declare(self = 1); echo "ran\n";',
    'declare(ticks = 1, mixed = 2); echo "ran\n";',
    'declare(float = 1) { echo "ran\n"; }',
    'declare(class = 1);',
    'declare(static = 1);',
];
$dir = sys_get_temp_dir() . '/phl-declarekwname-' . getmypid();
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
declare(int = 1); echo "ran\n"; => [Warning: Unsupported declare 'int' @2|ran] 0
declare(self = 1); echo "ran\n"; => [Warning: Unsupported declare 'self' @2|ran] 0
declare(ticks = 1, mixed = 2); echo "ran\n"; => [Warning: Unsupported declare 'mixed' @2|ran] 0
declare(float = 1) { echo "ran\n"; } => [Warning: Unsupported declare 'float' @2|ran] 0
declare(class = 1); => [Parse error: syntax error, unexpected token "class", expecting identifier @2] 255
declare(static = 1); => [Parse error: syntax error, unexpected token "static", expecting identifier @2] 255

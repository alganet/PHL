--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A bare __halt_compiler names no namespace
--FILE--
<?php
$cases = [
    'namespace __halt_compiler;',
    'namespace __HALT_COMPILER {}',
    'namespace __halt_compiler\A; echo __NAMESPACE__, "\n";',
    'namespace A\__halt_compiler; echo __NAMESPACE__, "\n";',
];
$dir = sys_get_temp_dir() . '/phl-haltcompns-' . getmypid();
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
namespace __halt_compiler; => [Parse error: syntax error, unexpected token "__halt_compiler", expecting "{" @2] 255
namespace __HALT_COMPILER {} => [Parse error: syntax error, unexpected token "__halt_compiler", expecting "{" @2] 255
namespace __halt_compiler\A; echo __NAMESPACE__, "\n"; => [__halt_compiler\A] 0
namespace A\__halt_compiler; echo __NAMESPACE__, "\n"; => [A\__halt_compiler] 0

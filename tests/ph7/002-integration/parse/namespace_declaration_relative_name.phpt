--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A namespace declared with a namespace-relative name is a syntax error
--FILE--
<?php
$cases = [
    'namespace NAMEspace\\xyz;',
    'namespace namespace\\a\\b { }',
    'namespace A\\namespace; echo __NAMESPACE__, "\\n";',
];
$dir = sys_get_temp_dir() . '/phl-nsrel-' . getmypid();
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
namespace NAMEspace\xyz; => [Parse error: syntax error, unexpected namespace-relative name "NAMEspace\xyz", expecting "{" @2] 255
namespace namespace\a\b { } => [Parse error: syntax error, unexpected namespace-relative name "namespace\a\b", expecting "{" @2] 255
namespace A\namespace; echo __NAMESPACE__, "\n"; => [A\namespace] 0

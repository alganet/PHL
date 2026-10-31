--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A use import may take a name declared in an earlier namespace block
--FILE--
<?php
$cases = [
    'namespace { class bar {} } namespace { use foo\bar; echo "accepted\n"; }',
    'namespace { function bar() {} } namespace { use function foo\bar; echo "accepted\n"; }',
    'namespace { const bar = 1; } namespace { use const foo\bar; echo "accepted\n"; }',
    'namespace x; class bar {} namespace x; use foo\bar; echo "accepted\n";',
    'namespace x; function bar() {} namespace x; use function foo\bar; echo "accepted\n";',
    'namespace { class bar {} use foo\bar; echo "accepted\n"; }',
    'namespace x; function bar() {} use function foo\bar; echo "accepted\n";',
];
$dir = sys_get_temp_dir() . '/phl-nsreset-' . getmypid();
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
namespace { class bar {} } namespace { use foo\bar; echo "accepted\n"; } => [accepted] 0
namespace { function bar() {} } namespace { use function foo\bar; echo "accepted\n"; } => [accepted] 0
namespace { const bar = 1; } namespace { use const foo\bar; echo "accepted\n"; } => [accepted] 0
namespace x; class bar {} namespace x; use foo\bar; echo "accepted\n"; => [accepted] 0
namespace x; function bar() {} namespace x; use function foo\bar; echo "accepted\n"; => [accepted] 0
namespace { class bar {} use foo\bar; echo "accepted\n"; } => [Fatal error: Cannot use foo\bar as bar because the name is already in use @2|Stack trace:|#0 {main}] 255
namespace x; function bar() {} use function foo\bar; echo "accepted\n"; => [Fatal error: Cannot use function foo\bar as bar because the name is already in use @2|Stack trace:|#0 {main}] 255

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A lone static opening a trait adaptation is a method name wanting its as
--FILE--
<?php
$cases = [
    'class R { use T { static } }',
    'class R { use T { static; } }',
    'class R { use T { static insteadof X; } }',
    'class R { use T { T1::f insteadof T2; T2::f as g; static } }',
    'class R { use T { self } }',
    'class R { use T { static::f as g; } }',
];
$dir = sys_get_temp_dir() . '/phl-tastatic-' . getmypid();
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
class R { use T { static } } => [Parse error: syntax error, unexpected token "}", expecting "as" @2] 255
class R { use T { static; } } => [Parse error: syntax error, unexpected token ";", expecting "as" @2] 255
class R { use T { static insteadof X; } } => [Parse error: syntax error, unexpected token "insteadof", expecting "as" @2] 255
class R { use T { T1::f insteadof T2; T2::f as g; static } } => [Parse error: syntax error, unexpected token "}", expecting "as" @2] 255
class R { use T { self } } => [Parse error: syntax error, unexpected token "}", expecting "::" @2] 255
class R { use T { static::f as g; } } => [Fatal error: Cannot use "static" as trait name, as it is reserved @2|Stack trace:|#0 {main}] 255

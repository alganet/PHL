--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A group use member may not be a fully qualified name
--FILE--
<?php
$cases = [
    'use Foo\\Bar\\{\\Baz};',
    'use Foo\\Bar\\{Baz, \\Qux};',
    'use Foo\\Bar\\{function \\f};',
    'use Foo\\Bar\\{\\Baz}; $x = ;',
    'use Foo\\Bar\\{Baz, function f, const C}; echo "ran\\n";',
];
$dir = sys_get_temp_dir() . '/phl-groupfq-' . getmypid();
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
use Foo\Bar\{\Baz}; => [Parse error: syntax error, unexpected fully qualified name "\Baz", expecting identifier or namespaced name or "function" or "const" @2] 255
use Foo\Bar\{Baz, \Qux}; => [Parse error: syntax error, unexpected fully qualified name "\Qux", expecting "}" @2] 255
use Foo\Bar\{function \f}; => [Parse error: syntax error, unexpected fully qualified name "\f", expecting identifier or namespaced name @2] 255
use Foo\Bar\{\Baz}; $x = ; => [Parse error: syntax error, unexpected fully qualified name "\Baz", expecting identifier or namespaced name or "function" or "const" @2] 255
use Foo\Bar\{Baz, function f, const C}; echo "ran\n"; => [ran] 0

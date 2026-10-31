--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A signature mismatch names a default constant as the compiler resolved it
--FILE--
<?php
$cases = [
    'namespace N; class A { function f($p = X) {} } class B extends A { function f() {} }',
    'namespace N; use const Foo\X as Y; class A { function f($p = Y) {} } class B extends A { function f() {} }',
    'use const Foo\X; class A { function f($p = X) {} } class B extends A { function f() {} }',
    'namespace N; class A { function f($p = \X, $q = Sub\X, $r = namespace\X) {} } class B extends A { function f() {} }',
    'namespace N; class A { function f($p = PHP_EOL, $q = true) {} } class B extends A { function f() {} }',
];
$dir = sys_get_temp_dir() . '/phl-defconst-' . getmypid();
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
namespace N; class A { function f($p = X) {} } class B extends A { function f() {} } => [Fatal error: Declaration of N\B::f() must be compatible with N\A::f($p = N\X) @2|Stack trace:|#0 {main}] 255
namespace N; use const Foo\X as Y; class A { function f($p = Y) {} } class B extends A { function f() {} } => [Fatal error: Declaration of N\B::f() must be compatible with N\A::f($p = Foo\X) @2|Stack trace:|#0 {main}] 255
use const Foo\X; class A { function f($p = X) {} } class B extends A { function f() {} } => [Fatal error: Declaration of B::f() must be compatible with A::f($p = Foo\X) @2|Stack trace:|#0 {main}] 255
namespace N; class A { function f($p = \X, $q = Sub\X, $r = namespace\X) {} } class B extends A { function f() {} } => [Fatal error: Declaration of N\B::f() must be compatible with N\A::f($p = X, $q = N\Sub\X, $r = N\X) @2|Stack trace:|#0 {main}] 255
namespace N; class A { function f($p = PHP_EOL, $q = true) {} } class B extends A { function f() {} } => [Fatal error: Declaration of N\B::f() must be compatible with N\A::f($p = N\PHP_EOL, $q = true) @2|Stack trace:|#0 {main}] 255

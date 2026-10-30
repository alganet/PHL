--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
__halt_compiler() in a braced namespace leaves the namespace's brace unclosed
--FILE--
<?php
$cases = [
    "namespace foo {\n    __halt_compiler();\nsome data the scanner never reads }\n",
    "namespace foo {\n    __halt_compiler(); }",
    "namespace foo { __halt_compiler(); }",
    "namespace foo {\nfunction f() {}\n__halt_compiler();\n",
    "namespace foo { function f() { __halt_compiler(); } }",
    "namespace foo { if (1) { __halt_compiler(); } }",
    "namespace foo; echo 'ran'; __halt_compiler(); {{{",
];
$dir = sys_get_temp_dir() . '/phl-halt-ns-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/'], [' @$1', ' @$1'], $l), $out), fn($l) => $l !== ''));
    echo addcslashes($src, "\n"), " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
namespace foo {\n    __halt_compiler();\nsome data the scanner never reads }\n => [Parse error: Unclosed '{' on line 2 @3] 255
namespace foo {\n    __halt_compiler(); } => [Parse error: Unclosed '{' on line 2 @3] 255
namespace foo { __halt_compiler(); } => [Parse error: Unclosed '{' @2] 255
namespace foo {\nfunction f() {}\n__halt_compiler();\n => [Parse error: Unclosed '{' on line 2 @4] 255
namespace foo { function f() { __halt_compiler(); } } => [Fatal error: __HALT_COMPILER() can only be used from the outermost scope @2] 255
namespace foo { if (1) { __halt_compiler(); } } => [Fatal error: __HALT_COMPILER() can only be used from the outermost scope @2] 255
namespace foo; echo 'ran'; __halt_compiler(); {{{ => [ran] 0

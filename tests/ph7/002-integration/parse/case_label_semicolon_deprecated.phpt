--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A case label closed by a semicolon is deprecated
--FILE--
<?php
$cases = [
    'switch (1) { case 1; echo "one\n"; }',
    'switch (2) { case 1: break; default; echo "default\n"; }',
    'switch (1): case 1; echo "alt\n"; endswitch;',
    "switch (1) {\n    case\n      1;\n        echo \"multi\\n\";\n}",
    'switch (1) { case 1: echo "colon\n"; default: }',
    'switch (1) { case 1; echo "x"; } $a = ;',
];
$dir = sys_get_temp_dir() . '/phl-casesemi-' . getmypid();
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
switch (1) { case 1; echo "one\n"; } => [Deprecated: Case statements followed by a semicolon (;) are deprecated, use a colon (:) instead @2|one] 0
switch (2) { case 1: break; default; echo "default\n"; } => [Deprecated: Case statements followed by a semicolon (;) are deprecated, use a colon (:) instead @2|default] 0
switch (1): case 1; echo "alt\n"; endswitch; => [Deprecated: Case statements followed by a semicolon (;) are deprecated, use a colon (:) instead @2|alt] 0
switch (1) {
    case
      1;
        echo "multi\n";
} => [Deprecated: Case statements followed by a semicolon (;) are deprecated, use a colon (:) instead @4|multi] 0
switch (1) { case 1: echo "colon\n"; default: } => [colon] 0
switch (1) { case 1; echo "x"; } $a = ; => [Parse error: syntax error, unexpected token ";" @2] 255

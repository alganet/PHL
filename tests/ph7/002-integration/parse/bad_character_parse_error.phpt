--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A byte php's scanner has no rule for is "unexpected character 0xNN"
--FILE--
<?php
$cases = [
    "\$a\x7Fb = 3;",
    "\$a\x01b = 3;",
    "\$a\x00b = 3;",
    "echo 1\x0c;",
    "echo 1;\x0c",
    "\x0b echo 1;",
    "\x0b",
    "namespace A; \x0b",
    "namespace A { \x0b }",
    "function f() { \x1b }",
    "echo 1; \x7f echo 2;",
    "echo 1;\x0c\n?>x",
    "echo bin2hex('a\x0bb'), \"\x0c\" === chr(12) ? ' ff' : ' no', \"\\n\";",
    "try { eval(\"\\\$a\\x7Fb = 3;\"); } catch (ParseError \$e) { echo \$e->getMessage(), \"\\n\"; }",
];
$dir = sys_get_temp_dir() . '/phl-badchar-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/'], [' @$1', ' @$1'], $l), $out), fn($l) => $l !== ''));
    echo addcslashes($src, "\0..\37\177"), " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
$a\177b = 3; => [Parse error: syntax error, unexpected character 0x7F @2] 255
$a\001b = 3; => [Parse error: syntax error, unexpected character 0x01 @2] 255
$a\000b = 3; => [Parse error: syntax error, unexpected character 0x00 @2] 255
echo 1\f; => [Parse error: syntax error, unexpected character 0x0C, expecting "," or ";" @2] 255
echo 1;\f => [Parse error: syntax error, unexpected character 0x0C, expecting end of file @2] 255
\v echo 1; => [Parse error: syntax error, unexpected character 0x0B, expecting end of file @2] 255
\v => [Parse error: syntax error, unexpected character 0x0B, expecting end of file @2] 255
namespace A; \v => [Parse error: syntax error, unexpected character 0x0B, expecting end of file @2] 255
namespace A { \v } => [Parse error: syntax error, unexpected character 0x0B @2] 255
function f() { \033 } => [Parse error: syntax error, unexpected character 0x1B @2] 255
echo 1; \177 echo 2; => [Parse error: syntax error, unexpected character 0x7F, expecting end of file @2] 255
echo 1;\f\n?>x => [Parse error: syntax error, unexpected character 0x0C, expecting end of file @2] 255
echo bin2hex('a\vb'), "\f" === chr(12) ? ' ff' : ' no', "\n"; => [610b62 ff] 0
try { eval("\$a\x7Fb = 3;"); } catch (ParseError $e) { echo $e->getMessage(), "\n"; } => [syntax error, unexpected character 0x7F] 0

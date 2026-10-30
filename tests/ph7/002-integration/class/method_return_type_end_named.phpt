--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A method signature with neither body nor ; names the token where its return type ends
--FILE--
<?php
$cases = [
    'interface I { public function f(): void ? }',
    'interface I { public function f(): void [ }',
    'interface I { public function f(): void & }',
    'interface I { public function f(): ?(A&B) }',
    'interface I { public function f(): A|B & }',
    'interface I { public function f(): A&B| }',
    'interface I { public function f(): A|(B&C)| }',
    'interface I { public function f(): \A\B $x }',
    'interface I { public function f(): int }',
];
$dir = sys_get_temp_dir() . '/phl-rettypeend-' . getmypid();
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
interface I { public function f(): void ? } => [Parse error: syntax error, unexpected token "?", expecting ";" or "{" @2] 255
interface I { public function f(): void [ } => [Parse error: syntax error, unexpected token "[", expecting ";" or "{" @2] 255
interface I { public function f(): void & } => [Parse error: syntax error, unexpected token "}" @2] 255
interface I { public function f(): ?(A&B) } => [Parse error: syntax error, unexpected token "(" @2] 255
interface I { public function f(): A|B & } => [Parse error: syntax error, unexpected token "&", expecting ";" or "{" @2] 255
interface I { public function f(): A&B| } => [Parse error: syntax error, unexpected token "|", expecting ";" or "{" @2] 255
interface I { public function f(): A|(B&C)| } => [Parse error: syntax error, unexpected token "}" @2] 255
interface I { public function f(): \A\B $x } => [Parse error: syntax error, unexpected variable "$x", expecting ";" or "{" @2] 255
interface I { public function f(): int } => [Parse error: syntax error, unexpected token "}", expecting ";" or "{" @2] 255

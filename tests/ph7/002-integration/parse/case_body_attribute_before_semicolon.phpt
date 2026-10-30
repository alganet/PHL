--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group before an empty statement in a case body is refused like anywhere else
--FILE--
<?php
switch (1) { case 1: echo 1;; echo 2; ; default: echo 3, "\n"; }
$cases = [
    'switch ($a) { case 1: echo 1; #[A] ; default: }',
    'switch ($a): case 1: echo 1; #[A] ; endswitch;',
    'switch ($a) { case 1: echo 1; #[A] #[B] ; }',
    'switch ($a) { case 1: #[A] ; }',
];
$dir = sys_get_temp_dir() . '/phl-caseattr-' . getmypid();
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
123
switch ($a) { case 1: echo 1; #[A] ; default: } => [Parse error: syntax error, unexpected token ";" @2] 255
switch ($a): case 1: echo 1; #[A] ; endswitch; => [Parse error: syntax error, unexpected token ";" @2] 255
switch ($a) { case 1: echo 1; #[A] #[B] ; } => [Parse error: syntax error, unexpected token ";" @2] 255
switch ($a) { case 1: #[A] ; } => [Parse error: syntax error, unexpected token ";" @2] 255

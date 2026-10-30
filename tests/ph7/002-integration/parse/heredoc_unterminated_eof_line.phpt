--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A heredoc the input ends in is refused on the last line
--FILE--
<?php
$cases = [
    "echo <<<END\n",
    "echo <<<END\nabc\n",
    "echo <<<END\nabc\n\n\n",
    "echo <<<END\n\n\n",
    "echo <<<'END'\na\nb",
    "echo <<<END\n\$x\n\n",
];
$dir = sys_get_temp_dir() . '/phl-hdeof-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace('/ in \S+ on line (\d+)/', ' @$1', $l), $out), fn($l) => $l !== ''));
    echo json_encode($src), " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
"echo <<<END\n" => [Parse error: syntax error, unexpected end of file @3] 255
"echo <<<END\nabc\n" => [Parse error: syntax error, unexpected end of file, expecting variable or heredoc end or "${" or "{$" @4] 255
"echo <<<END\nabc\n\n\n" => [Parse error: syntax error, unexpected end of file, expecting variable or heredoc end or "${" or "{$" @6] 255
"echo <<<END\n\n\n" => [Parse error: syntax error, unexpected end of file, expecting variable or heredoc end or "${" or "{$" @5] 255
"echo <<<'END'\na\nb" => [Parse error: syntax error, unexpected end of file, expecting variable or heredoc end or "${" or "{$" @4] 255
"echo <<<END\n$x\n\n" => [Parse error: syntax error, unexpected end of file @5] 255

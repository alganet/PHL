--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
-l with no file lints the script piped on stdin as "Standard input code"
--SKIPIF--
<?php if (stripos(PHP_OS, 'WIN') === 0) { echo "skip needs proc_open to feed a child's stdin (PHL has none on Windows)"; } ?>
--FILE--
<?php
// With no file argument, -l lints the script piped on stdin and names it
// "Standard input code".
$exe = getenv('PHPT_TARGET_EXECUTABLE') ?: PHP_BINARY;
function lint(string $exe, string $in): void {
    $p = proc_open([$exe, '-n', '-d', 'display_errors=1', '-d', 'log_errors=0', '-l'],
        [0 => ['pipe', 'r'], 1 => ['pipe', 'w'], 2 => ['pipe', 'w']], $pipes);
    fwrite($pipes[0], $in);
    fclose($pipes[0]);
    $out = stream_get_contents($pipes[1]);
    $err = stream_get_contents($pipes[2]);
    fclose($pipes[1]);
    fclose($pipes[2]);
    echo $out, $err, 'exit=', proc_close($p), "\n";
}
lint($exe, "<?php echo 1;\n");
lint($exe, "<?php echo 1 2;\n");
lint($exe, '');
--EXPECT--
No syntax errors detected in Standard input code
exit=0

Parse error: syntax error, unexpected integer "2", expecting "," or ";" in Standard input code on line 1
Errors parsing Standard input code
exit=255
No syntax errors detected in Standard input code
exit=0

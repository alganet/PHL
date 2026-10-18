--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
stdin code is "Standard input code" and its __DIR__ is the working directory
--SKIPIF--
<?php if (stripos(PHP_OS, 'WIN') === 0) { echo "skip needs proc_open to feed a child's stdin (PHL has none on Windows)"; } ?>
--FILE--
<?php
// A script read from stdin is "Standard input code" -- in __FILE__ and in a
// diagnostic's location -- where -r code is "Command line code"; either one's
// __DIR__ is the working directory it was compiled in.
$exe = getenv('PHPT_TARGET_EXECUTABLE') ?: PHP_BINARY;
function run(array $cmd, string $in): string {
    $p = proc_open($cmd, [0 => ['pipe', 'r'], 1 => ['pipe', 'w'], 2 => ['pipe', 'w']], $pipes);
    fwrite($pipes[0], $in);
    fclose($pipes[0]);
    $out = stream_get_contents($pipes[1]);
    stream_get_contents($pipes[2]);
    fclose($pipes[1]);
    fclose($pipes[2]);
    proc_close($p);
    return str_replace("\r\n", "\n", $out);
}
$ini = ['-n', '-d', 'display_errors=1', '-d', 'log_errors=0', '-d', 'error_reporting=-1'];
$body = 'echo __FILE__, "\n"; var_dump(__DIR__ === getcwd()); chdir(".."); var_dump(__DIR__ === getcwd());';
echo run(array_merge([$exe], $ini), "<?php\n$body undefined_fn();\n");
echo run(array_merge([$exe], $ini, ['-r', "$body undefined_fn();"]), '');
--EXPECT--
Standard input code
bool(true)
bool(false)

Fatal error: Uncaught Error: Call to undefined function undefined_fn() in Standard input code:2
Stack trace:
#0 {main}
  thrown in Standard input code on line 2
Command line code
bool(true)
bool(false)

Fatal error: Uncaught Error: Call to undefined function undefined_fn() in Command line code:1
Stack trace:
#0 {main}
  thrown in Command line code on line 1

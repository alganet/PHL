--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
-l lints every file argument and exits with the last failure's status
--FILE--
<?php
// -l lints every file argument up to a `--`, each on its own, and exits with
// the LAST failure's status: 1 for a file it cannot open, 255 for one that does
// not parse. -r after -l is refused; -l after -r is ignored.
$phl = realpath(getenv('PHPT_TARGET_EXECUTABLE') ?: PHP_BINARY);
chdir(sys_get_temp_dir());
$p = 'phl_lintall_' . getmypid() . '_';
file_put_contents($p . 'ok.php', "<?php echo 1;\n");
file_put_contents($p . 'bad.php', "<?php echo 1 2;\n");
file_put_contents($p . 'ext.php', "<?php class A extends Missing {}\n");
function lint(string $phl, string $args): void {
    $fp = popen('"' . $phl . '" -n -d display_errors=1 -d log_errors=0 ' . $args . ' 2>&1', 'r');
    $o = stream_get_contents($fp);
    $rc = pclose($fp);
    echo str_replace([getmypid(), "\r\n"], ['PID', "\n"], $o), "exit=$rc\n===\n";
}
lint($phl, "-l {$p}ok.php {$p}bad.php {$p}ok.php {$p}missing.php");
lint($phl, "-l {$p}missing.php {$p}ok.php");
lint($phl, "-l {$p}bad.php {$p}ok.php");
lint($phl, "-l {$p}ok.php -- {$p}bad.php");
lint($phl, "-l {$p}ext.php {$p}ext.php");
lint($phl, "-l -r \"echo 1;\"");
lint($phl, "-r \"echo 7;\" -l");
foreach (['ok', 'bad', 'ext'] as $f) {
    unlink($p . $f . '.php');
}
--EXPECT--
No syntax errors detected in phl_lintall_PID_ok.php

Parse error: syntax error, unexpected integer "2", expecting "," or ";" in phl_lintall_PID_bad.php on line 1
Errors parsing phl_lintall_PID_bad.php
No syntax errors detected in phl_lintall_PID_ok.php
Could not open input file: phl_lintall_PID_missing.php
exit=1
===
Could not open input file: phl_lintall_PID_missing.php
No syntax errors detected in phl_lintall_PID_ok.php
exit=1
===

Parse error: syntax error, unexpected integer "2", expecting "," or ";" in phl_lintall_PID_bad.php on line 1
Errors parsing phl_lintall_PID_bad.php
No syntax errors detected in phl_lintall_PID_ok.php
exit=255
===
No syntax errors detected in phl_lintall_PID_ok.php
exit=0
===
No syntax errors detected in phl_lintall_PID_ext.php
No syntax errors detected in phl_lintall_PID_ext.php
exit=0
===
Either execute direct code, process stdin or use a file.
exit=1
===
7exit=0
===

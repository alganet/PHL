--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A catch of a scope word loses to a syntax error after it
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-catch-bad-' . getmypid();
@mkdir($dir);

$cases = [
    'try {} catch (self $e) {} function g( }',
    'try {} catch (\\self $e) { 1 1; }',
    'try {} catch (A | static $e) {} $x = ;',
    'try {} catch (self $e) {}',
    'try {} catch (A | \\parent $e) {}',
];

$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    $rc = 0;
    exec(escapeshellarg(PHP_BINARY) . ' -l ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    $verdict = 'accepted';
    if (preg_match('/(?:Fatal|Parse) error: +(.*) in .* on line (\d+)/', implode("\n", $out), $m)) {
        $verdict = $m[1] . ' (line ' . $m[2] . ')';
    }
    echo $src, "\n    ", $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
try {} catch (self $e) {} function g( }
    Unclosed '(' does not match '}' (line 2)
try {} catch (\self $e) { 1 1; }
    syntax error, unexpected integer "1" (line 2)
try {} catch (A | static $e) {} $x = ;
    syntax error, unexpected token ";" (line 2)
try {} catch (self $e) {}
    Bad class name in the catch statement (line 2)
try {} catch (A | \parent $e) {}
    '\parent' is an invalid class name (line 2)

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A declare value that is no literal is refused for every directive, and literals joined by . are one
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-declare-literal-' . getmypid();
@mkdir($dir);

$cases = [
    'declare(a = 1 + 2);',
    'declare(a = -1);',
    'declare(a = true);',
    'declare(a = FOO);',
    'declare(a = $x);',
    'declare(a = "a$x");',
    'declare(a = [1]);',
    'declare(a = "x" . "y");',
    'declare(a = (1) . (2));',
    'declare(a = $x, encoding = $y);',
    'declare(encoding = 1 + 1);',
    'declare(a = $x, strict_types = 1) {}',
    'declare(strict_types = $x);',
    'declare(strict_types = 1 . 0);',
    'declare(strict_types = (0x1)); echo "strict";',
    'declare(strict_types = 0_1); echo "strict";',
];

$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    $rc = 0;
    exec(escapeshellarg(PHP_BINARY) . ' ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    $verdict = trim(implode(' ', $out));
    if (preg_match('/(Warning|Fatal error|Parse error): +(.*) in .* on line (\d+)/', $verdict, $m)) {
        $verdict = $m[1] . ': ' . $m[2] . ' (line ' . $m[3] . ')';
    }
    echo $src, "\n    ", $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);

$ticks = 0;
register_tick_function(function () use (&$ticks) { $ticks++; });
declare(ticks = "2" . "") { $a = 1; $b = 2; $c = 3; }
echo "ticks: ", $ticks, "\n";
--EXPECT--
declare(a = 1 + 2);
    Fatal error: declare(a) value must be a literal (line 2)
declare(a = -1);
    Fatal error: declare(a) value must be a literal (line 2)
declare(a = true);
    Fatal error: declare(a) value must be a literal (line 2)
declare(a = FOO);
    Fatal error: declare(a) value must be a literal (line 2)
declare(a = $x);
    Fatal error: declare(a) value must be a literal (line 2)
declare(a = "a$x");
    Fatal error: declare(a) value must be a literal (line 2)
declare(a = [1]);
    Fatal error: declare(a) value must be a literal (line 2)
declare(a = "x" . "y");
    Warning: Unsupported declare 'a' (line 2)
declare(a = (1) . (2));
    Warning: Unsupported declare 'a' (line 2)
declare(a = $x, encoding = $y);
    Fatal error: Encoding must be a literal (line 2)
declare(encoding = 1 + 1);
    Fatal error: Encoding must be a literal (line 2)
declare(a = $x, strict_types = 1) {}
    Fatal error: declare(a) value must be a literal (line 2)
declare(strict_types = $x);
    Fatal error: declare(strict_types) value must be a literal (line 2)
declare(strict_types = 1 . 0);
    Fatal error: strict_types declaration must have 0 or 1 as its value (line 2)
declare(strict_types = (0x1)); echo "strict";
    strict
declare(strict_types = 0_1); echo "strict";
    strict
ticks: 1

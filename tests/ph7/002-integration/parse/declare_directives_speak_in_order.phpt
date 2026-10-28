--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A declare's directives speak in php's order, and an encoding wants to be the first statement
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-declare-order-' . getmypid();
@mkdir($dir);

$cases = [
    'declare(a = 1, b = 2, strict_types = 1) {}',
    'echo 1; declare(a = 1, strict_types = 1);',
    'declare(a = 1, encoding = "x", strict_types = 1) {}',
    'declare(a = $x, encoding = "x");',
    'declare(strict_types = 1, a = 1) {}',
    'echo 1; declare(encoding = "x");',
    '; declare(encoding = "x");',
    'declare(ticks = 1); ?><?php declare(encoding = "x");',
    'declare(ticks = 1) ?><?php declare(encoding = "x");',
    'function f() { declare(encoding = "x"); }',
    'declare(ticks = 1) { declare(encoding = "x"); }',
    'namespace A; declare(encoding = "x");',
    '?>x<?php declare(encoding = "x");',
    '?>x<?php declare(strict_types = 1);',
    '; declare(strict_types = 1);',
];

$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    $rc = 0;
    exec(escapeshellarg(PHP_BINARY) . ' ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    echo $src, "\n";
    preg_match_all('/(Warning|Fatal error): +(.*) in \S+ on line (\d+)/', implode("\n", $out), $m, PREG_SET_ORDER);
    foreach ($m as $hit) {
        echo "    ", $hit[1], ': ', $hit[2], "\n";
    }
    if (!$m) {
        echo "    accepted\n";
    }
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
declare(a = 1, b = 2, strict_types = 1) {}
    Warning: Unsupported declare 'a'
    Warning: Unsupported declare 'b'
    Fatal error: strict_types declaration must not use block mode
echo 1; declare(a = 1, strict_types = 1);
    Warning: Unsupported declare 'a'
    Fatal error: strict_types declaration must be the very first statement in the script
declare(a = 1, encoding = "x", strict_types = 1) {}
    Warning: declare(encoding=...) ignored because Zend multibyte feature is turned off by settings
    Warning: Unsupported declare 'a'
    Fatal error: strict_types declaration must not use block mode
declare(a = $x, encoding = "x");
    Warning: declare(encoding=...) ignored because Zend multibyte feature is turned off by settings
    Fatal error: declare(a) value must be a literal
declare(strict_types = 1, a = 1) {}
    Fatal error: strict_types declaration must not use block mode
echo 1; declare(encoding = "x");
    Warning: declare(encoding=...) ignored because Zend multibyte feature is turned off by settings
    Fatal error: Encoding declaration pragma must be the very first statement in the script
; declare(encoding = "x");
    Warning: declare(encoding=...) ignored because Zend multibyte feature is turned off by settings
    Fatal error: Encoding declaration pragma must be the very first statement in the script
declare(ticks = 1); ?><?php declare(encoding = "x");
    Warning: declare(encoding=...) ignored because Zend multibyte feature is turned off by settings
    Fatal error: Encoding declaration pragma must be the very first statement in the script
declare(ticks = 1) ?><?php declare(encoding = "x");
    Warning: declare(encoding=...) ignored because Zend multibyte feature is turned off by settings
function f() { declare(encoding = "x"); }
    Warning: declare(encoding=...) ignored because Zend multibyte feature is turned off by settings
    Fatal error: Encoding declaration pragma must be the very first statement in the script
declare(ticks = 1) { declare(encoding = "x"); }
    Warning: declare(encoding=...) ignored because Zend multibyte feature is turned off by settings
    Fatal error: Encoding declaration pragma must be the very first statement in the script
namespace A; declare(encoding = "x");
    Warning: declare(encoding=...) ignored because Zend multibyte feature is turned off by settings
    Fatal error: Encoding declaration pragma must be the very first statement in the script
?>x<?php declare(encoding = "x");
    Warning: declare(encoding=...) ignored because Zend multibyte feature is turned off by settings
    Fatal error: Encoding declaration pragma must be the very first statement in the script
?>x<?php declare(strict_types = 1);
    Fatal error: strict_types declaration must be the very first statement in the script
; declare(strict_types = 1);
    accepted

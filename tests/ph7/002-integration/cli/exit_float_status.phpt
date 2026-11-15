--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
POLICY DIVERGENCE the scope policy: a fractional float exit() status is PHL's TypeError (PHL half)
--DESCRIPTION--
A float exit() status that is integral and in the int range is the status;
one beyond the int range (INF included) becomes the string php prints, and
NAN does too after php's warning. php truncates a fractional one in range
behind its "loses precision" deprecation; PHL targets php's non-deprecated
surface (the scope policy) and refuses it as the TypeError it implies.
--SKIPIF--
<?php
if (function_exists('zend_version')) {
    echo "skip PHL half of the twin pair; php's behaviour is in the _zend twin";
}
if (PHP_OS == 'WINNT') { echo 'skip the cases are run through a POSIX shell'; }
?>
--FILE--
<?php
$bin = getenv('PHPT_TARGET_EXECUTABLE');
$bin = realpath($bin) ?: $bin;
$cases = ['exit(3.0);', 'exit(9.2e18);', 'exit(9.3e18);', 'exit(1e30);', 'exit(-1e30);', 'exit(INF);',
    'exit(-INF);', 'exit(PHP_INT_MAX + 1);', 'exit(NAN);', 'exit(2.5);', 'die(-0.5);'];
foreach ($cases as $code) {
    exec('"' . $bin . '" -n -d display_errors=1 -d log_errors=0 -d html_errors=0 -r ' . escapeshellarg($code) . ' 2>&1', $out, $rc);
    $text = trim(implode(' ', $out));
    if (preg_match('/^(Fatal error: Uncaught TypeError: [^.]*?given)/', $text, $m)) {
        $text = $m[1];
    }
    echo rtrim("$code [$rc] $text"), "\n";
    $out = [];
}
?>
--EXPECT--
exit(3.0); [3]
exit(9.2e18); [0]
exit(9.3e18); [0] 9.3E+18
exit(1e30); [0] 1.0E+30
exit(-1e30); [0] -1.0E+30
exit(INF); [0] INF
exit(-INF); [0] -INF
exit(PHP_INT_MAX + 1); [0] 9.2233720368548E+18
exit(NAN); [0] Warning: unexpected NAN value was coerced to string in Command line code on line 1 NAN
exit(2.5); [255] Fatal error: Uncaught TypeError: exit(): Argument #1 ($status) must be of type string|int, float given
die(-0.5); [255] Fatal error: Uncaught TypeError: exit(): Argument #1 ($status) must be of type string|int, float given
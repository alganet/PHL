--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
__halt_compiler() may end on the close tag, and its offset counts past it
--DESCRIPTION--
php takes the close tag as `__halt_compiler()`'s statement end as readily as a
`;`, and __COMPILER_HALT_OFFSET__ then points past the tag and the one newline it
swallows. This engine wanted the `;` and answered "unexpected end of file".
--FILE--
<?php
/* `__halt_compiler()` may end on the close tag instead of `;`, and the data then
 * starts past the tag and the one newline it swallows -- which is where
 * __COMPILER_HALT_OFFSET__ points. */
$d = sys_get_temp_dir() . '/phlt-haltt-' . getmypid();
@mkdir($d);
$head = '<?php echo __COMPILER_HALT_OFFSET__, ":", file_get_contents(__FILE__, false, null, __COMPILER_HALT_OFFSET__), "\n"; ';
$cases = [
    'tag, newline'      => $head . "__halt_compiler() ?>\nDATA",
    'tag, CRLF'         => $head . "__halt_compiler()?>\r\nDATA",
    'tag, no newline'   => $head . "__halt_compiler()   ?>DATA",
    'semicolon'         => $head . "__halt_compiler(); DATA",
    'in a function'     => '<?php function f() { __halt_compiler() ?>x',
];
foreach ($cases as $name => $src) {
    $f = "$d/case.php";
    file_put_contents($f, $src);
    $out = shell_exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 ' . escapeshellarg($f) . ' 2>&1');
    $out = str_replace([$f, strtr($f, '/', '\\')], 'FILE', (string)$out);
    echo "$name: ", trim(preg_replace('/\s+/', ' ', $out)), "\n";
    unlink($f);
}
rmdir($d);
?>
--EXPECT--
tag, newline: 137:DATA
tag, CRLF: 137:DATA
tag, no newline: 138:DATA
semicolon: 134: DATA
in a function: Fatal error: __HALT_COMPILER() can only be used from the outermost scope in FILE on line 1

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure's use list refuses $this, a name imported twice and a parameter's name
--DESCRIPTION--
php compiles a closure's `use` list with four refusals: `$this` ("Cannot use
$this as lexical variable"), an auto-global, a name imported twice, and -- once
the list is read, on the line of its first import -- a name a parameter already
has. This engine refused only the auto-global, and ran the other three.
--FILE--
<?php
/* php's compile fatals for a closure's `use` list, in the order it asks them:
 * $this, an auto-global, a name imported twice -- each as the import is read --
 * and, once the list is read, a name a parameter already has (on the line where
 * the list's first import is). */
$d = sys_get_temp_dir() . '/phlt-cuse-' . getmypid();
@mkdir($d);
$cases = [
    'this'           => '$x = function() use ($this) {};',
    'this by ref'    => '$x = function() use (&$this) {};',
    'auto-global'    => '$x = function() use ($_GET) {};',
    'twice'          => '$x = function() use ($a, $a) {};',
    'parameter'      => '$x = function($a) use ($a) {};',
    'twice first'    => '$x = function($a) use ($a, $a) {};',
    'parameter line' => "\$x = function(\$a)\n use (\n\$q,\n \$a) {};",
    'fine'           => '$x = function($b) use ($a, &$c) { return $c; }; echo "ran\n";',
];
foreach ($cases as $name => $code) {
    $f = "$d/case.php";
    file_put_contents($f, "<?php\n$code\n");
    $out = shell_exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 ' . escapeshellarg($f) . ' 2>&1');
    $out = str_replace([$f, strtr($f, '/', '\\')], 'FILE', (string)$out);
    echo "$name: ", trim(preg_replace('/\s+/', ' ', $out)), "\n";
    unlink($f);
}
rmdir($d);
?>
--EXPECT--
this: Fatal error: Cannot use $this as lexical variable in FILE on line 2 Stack trace: #0 {main}
this by ref: Fatal error: Cannot use $this as lexical variable in FILE on line 2 Stack trace: #0 {main}
auto-global: Fatal error: Cannot use auto-global as lexical variable in FILE on line 2 Stack trace: #0 {main}
twice: Fatal error: Cannot use variable $a twice in FILE on line 2 Stack trace: #0 {main}
parameter: Fatal error: Cannot use lexical variable $a as a parameter name in FILE on line 2 Stack trace: #0 {main}
twice first: Fatal error: Cannot use variable $a twice in FILE on line 2 Stack trace: #0 {main}
parameter line: Fatal error: Cannot use lexical variable $a as a parameter name in FILE on line 4 Stack trace: #0 {main}
fine: Warning: Undefined variable $a in FILE on line 2 ran

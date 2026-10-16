--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A variable in a constant expression is "Constant expression contains invalid operations"
--DESCRIPTION--
php refuses a variable -- or a double-quoted string or heredoc that interpolates
one -- in every constant expression: a global or class constant, a parameter or
property default, an enum case value, an attribute argument. This engine
compiled the variable and ran, reading it (as null) when the value was needed.
--FILE--
<?php
/* A variable -- or a string that interpolates one -- has no place in a constant
 * expression, and php refuses it at compile time wherever one is written. A
 * static closure's own body is runtime code, and a nowdoc interpolates nothing. */
$d = sys_get_temp_dir() . '/phlt-cexpr-' . getmypid();
@mkdir($d);
$cases = [
    'global const'      => 'const A = $x;',
    'class const'       => 'class A { const B = 1 + $x; }',
    'parameter default' => 'function f($a = $b) {}',
    'property default'  => 'class A { public $p = [$x]; }',
    'enum case'         => 'enum E: int { case A = $x; }',
    'attribute'         => '#[Attr($x)] function f() {}',
    'interpolated'      => 'const A = "a$x";',
    'heredoc'           => "const A = <<<E\n\$x\nE;",
    'escaped dollar'    => 'const A = "a\$x"; echo A, "\n";',
    'nowdoc'            => "const A = <<<'E'\n\$x\nE;\necho A, \"\\n\";",
    'static closure'    => 'const A = [static function($q) { return $q; }]; echo "ran\n";',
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
global const: Fatal error: Constant expression contains invalid operations in FILE on line 2 Stack trace: #0 {main}
class const: Fatal error: Constant expression contains invalid operations in FILE on line 2 Stack trace: #0 {main}
parameter default: Fatal error: Constant expression contains invalid operations in FILE on line 2 Stack trace: #0 {main}
property default: Fatal error: Constant expression contains invalid operations in FILE on line 2 Stack trace: #0 {main}
enum case: Fatal error: Constant expression contains invalid operations in FILE on line 2 Stack trace: #0 {main}
attribute: Fatal error: Constant expression contains invalid operations in FILE on line 2 Stack trace: #0 {main}
interpolated: Fatal error: Constant expression contains invalid operations in FILE on line 2 Stack trace: #0 {main}
heredoc: Fatal error: Constant expression contains invalid operations in FILE on line 2 Stack trace: #0 {main}
escaped dollar: a$x
nowdoc: $x
static closure: ran

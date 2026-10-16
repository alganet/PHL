--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
void or never as a property's or class constant's type names the member
--DESCRIPTION--
php refuses `void` and `never` as a property's type with "Property A::$v cannot
have type void" and as a class constant's with "Class constant A::X cannot have
type never", and asks whether `?void` is standalone before that. This engine said
"void cannot be used here", "never cannot be used as a parameter type" for both
member kinds, and named the position ahead of `?void`.
--FILE--
<?php
/* `void` and `never` are return-only types: as a property's or a class constant's
 * type php names the member in its refusal -- after `?void`'s own "standalone"
 * sentence, which it asks first. */
$d = sys_get_temp_dir() . '/phlt-mtype-' . getmypid();
@mkdir($d);
$cases = [
    'property void'        => 'class A { public void $v; }',
    'static property never'=> 'class A { public static never $n; }',
    'readonly property'    => 'trait T { public readonly void $v; }',
    'class constant void'  => 'class A { const void X = 1; }',
    'class constant never' => 'interface I { const never X = 1; }',
    'nullable void'        => 'class A { public ?void $v; }',
    'parameter never'      => 'function f(never $x) {}',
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
property void: Fatal error: Property A::$v cannot have type void in FILE on line 2 Stack trace: #0 {main}
static property never: Fatal error: Property A::$n cannot have type never in FILE on line 2 Stack trace: #0 {main}
readonly property: Fatal error: Property T::$v cannot have type void in FILE on line 2 Stack trace: #0 {main}
class constant void: Fatal error: Class constant A::X cannot have type void in FILE on line 2 Stack trace: #0 {main}
class constant never: Fatal error: Class constant I::X cannot have type never in FILE on line 2 Stack trace: #0 {main}
nullable void: Fatal error: Void can only be used as a standalone type in FILE on line 2 Stack trace: #0 {main}
parameter never: Fatal error: never cannot be used as a parameter type in FILE on line 2 Stack trace: #0 {main}

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word naming a class, interface, trait, enum or alias is refused by kind
--DESCRIPTION--
php refuses `bool`, `int`, `float`, `string`, `null`, `true`, `false`, `void`,
`never`, `iterable`, `object`, `mixed`, `self`, `parent` and `static` as a name:
"Cannot use "int" as a class name as it is reserved", or "as an interface name",
"as a trait name", "as an enum name". class_alias() refuses one as "a class
alias", quoting the lowercased name, as an uncatchable fatal. This engine
answered a parse error for the words it lexes as keywords, said "a class name"
for every kind, refused nothing for an interface or a trait, and let an alias
through.
--FILE--
<?php
/* php's scanner hands `int`, `self`, `object`... over as identifiers and its
 * compiler refuses them as names, for every kind of declaration and for an alias,
 * naming the kind. */
$d = sys_get_temp_dir() . '/phlt-rname-' . getmypid();
@mkdir($d);
$cases = [
    'class self'     => 'class self {}',
    'class Parent'   => 'class Parent {}',
    'class int'      => 'class int {}',
    'class OBJECT'   => 'class OBJECT {}',
    'interface int'  => 'interface int {}',
    'interface null' => 'interface null {}',
    'trait string'   => 'trait string {}',
    'trait mixed'    => 'trait mixed {}',
    'enum bool'      => 'enum bool {}',
    'enum void'      => 'enum void {}',
    'alias'          => 'class Foo {} class_alias("Foo", "\\\\Iterable");',
    'alias in fn'    => 'function f() { class_alias("Foo", "float"); } class Foo {} f();',
    'fine'           => 'class Integer {} enum E { case A; } class Foo {} var_dump(class_alias("Foo", "Bar"));',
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
class self: Fatal error: Cannot use "self" as a class name as it is reserved in FILE on line 2 Stack trace: #0 {main}
class Parent: Fatal error: Cannot use "Parent" as a class name as it is reserved in FILE on line 2 Stack trace: #0 {main}
class int: Fatal error: Cannot use "int" as a class name as it is reserved in FILE on line 2 Stack trace: #0 {main}
class OBJECT: Fatal error: Cannot use "OBJECT" as a class name as it is reserved in FILE on line 2 Stack trace: #0 {main}
interface int: Fatal error: Cannot use "int" as an interface name as it is reserved in FILE on line 2 Stack trace: #0 {main}
interface null: Fatal error: Cannot use "null" as an interface name as it is reserved in FILE on line 2 Stack trace: #0 {main}
trait string: Fatal error: Cannot use "string" as a trait name as it is reserved in FILE on line 2 Stack trace: #0 {main}
trait mixed: Fatal error: Cannot use "mixed" as a trait name as it is reserved in FILE on line 2 Stack trace: #0 {main}
enum bool: Fatal error: Cannot use "bool" as an enum name as it is reserved in FILE on line 2 Stack trace: #0 {main}
enum void: Fatal error: Cannot use "void" as an enum name as it is reserved in FILE on line 2 Stack trace: #0 {main}
alias: Fatal error: Cannot use "iterable" as a class alias as it is reserved in FILE on line 2 Stack trace: #0 FILE(2): class_alias() #1 {main}
alias in fn: Fatal error: Cannot use "float" as a class alias as it is reserved in FILE on line 2 Stack trace: #0 FILE(2): class_alias() #1 FILE(2): f() #2 {main}
fine: bool(true)

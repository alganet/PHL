--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Extending or implementing a declared name of the wrong kind is php's own refusal
--DESCRIPTION--
`class A extends T` over a trait ran here (the trait taken as a base), and over an
interface was "Nonexistent base class"; `implements` of a class, a trait or an enum
was "Nonexistent base interface". php says what the name IS: "Class A cannot
extend trait T" / "... interface I", and "A cannot implement stdClass - it is not
an interface" -- an interface extending a class included.
--FILE--
<?php
/* A class may extend only a class, and implement (or, as an interface, extend)
 * only interfaces: a name that IS declared, but as the wrong kind, is php's own
 * compile fatal for that kind -- not the one for a missing name. */
$d = sys_get_temp_dir() . '/phlt-clink-' . getmypid();
@mkdir($d);
$cases = [
    'extends trait'          => 'trait T {} class A extends T {}',
    'extends interface'      => "interface I {}\nclass A\n extends I {}",
    'extends internal iface' => 'class A extends Countable {}',
    'implements class'       => 'class A implements stdClass {}',
    'implements trait'       => 'trait T {} class A implements T {}',
    'implements enum'        => 'enum E {} class A implements E {}',
    'second of a list'       => 'interface I {} class A implements I, stdClass {}',
    'interface extends class'=> 'interface I extends stdClass {}',
    'anonymous'              => '$o = new class extends ArrayAccess {};',
    'fine'                   => 'interface I {} class B {} class A extends B implements I {} echo "ran\n";',
];
foreach ($cases as $name => $code) {
    $f = "$d/case.php";
    file_put_contents($f, "<?php\n$code\n");
    $out = shell_exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 ' . escapeshellarg($f) . ' 2>&1');
    $out = str_replace([$f, strtr($f, '/', '\\'), "\0"], ['FILE', 'FILE', ''], (string)$out);
    echo "$name: ", trim(preg_replace('/\s+/', ' ', $out)), "\n";
    unlink($f);
}
rmdir($d);
?>
--EXPECT--
extends trait: Fatal error: Class A cannot extend trait T in FILE on line 2 Stack trace: #0 {main}
extends interface: Fatal error: Class A cannot extend interface I in FILE on line 3 Stack trace: #0 {main}
extends internal iface: Fatal error: Class A cannot extend interface Countable in FILE on line 2 Stack trace: #0 {main}
implements class: Fatal error: A cannot implement stdClass - it is not an interface in FILE on line 2 Stack trace: #0 {main}
implements trait: Fatal error: A cannot implement T - it is not an interface in FILE on line 2 Stack trace: #0 {main}
implements enum: Fatal error: A cannot implement E - it is not an interface in FILE on line 2 Stack trace: #0 {main}
second of a list: Fatal error: A cannot implement stdClass - it is not an interface in FILE on line 2 Stack trace: #0 {main}
interface extends class: Fatal error: I cannot implement stdClass - it is not an interface in FILE on line 2 Stack trace: #0 {main}
anonymous: Fatal error: Class ArrayAccess@anonymous cannot extend interface ArrayAccess in FILE on line 2 Stack trace: #0 {main}
fine: ran

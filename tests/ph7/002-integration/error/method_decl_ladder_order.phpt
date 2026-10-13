--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A method declaration is judged by php's ladder in its order, on the line of the function keyword
--FILE--
<?php
$cases = [
    "class A {\n\nfunction\nf();\n}",
    "trait A {\nstatic\nfunction\nf(): int;\n}",
    "class A {\nprivate abstract\nfunction\nf() {}\n}",
    "final class A {\nabstract\nfunction\nf() {}\n}",
    "enum A {\nprivate abstract\nfunction\nf();\n}",
    "\$o = new class {\nabstract\nfunction\nf();\n};",
    "interface A {\nprotected abstract\nfunction\nf();\n}",
    "interface A {\nprivate final\nfunction\nf();\n}",
    "interface A {\nfinal\nfunction\nf();\n}",
    "interface A {\n\nfunction\nf(): (A&B)|null {}\n}",
    "abstract class A {\nprivate abstract\nfunction\nf() {}\n}",
    "abstract class A {\nabstract\nfunction\nf() {}\n}",
    "abstract class A {\nprivate final\nfunction\nf();\n}",
    "interface A {\nprivate final const X = 1;\n}",
    "trait A {\nabstract private function f();\n}\necho \"ok\\n\";",
    "class A {\nprivate final function __construct() {}\n}\necho \"ok\\n\";",
];
$f = sys_get_temp_dir() . DIRECTORY_SEPARATOR . 'method_decl_ladder_' . getmypid() . '.php';
foreach ($cases as $code) {
    file_put_contents($f, "<?php\n" . $code . "\n");
    $out = (string) shell_exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 ' . escapeshellarg($f) . ' 2>&1');
    $out = str_replace($f, 'F', $out);
    foreach (explode("\n", trim($out)) as $line) {
        if ($line !== '' && strpos($line, 'Stack trace') === false && $line[0] !== '#') {
            echo trim($line), "\n";
        }
    }
    echo "==\n";
}
unlink($f);
?>
--EXPECT--
Fatal error: Non-abstract method A::f() must contain body in F on line 4
==
Fatal error: Non-abstract method A::f() must contain body in F on line 4
==
Fatal error: Class A declares abstract method f() and must therefore be declared abstract in F on line 4
==
Fatal error: Class A declares abstract method f() and must therefore be declared abstract in F on line 4
==
Fatal error: Enum method A::f() must not be abstract in F on line 4
==
Fatal error: Anonymous class method f() must not be abstract in F on line 4
==
Fatal error: Interface method A::f() must not be abstract in F on line 4
==
Warning: Private methods cannot be final as they are never overridden by other classes in F on line 4
Fatal error: Access type for interface method A::f() must be public in F on line 4
==
Fatal error: Interface method A::f() must not be final in F on line 4
==
Fatal error: Interface function A::f() cannot contain body in F on line 4
==
Fatal error: Abstract function A::f() cannot be declared private in F on line 4
==
Fatal error: Abstract function A::f() cannot contain body in F on line 4
==
Warning: Private methods cannot be final as they are never overridden by other classes in F on line 4
Fatal error: Non-abstract method A::f() must contain body in F on line 4
==
Fatal error: Private constant A::X cannot be final as it is not visible to other classes in F on line 3
==
ok
==
ok
==

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum's property is refused at the property, before a later member's fatal
--FILE--
<?php
$cases = [
    "enum A {\npublic \$x;\nfunction f();\n}",
    "enum A {\npublic \$x;\nabstract function f();\n}",
    "enum A {\nfunction f();\npublic \$x;\n}",
    "enum A {\ncase B;\nvar\n\$x;\nfunction f();\n}",
    "enum A {\npublic\nint\n\$x { get => 1; }\nfunction f();\n}",
    "trait T { public \$p; }\nenum A {\nuse T;\n}",
];
$f = sys_get_temp_dir() . DIRECTORY_SEPARATOR . 'enum_prop_order_' . getmypid() . '.php';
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
Fatal error: Enum A cannot include properties in F on line 3
==
Fatal error: Enum A cannot include properties in F on line 3
==
Fatal error: Non-abstract method A::f() must contain body in F on line 3
==
Fatal error: Enum A cannot include properties in F on line 5
==
Fatal error: Enum A cannot include properties in F on line 4
==
Fatal error: Enum A cannot include properties in F on line 3
==

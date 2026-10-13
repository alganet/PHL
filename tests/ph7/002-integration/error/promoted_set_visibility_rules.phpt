--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A promoted property's set visibility obeys the class body's rules, and readonly is judged before it
--FILE--
<?php
$cases = [
    "class A { function __construct(\nprotected public(set)\nint \$x) {} }",
    "class A { function __construct(\nprivate protected(set)\nint \$x) {} }",
    "class A { function __construct(\npublic(set)\n\$x) {} }",
    "class A { function __construct(\nprivate public(set)\n\$x) {} }",
    "class A {\npublic private(set) readonly\n\$x;\n}",
    "class A {\nprotected(set) static readonly\n\$x;\n}",
    "class A {\npublic static readonly\nint \$x = 1;\n}",
    "class A {\npublic static readonly\nint \$x;\n}",
    "class A { function __construct(public private(set) int \$x = 1, protected protected(set) int \$y = 2) {} }\n"
        . "\$p = new ReflectionProperty('A', 'x'); \$q = new ReflectionProperty('A', 'y');\n"
        . "var_dump(\$p->isPrivateSet(), \$p->isFinal(), \$q->isProtectedSet());",
];
$f = sys_get_temp_dir() . DIRECTORY_SEPARATOR . 'promoted_set_vis_' . getmypid() . '.php';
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
Fatal error: Visibility of property A::$x must not be weaker than set visibility in F on line 4
==
Fatal error: Visibility of property A::$x must not be weaker than set visibility in F on line 4
==
Fatal error: Property with asymmetric visibility A::$x must have type in F on line 4
==
Fatal error: Property with asymmetric visibility A::$x must have type in F on line 4
==
Fatal error: Readonly property A::$x must have type in F on line 4
==
Fatal error: Readonly property A::$x must have type in F on line 4
==
Fatal error: Readonly property A::$x cannot have default value in F on line 4
==
Fatal error: Static property A::$x cannot be readonly in F on line 4
==
bool(true)
bool(true)
bool(false)
==

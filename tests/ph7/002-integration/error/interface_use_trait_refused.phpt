--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait use inside an interface names the trait as written and the interface by its full name
--FILE--
<?php
$cases = [
    "namespace N;\ninterface A {\nuse T;\n}",
    "namespace N;\nuse X\\Y as Z;\ninterface A {\nuse Z;\n}",
    "interface A {\nuse \\Foo\\T, U;\n}",
    "interface A {\nfunction f();\nuse\nT { a as b; }\n}",
    "interface A {\nuse 1;\n}",
];
$f = sys_get_temp_dir() . DIRECTORY_SEPARATOR . 'iface_use_trait_' . getmypid() . '.php';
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
Fatal error: Cannot use traits inside of interfaces. T is used in N\A in F on line 4
==
Fatal error: Cannot use traits inside of interfaces. Z is used in N\A in F on line 5
==
Fatal error: Cannot use traits inside of interfaces. Foo\T is used in A in F on line 3
==
Fatal error: Cannot use traits inside of interfaces. T is used in A in F on line 5
==
Parse error: syntax error, unexpected integer "1" in F on line 3
==

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A signature mismatch or trait conflict is refused where php links the class
--DESCRIPTION--
php links a class with an interface, trait or enum -- or a conditional one --
where its declaration runs, so the code above it runs first, `php -l` says
nothing, and the refusal names the line of the offending method or the class.
A class php early-binds (a plain parent) is still refused at compile time.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-link-fatal-' . getmypid();
@mkdir($dir);
$cases = [
    "echo \"before\\n\";\ninterface I { function m(int \$x); }\nclass C implements I {\n    function m(string \$x) {}\n}\necho \"after\\n\";",
    "echo \"before\\n\";\ntrait T { public \$a = 2; }\nclass C {\n    use T;\n    public \$a = 1;\n}\necho \"after\\n\";",
    "echo \"before\\n\";\ninterface I { function m(int \$x): int; }\nenum E implements I {\n    case A;\n    function m(string \$x): int { return 1; }\n}\necho \"after\\n\";",
    "echo \"before\\n\";\ninterface I { function m(int \$x); function n(); }\nif (true) {\n    echo \"in if\\n\";\n    class C implements I {\n        function m(string \$x) {}\n    }\n}\necho \"after\\n\";",
    "echo \"before\\n\";\ninterface I { function m(); }\nif (true) {\n    class C implements I {\n    }\n}\necho \"after\\n\";",
    "echo \"before\\n\";\nclass B { function m(int \$x) {} }\nclass C extends B {\n    function m(string \$x) {}\n}\necho \"after\\n\";",
];
$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    foreach (['', '-l '] as $mode) {
        $out = [];
        exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 ' . $mode . escapeshellarg($file) . ' 2>&1', $out);
        $text = preg_replace('/ in \S+ on line (\d+)/', ' on line $1', implode("\n", $out));
        $text = str_replace($file, 'FILE', $text);
        echo $mode === '' ? 'run' : 'lint', ': case ', $n - 1, "\n    ", str_replace("\n", "\n    ", trim($text)), "\n";
    }
    unlink($file);
}
rmdir($dir);
?>
--EXPECT--
run: case 0
    before
    
    Fatal error: Declaration of C::m(string $x) must be compatible with I::m(int $x) on line 5
    Stack trace:
    #0 {main}
lint: case 0
    No syntax errors detected in FILE
run: case 1
    before
    
    Fatal error: C and T define the same property ($a) in the composition of C. However, the definition differs and is considered incompatible. Class was composed on line 4
    Stack trace:
    #0 {main}
lint: case 1
    No syntax errors detected in FILE
run: case 2
    before
    
    Fatal error: Declaration of E::m(string $x): int must be compatible with I::m(int $x): int on line 6
    Stack trace:
    #0 {main}
lint: case 2
    No syntax errors detected in FILE
run: case 3
    before
    in if
    
    Fatal error: Declaration of C::m(string $x) must be compatible with I::m(int $x) on line 7
    Stack trace:
    #0 {main}
lint: case 3
    No syntax errors detected in FILE
run: case 4
    before
    
    Fatal error: Class C contains 1 abstract method and must therefore be declared abstract or implement the remaining method (I::m) on line 5
    Stack trace:
    #0 {main}
lint: case 4
    No syntax errors detected in FILE
run: case 5
    Fatal error: Declaration of C::m(string $x) must be compatible with B::m(int $x) on line 5
    Stack trace:
    #0 {main}
lint: case 5
    Fatal error: Declaration of C::m(string $x) must be compatible with B::m(int $x) on line 5
    Stack trace:
    #0 {main}
    Errors parsing FILE

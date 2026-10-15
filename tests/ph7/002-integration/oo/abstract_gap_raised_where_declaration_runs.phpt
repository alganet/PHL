--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unimplemented method is refused where php links the class: at compile time or where it runs
--DESCRIPTION--
php early-binds only a class with no interface, trait or enum: it is linked,
and refused, at compile time. Any other is linked where its declaration
runs, so the code above it runs first and `php -l` reports nothing.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-decl-fatal-' . getmypid();
@mkdir($dir);
$cases = [
    'echo "before\n"; interface I { function m(); } class C implements I {} echo "after\n";',
    'echo "before\n"; trait T { abstract function m(); } class C { use T; } echo "after\n";',
    'echo "before\n"; enum E implements Countable { case A; } echo "after\n";',
    'echo "before\n"; abstract class A { abstract function m(); } class C extends A {} echo "after\n";',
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
        echo $mode === '' ? 'run' : 'lint', ': ', $src, "\n    ", str_replace("\n", "\n    ", trim($text)), "\n";
    }
    unlink($file);
}
rmdir($dir);
?>
--EXPECT--
run: echo "before\n"; interface I { function m(); } class C implements I {} echo "after\n";
    before
    
    Fatal error: Class C contains 1 abstract method and must therefore be declared abstract or implement the remaining method (I::m) on line 2
    Stack trace:
    #0 {main}
lint: echo "before\n"; interface I { function m(); } class C implements I {} echo "after\n";
    No syntax errors detected in FILE
run: echo "before\n"; trait T { abstract function m(); } class C { use T; } echo "after\n";
    before
    
    Fatal error: Class C contains 1 abstract method and must therefore be declared abstract or implement the remaining method (C::m) on line 2
    Stack trace:
    #0 {main}
lint: echo "before\n"; trait T { abstract function m(); } class C { use T; } echo "after\n";
    No syntax errors detected in FILE
run: echo "before\n"; enum E implements Countable { case A; } echo "after\n";
    before
    
    Fatal error: Enum E must implement 1 abstract method (Countable::count) on line 2
    Stack trace:
    #0 {main}
lint: echo "before\n"; enum E implements Countable { case A; } echo "after\n";
    No syntax errors detected in FILE
run: echo "before\n"; abstract class A { abstract function m(); } class C extends A {} echo "after\n";
    Fatal error: Class C contains 1 abstract method and must therefore be declared abstract or implement the remaining method (A::m) on line 2
    Stack trace:
    #0 {main}
lint: echo "before\n"; abstract class A { abstract function m(); } class C extends A {} echo "after\n";
    Fatal error: Class C contains 1 abstract method and must therefore be declared abstract or implement the remaining method (A::m) on line 2
    Stack trace:
    #0 {main}
    Errors parsing FILE

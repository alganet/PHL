--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The engine's constants exist while the main script compiles
--DESCRIPTION--
php has its own constants before it compiles anything, and its compiler folds
them: `new (M_PI)` is the compile-time "Illegal class name" (not in a
namespace, where the name may mean a namespaced constant, nor for a user
constant), and a trait default naming one is compared at composition.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-engine-const-' . getmypid();
@mkdir($dir);
$cases = [
    'echo "ran\n"; new (M_PI);',
    'echo "ran\n"; new (\E_ALL);',
    'echo "ran\n"; new (M_PI + 1);',
    'namespace N; echo "ran\n"; new (M_PI);',
    'echo "ran\n"; const K = 5; new (K);',
    'echo "ran\n"; new (PHP_INT_MAX . "x");',
    'trait T { public $a = PHP_INT_MAX; } class C { use T; public $a = 1; } echo "ran\n";',
    'trait T { public $a = PHP_INT_MAX; } class C { use T; public $a = PHP_INT_MAX; } echo "ran\n";',
];
$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 ' . escapeshellarg($file) . ' 2>&1', $out);
    $text = preg_replace('/ in \S+(:\d+| on line (\d+))/', ' on line $2', implode("\n", $out));
    echo $src, "\n    ", str_replace("\n", "\n    ", trim($text)), "\n";
    unlink($file);
}
rmdir($dir);
?>
--EXPECT--
echo "ran\n"; new (M_PI);
    Fatal error: Illegal class name on line 2
    Stack trace:
    #0 {main}
echo "ran\n"; new (\E_ALL);
    Fatal error: Illegal class name on line 2
    Stack trace:
    #0 {main}
echo "ran\n"; new (M_PI + 1);
    Fatal error: Illegal class name on line 2
    Stack trace:
    #0 {main}
namespace N; echo "ran\n"; new (M_PI);
    ran
    
    Fatal error: Uncaught Error: Class name must be a valid object or a string on line 
    Stack trace:
    #0 {main}
      thrown on line 2
echo "ran\n"; const K = 5; new (K);
    ran
    
    Fatal error: Uncaught Error: Class name must be a valid object or a string on line 
    Stack trace:
    #0 {main}
      thrown on line 2
echo "ran\n"; new (PHP_INT_MAX . "x");
    ran
    
    Fatal error: Uncaught Error: Class "9223372036854775807x" not found on line 
    Stack trace:
    #0 {main}
      thrown on line 2
trait T { public $a = PHP_INT_MAX; } class C { use T; public $a = 1; } echo "ran\n";
    Fatal error: C and T define the same property ($a) in the composition of C. However, the definition differs and is considered incompatible. Class was composed on line 2
    Stack trace:
    #0 {main}
trait T { public $a = PHP_INT_MAX; } class C { use T; public $a = PHP_INT_MAX; } echo "ran\n";
    ran

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A typed property default naming an earlier class constant is judged at compile time
--DESCRIPTION--
php's compiler substitutes a class constant it already knows into a property
default -- self:: or the class's own name for one declared earlier in the
body, or a class already declared -- when this scope may read it and it is
no trait's. The default is then held to the property's type there (a
mismatch stops the file) and converted (an int into a float property).
parent::, a later constant and a private one elsewhere stay names.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-class-const-fold-' . getmypid();
@mkdir($dir);
$cases = [
    'class C { const S = "a"; public int $p = self::S; } echo "ran\n";',
    'class C { const S = "a"; public int $p = C::S; } echo "ran\n";',
    'class P { const S = "a"; } class C { public int $p = P::S; } echo "ran\n";',
    'class C { const S = "a"; public static int $p = self::S . ""; } echo "ran\n";',
    'class C { const K = [1]; public int $p = self::K; } echo "ran\n";',
    'class C { public int $p = self::S; const S = "a"; } echo "ran\n";',
    'class C { private const S = "a"; } class D { public int $p = C::S; } echo "ran\n";',
    'class P { const S = "a"; } class C extends P { public int $p = parent::S; } echo "ran\n";',
    'trait T { const S = "a"; } class C { use T; public int $p = self::S; } echo "ran\n";',
    'class C { const A = 1; const B = self::A + 1; public float $p = self::B; } var_dump((new ReflectionProperty("C", "p"))->getDefaultValue());',
    'class C { const S = PHP_INT_SIZE; public float $p = self::S; } var_dump((new ReflectionClass("C"))->getDefaultProperties());',
];
$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 ' . escapeshellarg($file) . ' 2>&1', $out);
    $text = preg_replace('/ in \S+ on line (\d+)/', ' on line $1', implode("\n", $out));
    echo $src, "\n    ", str_replace("\n", "\n    ", trim($text)), "\n";
    unlink($file);
}
rmdir($dir);
?>
--EXPECT--
class C { const S = "a"; public int $p = self::S; } echo "ran\n";
    Fatal error: Cannot use string as default value for property C::$p of type int on line 2
    Stack trace:
    #0 {main}
class C { const S = "a"; public int $p = C::S; } echo "ran\n";
    Fatal error: Cannot use string as default value for property C::$p of type int on line 2
    Stack trace:
    #0 {main}
class P { const S = "a"; } class C { public int $p = P::S; } echo "ran\n";
    Fatal error: Cannot use string as default value for property C::$p of type int on line 2
    Stack trace:
    #0 {main}
class C { const S = "a"; public static int $p = self::S . ""; } echo "ran\n";
    Fatal error: Cannot use string as default value for property C::$p of type int on line 2
    Stack trace:
    #0 {main}
class C { const K = [1]; public int $p = self::K; } echo "ran\n";
    Fatal error: Cannot use array as default value for property C::$p of type int on line 2
    Stack trace:
    #0 {main}
class C { public int $p = self::S; const S = "a"; } echo "ran\n";
    ran
class C { private const S = "a"; } class D { public int $p = C::S; } echo "ran\n";
    ran
class P { const S = "a"; } class C extends P { public int $p = parent::S; } echo "ran\n";
    ran
trait T { const S = "a"; } class C { use T; public int $p = self::S; } echo "ran\n";
    ran
class C { const A = 1; const B = self::A + 1; public float $p = self::B; } var_dump((new ReflectionProperty("C", "p"))->getDefaultValue());
    float(2)
class C { const S = PHP_INT_SIZE; public float $p = self::S; } var_dump((new ReflectionClass("C"))->getDefaultProperties());
    array(1) {
      ["p"]=>
      float(8)
    }

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
parent::$x::get()/set() is refused at compile time outside its own hook
--DESCRIPTION--
php allows `parent::$x::get()` and `set()` only directly in the same hook
of the same property: in a plain method, or in a closure or arrow function
inside a hook, it is "outside a property hook"; in another property's hook,
or in the other hook of the same one, it says which. `get`/`set` are matched
in any case, and the property name is not.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-parent-hook-' . getmypid();
@mkdir($dir);
$cases = [
    'class C extends P { function t() { return parent::$q::get(); } }',
    'class C extends P { function t() { parent::$q::set(1); } }',
    'class C extends P { function t() { return parent::$q::GET(); } }',
    'class C extends P { public $r { get => fn() => parent::$q::get(); } }',
    'class C extends P { public $q { get => (function () { return parent::$q::get(); })(); } }',
    'class C extends P { public $q { get => parent::$r::get(); } }',
    'class C extends P { public $q { get => parent::$Q::get(); } }',
    'class C extends P { public $q { set { parent::$q::get(); } } }',
    'class C extends P { public $q { GET => parent::$q::GET() + 1; } } var_dump((new C)->q);',
    'class C extends P { public $q { set($v) { var_dump(parent::$q::set($v)); } } } $c = new C; $c->q = 5;',
];
$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\nclass P { public \$q = 3; public \$r; }\n" . $src . "\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 ' . escapeshellarg($file) . ' 2>&1', $out);
    $text = preg_replace('/ in \S+ on line (\d+)/', ' on line $1', implode("\n", $out));
    echo $src, "\n    ", str_replace("\n", "\n    ", trim($text)), "\n";
    unlink($file);
}
rmdir($dir);
?>
--EXPECT--
class C extends P { function t() { return parent::$q::get(); } }
    Fatal error: Must not use parent::$q::get() outside a property hook on line 3
    Stack trace:
    #0 {main}
class C extends P { function t() { parent::$q::set(1); } }
    Fatal error: Must not use parent::$q::set() outside a property hook on line 3
    Stack trace:
    #0 {main}
class C extends P { function t() { return parent::$q::GET(); } }
    Fatal error: Must not use parent::$q::GET() outside a property hook on line 3
    Stack trace:
    #0 {main}
class C extends P { public $r { get => fn() => parent::$q::get(); } }
    Fatal error: Must not use parent::$q::get() outside a property hook on line 3
    Stack trace:
    #0 {main}
class C extends P { public $q { get => (function () { return parent::$q::get(); })(); } }
    Fatal error: Must not use parent::$q::get() outside a property hook on line 3
    Stack trace:
    #0 {main}
class C extends P { public $q { get => parent::$r::get(); } }
    Fatal error: Must not use parent::$r::get() in a different property ($q) on line 3
    Stack trace:
    #0 {main}
class C extends P { public $q { get => parent::$Q::get(); } }
    Fatal error: Must not use parent::$Q::get() in a different property ($q) on line 3
    Stack trace:
    #0 {main}
class C extends P { public $q { set { parent::$q::get(); } } }
    Fatal error: Must not use parent::$q::get() in a different property hook (set) on line 3
    Stack trace:
    #0 {main}
class C extends P { public $q { GET => parent::$q::GET() + 1; } } var_dump((new C)->q);
    int(1)
class C extends P { public $q { set($v) { var_dump(parent::$q::set($v)); } } } $c = new C; $c->q = 5;
    int(5)

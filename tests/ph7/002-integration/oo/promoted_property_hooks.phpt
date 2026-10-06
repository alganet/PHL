--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A promoted constructor parameter carries a property hook list
--DESCRIPTION--
php 8.4 lets a promoted parameter end in the property's hook list, after its
default if it has one. The list is the property's: the promotion's own write
runs through the set hook, a parameter default is not the property's (so a
virtual hooked property may have one), and a list on a parameter with no
modifier promotes it as a public property. The class-body rules still apply:
an empty list, a readonly property, a bodyless hook in a concrete class, and a
list outside a constructor are each refused.
--FILE--
<?php
class PhkA {
    public function __construct(
        public int $p = 3 {
            get => $this->p * 2;
            set => $value + 1;
        },
        public string $q = "a" { set(string $v) { $this->q = strtoupper($v); } },
        int $r = 0 { set => $value * 3; },
        public $f = static function () { return 7; } { set => $value; },
        public int $v = 9 { get => 42; set { } },
    ) {}
}
$a = new PhkA(5, "xy", 2);
var_dump($a->p, $a->q, $a->r, ($a->f)(), $a->v);
$a->p = 10;
var_dump($a->p);
$b = new PhkA(v: 1);
var_dump($b->p, $b->q, $b->r, $b->v, (array)$b === ['p' => 4, 'q' => 'A', 'r' => 0, 'f' => $b->f]);
$rp = new ReflectionProperty(PhkA::class, 'p');
var_dump($rp->isPromoted(), $rp->hasHooks(), array_keys($rp->getHooks()), $rp->isVirtual());
$rr = new ReflectionProperty(PhkA::class, 'r');
var_dump($rr->isPublic(), $rr->isPromoted(), $rr->hasHooks());
var_dump((new ReflectionProperty(PhkA::class, 'v'))->isVirtual());

$dir = sys_get_temp_dir() . '/phlt-phk-' . getmypid();
@mkdir($dir);
$cases = [
    'empty list'      => "class A { function __construct(\n public int \$x {\n }\n) {} }",
    'readonly'        => "class A { function __construct(\n public readonly int \$x {\n get => \$this->x;\n }\n) {} }",
    'redeclared'      => "class A {\n public \$x;\n function __construct(\n\n public \$x { set => \$value; }\n) {} }",
    'readonly class'  => "readonly class A { function __construct(\n public int \$x {\n get => \$this->x;\n }\n) {} }",
    'bodyless hook'   => "class A { function __construct(\n public int \$x {\n get;\n }\n) {} }",
    'not a ctor'      => "function f(\n int \$x {\n get => 1;\n }\n) {}",
    'variadic'        => "class A { function __construct(\n public int ...\$x {\n get => 1;\n }\n) {} }",
    'virtual write'   => "class A { function __construct(\n public int \$x {\n get => 1;\n }\n) {} }\nnew A(1);",
];
$n = 0;
foreach ($cases as $label => $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\necho \"ok\\n\";\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 -d html_errors=0 '
        . escapeshellarg($file) . ' 2>&1', $out);
    $said = [];
    foreach ($out as $l) {
        if ($l === '' || str_starts_with($l, 'Stack trace') || str_starts_with($l, '#')
            || str_starts_with(trim($l), 'thrown in')) {
            continue;
        }
        $said[] = preg_replace('/ in \S+?(?: on line |:)(\d+)$/', ' (line $1)', trim($l));
    }
    echo $label, ': ', implode(' | ', $said), "\n";
    @unlink($file);
}
@rmdir($dir);
?>
--EXPECT--
int(12)
string(2) "XY"
int(6)
int(7)
int(42)
int(22)
int(8)
string(1) "A"
int(0)
int(42)
bool(true)
bool(true)
bool(true)
array(2) {
  [0]=>
  string(3) "get"
  [1]=>
  string(3) "set"
}
bool(false)
bool(true)
bool(true)
bool(true)
bool(true)
empty list: Fatal error: Property hook list must not be empty (line 3)
readonly: Fatal error: Hooked properties cannot be readonly (line 3)
redeclared: Fatal error: Cannot redeclare A::$x (line 6)
readonly class: Fatal error: Hooked properties cannot be readonly (line 3)
bodyless hook: Fatal error: Non-abstract property hook must have a body (line 4)
not a ctor: Fatal error: Cannot declare promoted property outside a constructor (line 3)
variadic: Fatal error: Cannot declare variadic promoted property (line 3)
virtual write: Fatal error: Uncaught Error: Property A::$x is read-only (line 3)

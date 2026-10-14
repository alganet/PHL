--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A new operand that is a name, static or a parenthesised group cannot be dereferenced before its constructor arguments
--DESCRIPTION--
php's `new` takes a class name, `static`, a `( expr )` group or a variable
chain (`new $o->c`, `new $a[0]`, `new C::$s`). Only the chain may carry a
dereference without constructor parentheses: `new ($c)->x`, `new C->x`,
`new static[0]` and `new ($c)::$x` are parse errors at the operator, and after
`new C::` php wants a variable. Here the dereference bound inside the operand
and `new` was applied to whatever it answered.
Each refusal is linted in a process of its own through PHP_BINARY.
--FILE--
<?php
class C { public static $s = 'stdClass'; }
$o = new stdClass; $o->c = 'stdClass';
$a = ['stdClass'];
$c = 'stdClass';
echo get_class(new $o->c), get_class(new $a[0]), get_class(new C::$s), "\n";
var_dump(new ($c)()->x ?? 1, new stdClass()->x ?? 2, new class { public $p = 3; }->p);

$dir = sys_get_temp_dir() . '/phlt-new-deref-' . getmypid();
@mkdir($dir);

$cases = [
    'new ($c)->x;',
    'new (1)->x;',
    'new ($c)?->x;',
    'new ($c)[0];',
    'new ($c)::$x;',
    'new C->x;',
    'new \A\B->x;',
    'new C[0];',
    'new C?->x;',
    'new C::x;',
    'new C::class;',
    'new static->x;',
    'new self[0];',
    'echo new ($c)->x;',
    'f(new C->x);',
];

$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    $rc = 0;
    exec(escapeshellarg(PHP_BINARY) . ' -l ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    $verdict = 'accepted';
    if (preg_match('/syntax error, (.*) in .* on line (\d+)/', implode("\n", $out), $m)) {
        $verdict = $m[1];
    } elseif ($rc !== 0) {
        $verdict = 'REFUSED: ' . implode(' | ', $out);
    }
    echo str_pad($src, 22), $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
stdClassstdClassstdClass
int(1)
int(2)
int(3)
new ($c)->x;          unexpected token "->"
new (1)->x;           unexpected token "->"
new ($c)?->x;         unexpected token "?->"
new ($c)[0];          unexpected token "["
new ($c)::$x;         unexpected token "::"
new C->x;             unexpected token "->"
new \A\B->x;          unexpected token "->"
new C[0];             unexpected token "["
new C?->x;            unexpected token "?->"
new C::x;             unexpected identifier "x", expecting variable or "$"
new C::class;         unexpected token "class", expecting variable or "$"
new static->x;        unexpected token "->"
new self[0];          unexpected token "["
echo new ($c)->x;     unexpected token "->", expecting "," or ";"
f(new C->x);          unexpected token "->", expecting ")"

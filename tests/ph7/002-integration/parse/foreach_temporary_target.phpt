--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A foreach target that dereferences a literal or a constant is a temporary in write context
--DESCRIPTION--
php's foreach target is a `variable`, and a dereferenced array literal, quoted
string or constant is one syntactically (`[$a][0]`, `"s"[0]`, `K->p`), so the
header parses and the compile refuses the write: "Cannot use temporary
expression in write context", or the call / nullsafe sentence for those
shapes. Here the header read `[$a][0]` as a destructuring list -- by
reference it compiled and silently dropped the `[0]` -- and refused the
others at their first dereference. An undereferenced string or constant is a
base only and names the token after it. Destructuring keeps working.
Each refusal is linted in a process of its own through PHP_BINARY.
--FILE--
<?php
foreach ([[1, 2]] as [$a, $b]) { echo $a, $b, "\n"; }
foreach ([[[3]]] as $k => [[$c]]) { echo $k, $c, "\n"; }
foreach ([['k' => 4]] as ['k' => $d]) { echo $d, "\n"; }

$dir = sys_get_temp_dir() . '/phlt-foreach-temp-' . getmypid();
@mkdir($dir);

$cases = [
    'foreach ([] as [$a][0]) {}',
    'foreach ([] as &[$a][0]) {}',
    'foreach ([] as [$a][0][1]) {}',
    'foreach ([] as [$a]->p) {}',
    'foreach ([] as &[$a]->p) {}',
    'foreach ([] as [$a]?->p) {}',
    'foreach ([] as [$a]()) {}',
    'foreach ([] as [$a][0] => $v) {}',
    'foreach ([] as $k => [$a][0]) {}',
    'foreach ([] as [$a][0] + 1) {}',
    'foreach ([] as K[0]) {}',
    'foreach ([] as &\K[0]) {}',
    'foreach ([] as K->p) {}',
    'foreach ([] as __LINE__[0]) {}',
    'foreach ([] as "s"[0]) {}',
    "foreach ([] as 's'->p) {}",
    'foreach ([] as "s") {}',
    "foreach ([] as 's' => \$v) {}",
    'foreach ([] as [$a] => $v) {}',
    'foreach ([] as [$a]::$s) {}',
    'foreach ([] as K::$s) {}',
];

$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    $rc = 0;
    exec(escapeshellarg(PHP_BINARY) . ' -l ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    $text = implode("\n", $out);
    $verdict = 'accepted';
    if (preg_match('/(?:Parse|Fatal) error: +(.*) in .* on line (\d+)/', $text, $m)) {
        $verdict = $m[1];
    } elseif ($rc !== 0) {
        $verdict = 'REFUSED: ' . implode(' | ', $out);
    }
    echo str_pad($src, 36), $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
12
03
4
foreach ([] as [$a][0]) {}          Cannot use temporary expression in write context
foreach ([] as &[$a][0]) {}         Cannot use temporary expression in write context
foreach ([] as [$a][0][1]) {}       Cannot use temporary expression in write context
foreach ([] as [$a]->p) {}          Cannot use temporary expression in write context
foreach ([] as &[$a]->p) {}         Cannot use temporary expression in write context
foreach ([] as [$a]?->p) {}         Can't use nullsafe operator in write context
foreach ([] as [$a]()) {}           Can't use function return value in write context
foreach ([] as [$a][0] => $v) {}    Cannot use temporary expression in write context
foreach ([] as $k => [$a][0]) {}    Cannot use temporary expression in write context
foreach ([] as [$a][0] + 1) {}      syntax error, unexpected token "+", expecting "->" or "?->" or "["
foreach ([] as K[0]) {}             Cannot use temporary expression in write context
foreach ([] as &\K[0]) {}           Cannot use temporary expression in write context
foreach ([] as K->p) {}             Cannot use temporary expression in write context
foreach ([] as __LINE__[0]) {}      Cannot use temporary expression in write context
foreach ([] as "s"[0]) {}           Cannot use temporary expression in write context
foreach ([] as 's'->p) {}           Cannot use temporary expression in write context
foreach ([] as "s") {}              syntax error, unexpected token ")", expecting "->" or "?->" or "["
foreach ([] as 's' => $v) {}        syntax error, unexpected token "=>", expecting "->" or "?->" or "["
foreach ([] as [$a] => $v) {}       Cannot use list as key element
foreach ([] as [$a]::$s) {}         accepted
foreach ([] as K::$s) {}            accepted

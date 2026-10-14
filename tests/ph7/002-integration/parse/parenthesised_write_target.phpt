--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parenthesised group is the base of a variable, never a write target itself
--DESCRIPTION--
php's `'(' expr ')'` may be dereferenced (`($a)[0] = 1`, `($o)->p = 1`) but is
no variable on its own, so `($a) = 1`, `($a)++`, `++($a)`, `$r =& ($a)`,
`unset(($a))` and `foreach ($x as ($a))` are parse errors: an assignment or a
postfix operator is named itself, with the enclosing construct's closer, and
a prefix door or `unset()` names the token after the group, still expecting a
dereference. A target that is no variable at all names the first token past
its leading chain (`unset($a + 1)` the `+`), or a prefix operator itself.
Each snippet is linted in a process of its own through PHP_BINARY.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-paren-target-' . getmypid();
@mkdir($dir);

$cases = [
    '($a) = 1;',
    '(($a)) = 1;',
    '($a) .= 1;',
    '($a) ??= 1;',
    'echo ($a) = 1;',
    'f(($a) = 1);',
    '$x && ($a) = 1;',
    '($r) =& $a;',
    'echo ($r) =& $a;',
    '$r =& ($a);',
    '$r = &(("s"));',
    '($a)++;',
    'echo ($a)--;',
    'return ($a)++;',
    '++($a);',
    '--((C::$p));',
    'unset(($a));',
    'unset(($a), $b);',
    'unset((($a)));',
    'unset(($o->p));',
    'unset(($a) + 1);',
    'unset((1));',
    'unset($a + 1);',
    'unset(($a) ? 1 : 2);',
    'unset($a = 1);',
    'unset(-$a);',
    'unset((int)$a);',
    'echo 1 = 2;',
    'f(1++);',
    'foreach ([] as ($a)) {}',
    'foreach ([] as &(($a))) {}',
    'foreach ([] as ($k) => $v) {}',
    'foreach ([] as K) {}',
    'foreach ([] as \A\K => $v) {}',
    '($a)[0] = 1;',
    '($o)->p = 1;',
    '++($a)[0];',
    'unset(($a)[0]);',
    'foreach ([] as ($a)[0]) {}',
    '[($a)] = [1];',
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
    echo str_pad($src, 30), $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
($a) = 1;                     unexpected token "="
(($a)) = 1;                   unexpected token "="
($a) .= 1;                    unexpected token ".="
($a) ??= 1;                   unexpected token "??="
echo ($a) = 1;                unexpected token "=", expecting "," or ";"
f(($a) = 1);                  unexpected token "=", expecting ")"
$x && ($a) = 1;               unexpected token "="
($r) =& $a;                   unexpected token "="
echo ($r) =& $a;              unexpected token "=", expecting "," or ";"
$r =& ($a);                   unexpected token ";", expecting "->" or "?->" or "["
$r = &(("s"));                unexpected token ";", expecting "->" or "?->" or "["
($a)++;                       unexpected token "++"
echo ($a)--;                  unexpected token "--", expecting "," or ";"
return ($a)++;                unexpected token "++", expecting ";"
++($a);                       unexpected token ";", expecting "->" or "?->" or "["
--((C::$p));                  unexpected token ";", expecting "->" or "?->" or "["
unset(($a));                  unexpected token ")", expecting "->" or "?->" or "["
unset(($a), $b);              unexpected token ",", expecting "->" or "?->" or "["
unset((($a)));                unexpected token ")", expecting "->" or "?->" or "["
unset(($o->p));               unexpected token ")", expecting "->" or "?->" or "["
unset(($a) + 1);              unexpected token "+", expecting "->" or "?->" or "["
unset((1));                   unexpected token ")", expecting "->" or "?->" or "["
unset($a + 1);                unexpected token "+", expecting "->" or "?->" or "["
unset(($a) ? 1 : 2);          unexpected token "?", expecting "->" or "?->" or "["
unset($a = 1);                unexpected token "=", expecting "->" or "?->" or "["
unset(-$a);                   unexpected token "-"
unset((int)$a);               unexpected token "(int)"
echo 1 = 2;                   unexpected token "=", expecting "," or ";"
f(1++);                       unexpected token "++", expecting ")"
foreach ([] as ($a)) {}       unexpected token ")", expecting "->" or "?->" or "["
foreach ([] as &(($a))) {}    unexpected token ")", expecting "->" or "?->" or "["
foreach ([] as ($k) => $v) {} unexpected token "=>", expecting "->" or "?->" or "["
foreach ([] as K) {}          unexpected token ")", expecting "->" or "?->" or "["
foreach ([] as \A\K => $v) {} unexpected token "=>", expecting "->" or "?->" or "["
($a)[0] = 1;                  accepted
($o)->p = 1;                  accepted
++($a)[0];                    accepted
unset(($a)[0]);               accepted
foreach ([] as ($a)[0]) {}    accepted
[($a)] = [1];                 accepted

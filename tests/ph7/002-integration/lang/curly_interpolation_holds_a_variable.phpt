--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A {$...} interpolation holds a variable and nothing else
--DESCRIPTION--
php's grammar puts a `variable` inside `{$ }`: a name with its subscripts,
property and method accesses, calls and static properties. An operator, an
assignment or a second expression after it is a parse error naming that
token, and a class constant (`$a::K`) stops at the closing brace.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-curly-var-' . getmypid();
@mkdir($dir);
$prelude = '#[AllowDynamicProperties] class C { static $s = "S"; const K = "K"; function m() { return "M"; } }'
    . ' $a = ["k" => ["j" => "J"], 0 => "Z"]; $b = 0; $o = new C; $o->p = "P"; $f = "strtoupper"; $n = "b"; $x = 5;';
$inner = [
    // a variable: every one of these runs
    '$a[0]', '$a["k"]["j"]', '$a[$b]', '$o->p', '$o?->p', '$o->{"p"}', '$o->m()', '$o->m()[0]',
    '$f("x")', '$o::$s', '$$n', '${"n"}',
    // anything past the variable is php's "unexpected" token
    '$x = 1', '$a + 1', '$a ? 1 : 2', '$a++', '$a . "x"', '$a ?? 1', '$a instanceof C',
    '$x += 1', '$o->p = 2', '$a[0] = 1', '$a = &$b', '$x,1', '$a $b', '$a 1',
    // a class constant is not a variable: php stops at the closing brace
    '$a::K',
];
$n = 0;
foreach ($inner as $e) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $prelude . "\necho \"<{" . $e . "}>\\n\";\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 ' . escapeshellarg($file) . ' 2>&1', $out);
    $text = preg_replace('/ in \S+ on line (\d+)/', ' on line $1', implode("\n", $out));
    echo str_pad('{' . $e . '}', 20), trim($text), "\n";
    unlink($file);
}
rmdir($dir);
?>
--EXPECT--
{$a[0]}             <Z>
{$a["k"]["j"]}      <J>
{$a[$b]}            <Z>
{$o->p}             <P>
{$o?->p}            <P>
{$o->{"p"}}         <P>
{$o->m()}           <M>
{$o->m()[0]}        <M>
{$f("x")}           <X>
{$o::$s}            <S>
{$$n}               <0>
{${"n"}}            <b>
{$x = 1}            Parse error: syntax error, unexpected token "=", expecting "->" or "?->" or "[" on line 3
{$a + 1}            Parse error: syntax error, unexpected token "+", expecting "->" or "?->" or "[" on line 3
{$a ? 1 : 2}        Parse error: syntax error, unexpected token "?", expecting "->" or "?->" or "[" on line 3
{$a++}              Parse error: syntax error, unexpected token "++", expecting "->" or "?->" or "[" on line 3
{$a . "x"}          Parse error: syntax error, unexpected token ".", expecting "->" or "?->" or "[" on line 3
{$a ?? 1}           Parse error: syntax error, unexpected token "??", expecting "->" or "?->" or "[" on line 3
{$a instanceof C}   Parse error: syntax error, unexpected token "instanceof", expecting "->" or "?->" or "[" on line 3
{$x += 1}           Parse error: syntax error, unexpected token "+=", expecting "->" or "?->" or "[" on line 3
{$o->p = 2}         Parse error: syntax error, unexpected token "=", expecting "->" or "?->" or "[" on line 3
{$a[0] = 1}         Parse error: syntax error, unexpected token "=", expecting "->" or "?->" or "[" on line 3
{$a = &$b}          Parse error: syntax error, unexpected token "=", expecting "->" or "?->" or "[" on line 3
{$x,1}              Parse error: syntax error, unexpected token ",", expecting "->" or "?->" or "[" on line 3
{$a $b}             Parse error: syntax error, unexpected variable "$b", expecting "->" or "?->" or "[" on line 3
{$a 1}              Parse error: syntax error, unexpected integer "1", expecting "->" or "?->" or "[" on line 3
{$a::K}             Parse error: syntax error, unexpected token "}", expecting "->" or "?->" or "[" on line 3

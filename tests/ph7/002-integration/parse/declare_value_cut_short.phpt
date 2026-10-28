--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A declare value a ; or a stray brace cuts short is read as an expression up to there
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-declare-cut-' . getmypid();
@mkdir($dir);

$cases = [
    'declare(a = f(1 ) ;',
    'declare(a = f(1, ;',
    'declare(a = new X( ;',
    'declare(a = isset($x) ;',
    'declare(a = A::B( , b = 1 ) ;',
    'declare(a = match(1) { ) ;',
    'declare(a = function() { ) ;',
    'declare(a = @f() { }',
    'declare(a = static::B { }',
    'declare(a = function() { return 1; } { }',
    'declare(a = 1 ? 2',
    'declare(a = $$x ) ;',
    'declare(a = ${"a"} { }',
    'declare(a = new class implements I, J { } ) ;',
    'declare(a = new class implements I, J { } ;',
];

$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    $rc = 0;
    exec(escapeshellarg(PHP_BINARY) . ' -l ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    $verdict = 'accepted';
    if (preg_match('/(Fatal error|Parse error): +(.*) in \S+ on line (\d+)/', implode("\n", $out), $m)) {
        $verdict = $m[1] . ': ' . $m[2] . ' (line ' . $m[3] . ')';
    }
    echo $src, "\n    ", $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
declare(a = f(1 ) ;
    Parse error: syntax error, unexpected token ";", expecting "," or ")" (line 2)
declare(a = f(1, ;
    Parse error: syntax error, unexpected token ";", expecting ")" (line 2)
declare(a = new X( ;
    Parse error: syntax error, unexpected token ";" (line 2)
declare(a = isset($x) ;
    Parse error: syntax error, unexpected token ";", expecting "," or ")" (line 2)
declare(a = A::B( , b = 1 ) ;
    Parse error: syntax error, unexpected token "," (line 2)
declare(a = match(1) { ) ;
    Parse error: Unclosed '{' does not match ')' (line 2)
declare(a = function() { ) ;
    Parse error: Unclosed '{' does not match ')' (line 2)
declare(a = @f() { }
    Parse error: syntax error, unexpected token "{", expecting "," or ")" (line 2)
declare(a = static::B { }
    Parse error: syntax error, unexpected token "{", expecting "," or ")" (line 2)
declare(a = function() { return 1; } { }
    Parse error: syntax error, unexpected token "{", expecting "," or ")" (line 2)
declare(a = 1 ? 2
    Parse error: Unclosed '(' on line 2 (line 3)
declare(a = $$x ) ;
    Fatal error: declare(a) value must be a literal (line 2)
declare(a = ${"a"} { }
    Parse error: syntax error, unexpected token "{", expecting "," or ")" (line 2)
declare(a = new class implements I, J { } ) ;
    Fatal error: declare(a) value must be a literal (line 2)
declare(a = new class implements I, J { } ;
    Parse error: syntax error, unexpected token ";", expecting "," or ")" (line 2)

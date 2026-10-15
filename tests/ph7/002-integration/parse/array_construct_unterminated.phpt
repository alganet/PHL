--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An array() or list() left open names php's token, the scanner's crossing, or Unclosed '('
--DESCRIPTION--
`array(` and `list(` answer an unterminated element list the way `[` does:
the statement's `;` or a stray `{` is named expecting ")" once an element, a
comma or nothing has been read, and nothing after an operator or `=>`; a
crossed closer is the scanner's "Unclosed '(' does not match"; the end of the
input is "Unclosed '('". Here every one of them was the `;` or the end of the
file, always expecting ")".
Each snippet is linted in a process of its own through PHP_BINARY.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-array-open-' . getmypid();
@mkdir($dir);

$cases = [
    '$x = array(1;',
    '$x = array(;',
    '$x = array(1 +;',
    '$x = array(1 => ;',
    '$x = array([1;',
    '$x = [array(1;',
    '$x = array(1 {',
    '$x = array(1 }',
    '$x = array((2 ]);',
    '$x = array(1',
    "\$x = array(\n1",
    'list($a',
    '$x = array(function () { return 1; }',
    '$x = [1 2;',
    '$x = [1, 2 3;',
    '$x = [$a $b;',
    '$x = ["a" "b";',
    '$x = [f() 2;',
    '$x = array(1 2;',
    '$x = [[1 2];',
    '$x = [1 2',
    '$x = [clone $a;',
    '$x = [print 1;',
];

$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src);
    $out = [];
    $rc = 0;
    exec(escapeshellarg(PHP_BINARY) . ' -l ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    $verdict = 'accepted';
    if (preg_match('/Parse error: +(.*) in .* on line (\d+)/', implode("\n", $out), $m)) {
        $verdict = $m[1] . ' (line ' . $m[2] . ')';
    } elseif ($rc !== 0) {
        $verdict = 'REFUSED: ' . implode(' | ', $out);
    }
    echo str_replace("\n", '\n', $src), "\n    ", $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
$x = array(1;
    syntax error, unexpected token ";", expecting ")" (line 2)
$x = array(;
    syntax error, unexpected token ";", expecting ")" (line 2)
$x = array(1 +;
    syntax error, unexpected token ";" (line 2)
$x = array(1 => ;
    syntax error, unexpected token ";" (line 2)
$x = array([1;
    syntax error, unexpected token ";", expecting "]" (line 2)
$x = [array(1;
    syntax error, unexpected token ";", expecting ")" (line 2)
$x = array(1 {
    syntax error, unexpected token "{", expecting ")" (line 2)
$x = array(1 }
    Unclosed '(' does not match '}' (line 2)
$x = array((2 ]);
    Unclosed '(' does not match ']' (line 2)
$x = array(1
    Unclosed '(' (line 2)
$x = array(\n1
    Unclosed '(' on line 2 (line 3)
list($a
    Unclosed '(' (line 2)
$x = array(function () { return 1; }
    Unclosed '(' (line 2)
$x = [1 2;
    syntax error, unexpected integer "2", expecting "]" (line 2)
$x = [1, 2 3;
    syntax error, unexpected integer "3", expecting "]" (line 2)
$x = [$a $b;
    syntax error, unexpected variable "$b", expecting "]" (line 2)
$x = ["a" "b";
    syntax error, unexpected double-quoted string "b", expecting "]" (line 2)
$x = [f() 2;
    syntax error, unexpected integer "2", expecting "]" (line 2)
$x = array(1 2;
    syntax error, unexpected integer "2", expecting ")" (line 2)
$x = [[1 2];
    syntax error, unexpected integer "2", expecting "]" (line 2)
$x = [1 2
    syntax error, unexpected integer "2", expecting "]" (line 2)
$x = [clone $a;
    syntax error, unexpected token ";", expecting "]" (line 2)
$x = [print 1;
    syntax error, unexpected token ";", expecting "]" (line 2)

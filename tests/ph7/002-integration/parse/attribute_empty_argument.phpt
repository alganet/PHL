--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty or broken attribute argument is a parse error, refused before the attribute compiler's own rules
--FILE--
<?php
foreach ([
    '#[A(1,,2)] function f1(){}',
    '#[A(,)] function f2(){}',
    '#[A(b:)] function f3(){}',
    '#[A(b: , c: 1)] function f4(){}',
    '#[A(b: 1, b: )] function f5(){}',
    '#[A(a: 1, 2, 1 +)] function f6(){}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$dir = sys_get_temp_dir() . '/phl-attr-empty-' . getmypid();
@mkdir($dir);
$file = "$dir/t.php";
file_put_contents($file, "<?php\n#[A(a: 1, 2)] function f7(){}\n");
exec(escapeshellarg(PHP_BINARY) . ' -n -l ' . escapeshellarg($file) . ' 2>&1', $out);
foreach ($out as $line) {
    if (preg_match('/(Fatal error|Parse error): +(.*) in \S+ on line (\d+)/', $line, $m)) {
        echo $m[1], ": ", $m[2], " @", $m[3], "\n";
        break;
    }
}
unlink($file);
rmdir($dir);
#[A(1,)] function g(){}
echo "ok\n";
--EXPECT--
"#[A(1,,2)] function f1(){}": syntax error, unexpected token ",", expecting ")" @1
"#[A(,)] function f2(){}": syntax error, unexpected token "," @1
"#[A(b:)] function f3(){}": syntax error, unexpected token ")" @1
"#[A(b: , c: 1)] function f4(){}": syntax error, unexpected token "," @1
"#[A(b: 1, b: )] function f5(){}": syntax error, unexpected token ")" @1
"#[A(a: 1, 2, 1 +)] function f6(){}": syntax error, unexpected token ")" @1
Fatal error: Cannot use positional argument after named argument @2
ok

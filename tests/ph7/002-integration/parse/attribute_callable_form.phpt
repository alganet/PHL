--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`#[A(...)]` is refused as a Closure creation, and a `...` beside other arguments is a parse error
--FILE--
<?php
foreach ([
    '#[A(..., 1)] function f1(){}',
    '#[A(1, ...)] function f2(){}',
    '#[A(...,)] function f3(){}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$dir = sys_get_temp_dir() . '/phl-attr-fcc-' . getmypid();
@mkdir($dir);
$file = "$dir/t.php";
foreach (["#[A(...)] function f(){}", "#[A(...\$x)] function f(){}"] as $src) {
    file_put_contents($file, "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -l ' . escapeshellarg($file) . ' 2>&1', $out);
    foreach ($out as $line) {
        if (preg_match('/(Fatal error|Parse error): +(.*) in \S+ on line (\d+)/', $line, $m)) {
            echo $m[1], ": ", $m[2], " @", $m[3], "\n";
            break;
        }
    }
}
unlink($file);
rmdir($dir);
#[A(strlen(...))] function g(){}
echo "ok\n";
--EXPECT--
"#[A(..., 1)] function f1(){}": syntax error, unexpected token "," @1
"#[A(1, ...)] function f2(){}": syntax error, unexpected token ")" @1
"#[A(...,)] function f3(){}": syntax error, unexpected token "," @1
Fatal error: Cannot create Closure as attribute argument @2
Fatal error: Cannot use unpacking in attribute argument list @2
ok

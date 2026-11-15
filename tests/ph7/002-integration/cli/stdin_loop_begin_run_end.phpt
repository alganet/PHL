--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
CLI -B/-R/-F/-E: php's per-line stdin loop
--DESCRIPTION--
-B code runs before the input, -R code (or the -F file) once per line of
STDIN with $argn (the line without its line end -- php's trim leaves an
empty line ONE byte, its NUL) and $argi, and -E code after it. Each is a unit
of its own ("Command line run code") in the global scope, reading the same
STDIN stream. exit() ends one code only; a non-zero exit status (exit(3), an
uncaught throw, a parse error) stops the loop, and the end code still runs --
a fatal error alone (a redeclared function) ends everything. A -F file that
cannot be opened is refused first; the modes conflict as php's do.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the cases are run through a POSIX shell"; }
?>
--FILE--
<?php
$bin = getenv('PHPT_TARGET_EXECUTABLE');
$bin = realpath($bin) ?: $bin;
$dir = sys_get_temp_dir() . '/phl_stdinloop_' . getmypid();
mkdir($dir);
file_put_contents("$dir/in.txt", "a\n\nb\r\nc");
file_put_contents("$dir/f.php", "#!/usr/bin/env php\n<?php echo 'F:', json_encode(\$argn), \"\\n\";\n");
$cases = [
    "-R 'echo json_encode([\$argn, \$argi, __FILE__, __LINE__]), \"\\n\";'",
    "-R 'echo count(\$argv), \$argv[0], \"\\n\";' x y",
    "-B 'echo \"B\\n\";' -F f.php -E 'echo \"E \$argi\\n\";'",
    "-B '\$x = 5; function g(\$a) { return strtoupper(\$a); }' -R 'echo \$x++, json_encode(g(\$argn));'",
    "-R 'if (\$argi == 2) exit(3); echo \$argn;' -E 'echo \"E\";'",
    "-R 'if (\$argi == 2) exit(0); echo \$argn;' -E 'echo \"E\";'",
    "-R 'echo \$argn' -E 'echo \"E\";'",
    "-R 'if (\$argi == 2) nofn(); echo \$argn;' -E 'echo \"E\";'",
    "-R 'function f() {} echo \$argi;' -E 'echo \"E\";'",
    "-B 'exit(2);' -R 'echo 1;' -E 'echo \"E\";'",
    "-R 'echo 1;' -E 'echo \"E\"; register_shutdown_function(function () { echo \"S\"; });'",
    "-R 'echo json_encode(fgets(STDIN));'",
    "-F nope.php -E 'echo \"E\";'",
    "-R 'echo 1;' -F f.php", "-B 1 -B 2", "-r 'echo 1;' -R 'echo 2;'", "-R 'echo 2;' -r 'echo 1;'",
    "-R 'echo 2;' -w f.php",
];
foreach ($cases as $args) {
    exec('cd "' . $dir . '" && "' . $bin . '" -n -d display_errors=1 -d log_errors=0 -d html_errors=0 ' . $args . ' < in.txt 2>&1', $out, $rc);
    echo "\$ $args [$rc]\n", implode("\n", $out), "\n";
    $out = [];
}
unlink("$dir/in.txt");
unlink("$dir/f.php");
rmdir($dir);
?>
--EXPECT--
$ -R 'echo json_encode([$argn, $argi, __FILE__, __LINE__]), "\n";' [0]
["a",1,"Command line run code",1]
["\u0000",2,"Command line run code",1]
["b",3,"Command line run code",1]
["c",4,"Command line run code",1]
$ -R 'echo count($argv), $argv[0], "\n";' x y [0]
3Standard input code
3Standard input code
3Standard input code
3Standard input code
$ -B 'echo "B\n";' -F f.php -E 'echo "E $argi\n";' [0]
B
F:"a"
F:"\u0000"
F:"b"
F:"c"
E 4
$ -B '$x = 5; function g($a) { return strtoupper($a); }' -R 'echo $x++, json_encode(g($argn));' [0]
5"A"6"\u0000"7"B"8"C"
$ -R 'if ($argi == 2) exit(3); echo $argn;' -E 'echo "E";' [3]
aE
$ -R 'if ($argi == 2) exit(0); echo $argn;' -E 'echo "E";' [0]
abcE
$ -R 'echo $argn' -E 'echo "E";' [255]

Parse error: syntax error, unexpected end of file, expecting "," or ";" in Command line run code on line 1
E
$ -R 'if ($argi == 2) nofn(); echo $argn;' -E 'echo "E";' [255]
a
Fatal error: Uncaught Error: Call to undefined function nofn() in Command line run code:1
Stack trace:
#0 {main}
  thrown in Command line run code on line 1
E
$ -R 'function f() {} echo $argi;' -E 'echo "E";' [255]
1
Fatal error: Cannot redeclare function f() (previously declared in Command line run code:1) in Command line run code on line 1
Stack trace:
#0 {main}
$ -B 'exit(2);' -R 'echo 1;' -E 'echo "E";' [2]
E
$ -R 'echo 1;' -E 'echo "E"; register_shutdown_function(function () { echo "S"; });' [0]
1111ES
$ -R 'echo json_encode(fgets(STDIN));' [0]
"\n""c"
$ -F nope.php -E 'echo "E";' [1]
Could not open input file: nope.php
$ -R 'echo 1;' -F f.php [1]
You can use -R or -F only once.
$ -B 1 -B 2 [1]
You can use -B only once.
$ -r 'echo 1;' -R 'echo 2;' [1]
Either execute direct code, process stdin or use a file.
$ -R 'echo 2;' -r 'echo 1;' [1]
Either execute direct code, process stdin or use a file.
$ -R 'echo 2;' -w f.php [1]
Source stripping only works for files.
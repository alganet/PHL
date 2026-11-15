--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
CLI -f: the script named, the options going on after it
--DESCRIPTION--
php's -f names the script and its options go on after it: a -d there still
applies, and a `--` among them ends them and is consumed -- after a script
named without -f, `--` is the script's first argument. -f twice, or with -r,
is refused. A lone `-` is no option: it is the name of a script, which does
not open.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the cases are run through a POSIX shell"; }
?>
--FILE--
<?php
$bin = getenv('PHPT_TARGET_EXECUTABLE');
$bin = realpath($bin) ?: $bin;
$dir = sys_get_temp_dir() . '/phl_dashf_' . getmypid();
mkdir($dir);
file_put_contents("$dir/v.php", "<?php echo json_encode([\$argc, \$argv, ini_get('precision')]), \"\\n\";\n");
$cases = [
    ['v.php a -b --c', null], ['-f v.php -- -x', null], ['-f v.php -d precision=3 a', null],
    ['-f v.php x -- y', null], ['v.php -- y', null], ['-f v.php', null], ['-l -f v.php', null],
    ['-f v.php -f v.php', null], ['-r "echo 1;" -f v.php', null], ['- q', 'v.php'], ['-- z', 'v.php'],
];
foreach ($cases as [$args, $stdin]) {
    exec('cd "' . $dir . '" && "' . $bin . '" -n ' . $args . ' < ' . ($stdin ?? '/dev/null') . ' 2>&1', $out, $rc);
    echo "\$ $args", $stdin ? " < $stdin" : '', " [$rc]\n", implode("\n", $out), "\n";
    $out = [];
}
unlink("$dir/v.php");
rmdir($dir);
?>
--EXPECT--
$ v.php a -b --c [0]
[4,["v.php","a","-b","--c"],"14"]
$ -f v.php -- -x [0]
[2,["v.php","-x"],"14"]
$ -f v.php -d precision=3 a [0]
[2,["v.php","a"],"3"]
$ -f v.php x -- y [0]
[4,["v.php","x","--","y"],"14"]
$ v.php -- y [0]
[3,["v.php","--","y"],"14"]
$ -f v.php [0]
[1,["v.php"],"14"]
$ -l -f v.php [0]
No syntax errors detected in v.php
$ -f v.php -f v.php [1]
You can use -f only once.
$ -r "echo 1;" -f v.php [1]
Either execute direct code, process stdin or use a file.
$ - q < v.php [1]
Could not open input file: -
$ -- z < v.php [0]
[2,["Standard input code","z"],"14"]
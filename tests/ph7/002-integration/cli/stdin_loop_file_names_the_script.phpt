--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
CLI -F: the stdin loop's file is the script $argv and $_SERVER name
--DESCRIPTION--
php's -F file is its script file: $argv[0], PHP_SELF, SCRIPT_NAME,
SCRIPT_FILENAME and PATH_TRANSLATED name it as the command line spelled
it, and the words after it are its arguments -- where -R code is
"Standard input code".
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the cases are run through a POSIX shell"; }
?>
--FILE--
<?php
$bin = getenv('PHPT_TARGET_EXECUTABLE');
$bin = realpath($bin) ?: $bin;
$dir = sys_get_temp_dir() . '/phl_loopfile_' . getmypid();
mkdir($dir);
$probe = 'echo json_encode([$argv, $_SERVER["PHP_SELF"], $_SERVER["SCRIPT_NAME"], $_SERVER["SCRIPT_FILENAME"], $_SERVER["PATH_TRANSLATED"]]), "\n";';
file_put_contents("$dir/sv.php", "<?php $probe");
file_put_contents("$dir/one.txt", "x\n");
foreach (["-F sv.php", "-F sv.php a b", "-F ./sv.php", "-R '$probe' a"] as $args) {
    exec('cd "' . $dir . '" && "' . $bin . '" -n ' . $args . ' < one.txt 2>&1', $out, $rc);
    echo "\$ ", strlen($args) > 20 ? '-R <probe> a' : $args, " [$rc]\n", implode("\n", $out), "\n";
    $out = [];
}
unlink("$dir/sv.php");
unlink("$dir/one.txt");
rmdir($dir);
?>
--EXPECT--
$ -F sv.php [0]
[["sv.php"],"sv.php","sv.php","sv.php","sv.php"]
$ -F sv.php a b [0]
[["sv.php","a","b"],"sv.php","sv.php","sv.php","sv.php"]
$ -F ./sv.php [0]
[[".\/sv.php"],".\/sv.php",".\/sv.php",".\/sv.php",".\/sv.php"]
$ -R <probe> a [0]
[["Standard input code","a"],"Standard input code","Standard input code","",""]
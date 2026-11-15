--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
CLI: bundled flags, and php getopt's refusals with exit status 1
--DESCRIPTION--
php's getopt reads `-nq` as `-n -q` -- an option that takes an argument may
end a bundle, its argument attached (`-ndprecision=4`) or the next word --
and refuses what it cannot read: an unknown option ("option not found k",
at the argument and the character it sits on, a bundle's included), an
unknown long one ("no argument for option -"), an option missing its
argument -- each followed by the usage, exit status 1. The usage text is
each engine's own, so only the first line is compared.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the cases are run through a POSIX shell"; }
?>
--FILE--
<?php
$bin = getenv('PHPT_TARGET_EXECUTABLE');
$bin = realpath($bin) ?: $bin;
$dir = sys_get_temp_dir() . '/phl_optbundle_' . getmypid();
mkdir($dir);
file_put_contents("$dir/a.php", "<?php echo 'ran ', ini_get('precision');\n");
$cases = ['-nqC a.php', "-nqd precision=3 a.php", '-ndprecision=4 a.php', '-nl a.php', '-qnr "echo 7;"',
    '-k', '-n -k a.php', '-nqk', '--foo', '--foo=1', '-nd', '-n -r', '-n -c', '-n -f'];
foreach ($cases as $args) {
    exec('cd "' . $dir . '" && "' . $bin . '" ' . $args . ' < /dev/null 2>&1', $out, $rc);
    echo "\$ $args [$rc] ", $out[0] ?? '', "\n";
    $out = [];
}
unlink("$dir/a.php");
rmdir($dir);
?>
--EXPECT--
$ -nqC a.php [0] ran 14
$ -nqd precision=3 a.php [0] ran 3
$ -ndprecision=4 a.php [0] ran 4
$ -nl a.php [0] No syntax errors detected in a.php
$ -qnr "echo 7;" [0] 7
$ -k [1] Error in argument 1, char 2: option not found k
$ -n -k a.php [1] Error in argument 2, char 2: option not found k
$ -nqk [1] Error in argument 1, char 4: option not found k
$ --foo [1] Error in argument 1, char 1: no argument for option -
$ --foo=1 [1] Error in argument 1, char 1: no argument for option -
$ -nd [1] Error in argument 1, char 3: no argument for option d
$ -n -r [1] Error in argument 2, char 2: no argument for option r
$ -n -c [1] Error in argument 2, char 2: no argument for option c
$ -n -f [1] Error in argument 2, char 2: no argument for option f
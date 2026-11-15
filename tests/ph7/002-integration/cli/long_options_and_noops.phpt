--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
CLI: php's long option spellings and its no-op flags
--DESCRIPTION--
php's command line takes a long spelling for each short option (--define,
--run, --syntax-check, --strip, --no-php-ini, ...), with the value as the
next word or attached as `--name=value`, and the long aliases of the
reflection options (--rfunction, --rclass). -q, -C, -e and -H are accepted
and change nothing a script can see.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the cases are run through a POSIX shell"; }
?>
--FILE--
<?php
$bin = getenv('PHPT_TARGET_EXECUTABLE');
$bin = realpath($bin) ?: $bin;
$dir = sys_get_temp_dir() . '/phl_longopts_' . getmypid();
mkdir($dir);
file_put_contents("$dir/a.php", "<?php\n// c\n\$a = 1; /* x */ echo \$a;\n");
$cases = [
    '-n -q a.php', '-n -C a.php', '-n -H a.php', '-n -e a.php', '--no-php-ini a.php',
    '--no-php-ini --define=precision=3 -r "echo ini_get(\'precision\');"',
    '-n --define precision=4 -r "echo ini_get(\'precision\');"',
    '-n --syntax-check a.php', '-n --strip a.php', '-n --syntax-highlight a.php',
    '-n --syntax-highlighting a.php', '-n --run "echo 1;"', '-n --run="echo 2;"',
    '-n --file a.php', '-n --hide-args a.php', '-n --no-chdir a.php',
    '-n --rfunction strlen',
];
foreach ($cases as $args) {
    exec('cd "' . $dir . '" && "' . $bin . '" ' . $args . ' < /dev/null 2>&1', $out, $rc);
    echo "\$ $args [$rc]\n", implode("\n", $out), "\n";
    $out = [];
}
unlink("$dir/a.php");
rmdir($dir);
?>
--EXPECT--
$ -n -q a.php [0]
1
$ -n -C a.php [0]
1
$ -n -H a.php [0]
1
$ -n -e a.php [0]
1
$ --no-php-ini a.php [0]
1
$ --no-php-ini --define=precision=3 -r "echo ini_get('precision');" [0]
3
$ -n --define precision=4 -r "echo ini_get('precision');" [0]
4
$ -n --syntax-check a.php [0]
No syntax errors detected in a.php
$ -n --strip a.php [0]
<?php
 $a = 1; echo $a;
$ -n --syntax-highlight a.php [0]
<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php
</span><span style="color: #FF8000">// c
</span><span style="color: #0000BB">$a </span><span style="color: #007700">= </span><span style="color: #0000BB">1</span><span style="color: #007700">; </span><span style="color: #FF8000">/* x */ </span><span style="color: #007700">echo </span><span style="color: #0000BB">$a</span><span style="color: #007700">;
</span></code></pre>
$ -n --syntax-highlighting a.php [0]
<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php
</span><span style="color: #FF8000">// c
</span><span style="color: #0000BB">$a </span><span style="color: #007700">= </span><span style="color: #0000BB">1</span><span style="color: #007700">; </span><span style="color: #FF8000">/* x */ </span><span style="color: #007700">echo </span><span style="color: #0000BB">$a</span><span style="color: #007700">;
</span></code></pre>
$ -n --run "echo 1;" [0]
1
$ -n --run="echo 2;" [0]
2
$ -n --file a.php [0]
1
$ -n --hide-args a.php [0]
1
$ -n --no-chdir a.php [0]
1
$ -n --rfunction strlen [0]
Function [ <internal:Core> function strlen ] {

  - Parameters [1] {
    Parameter #0 [ <required> string $string ]
  }
  - Return [ int ]
}

--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
CLI -w and -s: the file stripped or highlighted, never run
--DESCRIPTION--
php's -w prints the file with its comments and whitespace stripped and -s
prints it highlighted as HTML (the highlight.* colours apply), without
running it -- a file that does not parse included, its shebang line
skipped -- reading standard input when no file is named. Either replaces -l
and the later of the two wins; after -r both are refused, and -r after
either is the mode conflict. A file that cannot be opened is said so.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the cases are run through a POSIX shell"; }
?>
--FILE--
<?php
$bin = getenv('PHPT_TARGET_EXECUTABLE');
/* the cases run from their own directory: a relative path must not move */
$bin = realpath($bin) ?: $bin;
$dir = sys_get_temp_dir() . '/phl_srcmodes_' . getmypid();
mkdir($dir);
file_put_contents("$dir/a.php", "<?php\n// c\n\$a = 1; /* x */ echo \$a;\n");
file_put_contents("$dir/sb.php", "#!/usr/bin/env php\n<?php  1 ;\n");
file_put_contents("$dir/bad.php", "<?php\nfunction (\n// broken\n");
$cases = [
    ['-w a.php', null], ['-s a.php', null], ['-w sb.php', null], ['-s sb.php', null],
    ['-w bad.php', null], ['-w nope.php', null], ['-r "echo 1;" -w a.php', null],
    ['-r "echo 1;" -s a.php', null], ['-w -r "echo 1;"', null], ['-l -w a.php', null],
    ['-w -l a.php', null], ['-w -s a.php', null], ['-w', 'a.php'], ['-s', 'sb.php'],
    ['-d highlight.keyword=red -s a.php', null],
];
foreach ($cases as [$args, $stdin]) {
    $cmd = 'cd "' . $dir . '" && "' . $bin . '" -n ' . $args . ' < ' . ($stdin ?? '/dev/null') . ' 2>&1';
    exec($cmd, $out, $rc);
    echo "$args", $stdin ? " < $stdin" : '', " [$rc]\n", implode("\n", $out), "\n";
    $out = [];
}
foreach (['a.php', 'sb.php', 'bad.php'] as $f) {
    unlink("$dir/$f");
}
rmdir($dir);
?>
--EXPECT--
-w a.php [0]
<?php
 $a = 1; echo $a;
-s a.php [0]
<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php
</span><span style="color: #FF8000">// c
</span><span style="color: #0000BB">$a </span><span style="color: #007700">= </span><span style="color: #0000BB">1</span><span style="color: #007700">; </span><span style="color: #FF8000">/* x */ </span><span style="color: #007700">echo </span><span style="color: #0000BB">$a</span><span style="color: #007700">;
</span></code></pre>
-w sb.php [0]
<?php  1 ;
-s sb.php [0]
<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php  1 </span><span style="color: #007700">;
</span></code></pre>
-w bad.php [0]
<?php
function (
-w nope.php [1]
Could not open input file: nope.php
-r "echo 1;" -w a.php [1]
Source stripping only works for files.
-r "echo 1;" -s a.php [1]
Source highlighting only works for files.
-w -r "echo 1;" [1]
Either execute direct code, process stdin or use a file.
-l -w a.php [0]
<?php
 $a = 1; echo $a;
-w -l a.php [0]
<?php
 $a = 1; echo $a;
-w -s a.php [0]
<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php
</span><span style="color: #FF8000">// c
</span><span style="color: #0000BB">$a </span><span style="color: #007700">= </span><span style="color: #0000BB">1</span><span style="color: #007700">; </span><span style="color: #FF8000">/* x */ </span><span style="color: #007700">echo </span><span style="color: #0000BB">$a</span><span style="color: #007700">;
</span></code></pre>
-w < a.php [0]
<?php
 $a = 1; echo $a;
-s < sb.php [0]
<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php  1 </span><span style="color: #007700">;
</span></code></pre>
-d highlight.keyword=red -s a.php [0]
<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php
</span><span style="color: #FF8000">// c
</span><span style="color: #0000BB">$a </span><span style="color: red">= </span><span style="color: #0000BB">1</span><span style="color: red">; </span><span style="color: #FF8000">/* x */ </span><span style="color: red">echo </span><span style="color: #0000BB">$a</span><span style="color: red">;
</span></code></pre>
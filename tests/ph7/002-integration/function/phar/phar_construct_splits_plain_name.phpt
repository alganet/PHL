--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Phar's constructor splits a plain name, and its name walk warns under open_basedir
--DESCRIPTION--
php splits every name a Phar is constructed on, not only a phar:// url: an
archive with more path after it is that archive, walked from the rest
(`new Phar('/d/a.phar/sub')` counts what is under sub/, and a directory that
is not there is the iterator's refusal). Here a plain name was taken whole, as
a new archive's. The same split is the first of the three passes php's name
walk makes (split, open, create); under open_basedir each stat in them is the
restriction warning, once per name and in that order. Here the walk refused
in silence.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-phar-split-' . getmypid();
@mkdir($d);
@mkdir("$d/inside");
@mkdir("$d/out.dir");
$show = fn($s) => str_replace([$d, strtr($d, '/', '\\'), strtr($d, '\\', '/')], 'D', $s);
// a plain name with more path after the archive is that archive, walked from there
$p = new Phar("$d/a.phar"); $p["sub/f.txt"] = "x"; unset($p);
foreach (["$d/a.phar/sub", "$d/a.phar/nope"] as $n) {
    try { $q = new Phar($n); echo $show($n), ": ", count($q), " ", $show($q->getPath()), "\n"; unset($q); }
    catch (Throwable $e) { echo $show($n), ": ", get_class($e), " ", $show($e->getMessage()), "\n"; }
}
// under open_basedir, the name walk's every stat is a warning: once per name, in order
file_put_contents("$d/inside/t.php", '<?php
try { new Phar(dirname(__DIR__) . "/out.dir/a.phar"); } catch (Throwable $e) { echo get_class($e), "\n"; }
');
$out = [];
exec(escapeshellarg(PHP_BINARY) . ' -d phar.readonly=0 -d display_errors=1 -d log_errors=0 -d html_errors=0'
    . ' -d open_basedir=' . escapeshellarg("$d/inside") . ' ' . escapeshellarg("$d/inside/t.php") . ' 2>&1', $out);
foreach ($out as $l) {
    if (preg_match('/File\((.*)\) is not within/', $l, $m)) echo "warned: ", $show($m[1]), "\n";
    elseif (trim($l) !== '') echo $show($l), "\n";
}
unlink("$d/inside/t.php"); unlink("$d/a.phar"); rmdir("$d/inside"); rmdir("$d/out.dir"); rmdir($d);
--EXPECT--
D/a.phar/sub: 1 D/a.phar
D/a.phar/nope: UnexpectedValueException RecursiveDirectoryIterator::__construct(phar://D/a.phar/nope): Failed to open directory: operation failed
warned: D/out.dir
warned: D
warned: D/out.dir/a.phar
warned: D/out.dir
warned: D/out.dir
warned: D/out.dir/a.phar
warned: D/out.dir
warned: D
warned: D/out.dir/a.phar
warned: D/out.dir
UnexpectedValueException
